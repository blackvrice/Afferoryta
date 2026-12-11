# C++ API 안내

이 문서는 공개 API의 개요입니다. 세부 시그니처와 주석은 각 공개 헤더를 기준으로 합니다(`include/afferoryta/<module>/*.hpp`).
모든 심볼은 `namespace afferoryta` 안에 있습니다. 오류는 Axiontela의 `Result<T>`(`std::expected<T, Error>`)와 `Status`로 돌려주며, 공개 API는 예외를 던지지 않습니다. 단, 메모리 부족 같은 `std::bad_alloc`은 그대로 전파됩니다.

## 진입점: `input/InputSystem.hpp`

```cpp
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Platform.hpp>

afferoryta::InputSystem input;                         // InputSystemConfig: 큐, 스냅샷, actionUpdate 모드
input.setBackend(afferoryta::createDefaultBackend());  // Windows: Win32Backend, 그 밖: HeadlessBackend
auto win = input.registerWindow({.native = {afferoryta::NativeWindowKind::Win32, hwnd}});
// 루프
input.update();                                        // 백엔드 poll → 이벤트 → 스냅샷 → 컨텍스트와 액션
const auto& f = input.frame();
if (f.keyboard.pressed(afferoryta::Key::Space)) { ... }
```

| 영역 | 메서드 |
|---|---|
| 백엔드와 기능 | `setBackend`, `backend`, `capabilities` |
| 창 | `registerWindow`, `unregisterWindow`, `setWindowMetrics`, `window`, `windows`, `findWindow`, `focusWindow` |
| 이벤트 주입 | `post`(아무 스레드에서), `connectDevice`, `disconnectDevice`, `setClock`, `now` |
| 프레임과 틱 | `update(frameEnd)`, `consumeTick(tickEnd)`, `frame()`, `tick()`, `frameEvents()`, `enableTicks`, `setActionUpdateMode`, `releaseAll` |
| 하위 시스템 | `events()`(EventDispatcher), `contexts()`(ContextStack), `text()`, `haptics()`, `devices()`, `players()` |
| 텍스트 | `startTextInput(window, client)`, `stopTextInput`, `setTextInputRect`, `frameText`, `keyboardLayout` |
| 커서 | `setCursorMode(window, CursorMode::{Normal,Hidden,Confined,Locked})`, `cursorMode` |
| 통계 | `stats()`(큐 통계, overflow 해제 횟수 등) |

## 폴링: `event/InputSnapshot.hpp`

`InputSnapshot`(4,144 B)은 `keyboard`(`KeyboardState`), `mouse`(`MouseState`), `gamepads[kMaxGamepads]`, `touch`, `pen`, `focusedWindow`, `timestamp`, `overflowed` 등을 담습니다.
각 상태 객체가 제공하는 조회는 다음과 같습니다.
- 키보드: `down(key)`, `pressed(key)`, `released(key)`, `repeated(key)`, `heldFor(key, now)`, `modifiers()`
- 마우스: `position`, `delta`, `rawDelta`, `wheel`, `down(button)`, `clicks(button)`
- 게임패드: `connected`, `button`, `axis`, `stick`, `trigger`, `battery`, `capabilities`

## 이벤트: `event/*.hpp`

- `InputEvent`(64 B POD): `type`, `flags`, `device`, `window`, `timestamp`, `sequence`, payload(`key`, `mouseMove`, `text` …)
- `EventDispatcher::subscribe(EventFilter, handler, priority)` → `Subscription`(RAII. 소멸하면 구독 해제). 이벤트를 소비하려면 handler가 `EventReply::consumed()`를 돌려줍니다.
- `EventQueue`와 `ConcurrentEventQueue`는 단독으로도 쓸 수 있습니다. 정책은 docs/THREADING.md를 참고하세요.

## 액션: `action/Action.hpp`, `ActionState.hpp`, `binding/*.hpp`

```cpp
ActionMap actions("Gameplay");
const ActionId jump = actions.addAction("Jump", ActionType::Digital)
                          .bind(Key::Space)
                          .bind(GamepadButton::South);
const ActionId move = actions.addAction("Move", ActionType::Axis2D)
                          .bindComposite(Key::W, Key::S, Key::A, Key::D)
                          .bind(GamepadStick::Left, Processor::deadZone(0.15f));
actions.addAction("Interact", ActionType::Digital).bind(Key::E).trigger(TriggerSpec::hold(milliseconds(400)));

const ContextId ctx = input.contexts().create({.name = "Gameplay"}, std::move(actions));
input.contexts().push(ctx);
const ActionState& st = input.contexts().state(ctx);
st.pressed(jump); st.axis2D(move); st.triggered(...); st.value(...); st.phase(...);
```

- 타입: `Digital`, `Axis1D`, `Axis2D`, `Axis3D`
- 트리거 `TriggerSpec`: `down`, `press`, `release`, `hold`, `tap`, `doubleTap`, `repeat`, `toggle`, `chord(otherAction)`, `axisThreshold`. 키 동시 입력과 입력 시퀀스는 바인딩 종류(`bindChord`, `bindSequence`)로 표현합니다
- 프로세서 `Processor`: `deadZone`(축별, 원형), `scale`, `invert`, `normalize`, `clamp`, `sensitivity`, `responseCurve`, `smoothing`
- 조회: `ActionId`로 인덱스 접근(0.84 ns, 실측), 이름 조회(`ActionMap::find`, 해시 18 ns)는 설정할 때 씁니다.
- 텍스트 바인딩 형식: `Space`, `Ctrl+S`, `Chord(Q, E)`, `Composite2D(W, S, A, D)`, `Pad.LeftStick | DeadZone(0.2)`, `Sequence(Down, Right, J; 400ms)`(`parseBinding`/`bindingName`)
- 재바인딩(`action/Rebind.hpp`): `RebindSession`(다음 입력을 잡음, 제외와 취소 키), 충돌 정책 `ConflictPolicy::{Allow,Reject,Unbind,Swap}`, `ActionMap::conflicts()`, `saveAsDefaults`/`resetToDefaults`(전체 또는 액션 하나)
- 자동 전환 감지: `ActionState::activeDeviceGroup()`(키보드·마우스, 게임패드, 터치)
- 네트워크와 리플레이용: `encodeActionFrame`/`decodeActionFrame`, `actionStateHash`(`action/ActionFrame.hpp`)

## 컨텍스트: `context/InputContext.hpp`

`ContextStack`: `create(ContextConfig, ActionMap)`, `push`, `pop`, `destroy`, `setEnabled`, `enabled`, `active`, `state`, `map`, `update`.
`ContextConfig`에는 `priority`, `consumeBoundInput`(바인딩된 입력 소비), `blockCategories`(장치 범주 차단), `modal`, `textInput`, `devices`(장치 필터), `window`(포커스된 창일 때만 동작), 액션 필터(`ActionState::setActionEnabled`)가 있습니다.
전환은 `ContextTransition` 이벤트로 알려 주며, 비활성화된 컨텍스트의 액션은 released를 한 번 본 뒤 멈춥니다.

## 텍스트와 IME: `text_input/TextInput.hpp`

- `TextInputClient` 인터페이스: `insertText(utf8)`, `setComposition(CompositionState)`(조합 문자열, 커서, 절), `commit(utf8)`, `cancelComposition()`
- `TextInputAssembler`: 플랫폼 이벤트를 위 콜백으로 바꿉니다. 중복을 막고, 포커스를 잃을 때 조합을 확정하며, `shouldEditorHandleKey`를 제공합니다.
- `SimpleTextBuffer`: 테스트와 예제용 클라이언트
- `toUtf16`, `fromUtf16`, `codepointIndexFromUtf16`, `stripControl`

## 그 밖의 모듈

| 헤더 | 핵심 |
|---|---|
| `gesture/Gesture.hpp` | `GestureRecognizer(GestureConfig)`, `apply(event)`, `update(now)`, `cancel`, `events()`(Tap, DoubleTap, LongPress, Swipe, Drag, Pinch, Rotate, Pan) |
| `haptic/Haptic.hpp` | `HapticController::play(slot, HapticEffect)`, `stop`, 지원하지 않으면 `Unsupported` |
| `recording/Recording.hpp` | `Recorder`(`begin`, `record`, `markTick`, `pause`/`resume`, `finish`), `saveRecording`/`loadRecording`/`encodeRecording`/`decodeRecording`, `Replayer`(`start`, `advance(dt, sink)`, `advanceTicks(n, sink)`, `drainAll`, `setSpeed`, `pause`/`resume`, `seek`, `restart`), 파일 형식 v1 |
| `virtual_device/VirtualDevice.hpp` | `VirtualKeyboard`, `VirtualMouse`, `VirtualGamepad`, `VirtualTouch`, `VirtualPen`. 소멸할 때 눌린 입력을 모두 뗍니다 |
| `serialization/InputProfile.hpp` | `InputProfile`, `captureProfile`, `applyProfile`, `writeProfile`/`parseProfile`(텍스트), `saveProfile`/`loadProfile`(파일) |
| `diagnostics/Diagnostics.hpp` | `describeEvent`, `describeSnapshot`, `describeDevice`, `LatencyHistogram`(`percentile`), 통계 수집기(`sample`, `report`) |
| `platform/Platform.hpp` | `createDefaultBackend`, `hasNativeBackend`, `platformName` |
| `platform/Win32Backend.hpp` | `handleMessage({hwnd, msg, wParam, lParam})`, 또는 `BackendOptions::subclassWindows = true`. 네이티브 타입은 노출하지 않습니다(`void*`, 정수 사용) |
| `platform/KeyMaps.hpp` | `win32::keyFromScancode`/`keyFromVirtualKey`/`scancodeFromKey`, `evdev::keyFromCode`/`codeFromKey`/`keyFromXkbKeycode`, `macos::keyFromKeyCode`, `hid::keyFromUsage` |
| `core/Capability.hpp` | `Capability` 열거와 `CapabilitySet` |

예제(`examples/`)는 위 API를 기능별로 실제로 사용합니다. 모든 예제는 이 개발 환경에서 빌드되며, 상호작용이 필요 없는 예제 6개는 CTest로 실행합니다.
