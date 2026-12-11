# 아키텍처

## 원칙

1. **단방향 의존**: 애플리케이션과 상위 SDK → Afferoryta 통합 모듈 → Afferoryta 모듈 → Axiontela. Sandbox, Graphics SDK, Genesyra, Cytoryta, Nexoryta, Dynamoryta, Sonoryta, Thesoryta에는 의존하지 않습니다. `tools/check_module_deps.cmake`가 include 경로를 검사하며 CTest에서 실행됩니다.
2. **창을 만들지 않음**: 애플리케이션이 만든 창의 네이티브 핸들과 메시지를 받습니다(외부 이벤트 펌프).
3. **공개 헤더에 OS 타입을 노출하지 않음**: `windows.h`, X11, Cocoa, SDL, GLFW 헤더를 포함하지 않습니다. 이것도 검사기가 막습니다. 네이티브 핸들은 `void*`와 `NativeWindowKind`로 넘깁니다. 예외는 SDL3 통합 헤더뿐인데, 이 헤더를 포함하는 애플리케이션은 이미 SDL을 쓰고 있다는 전제입니다.
4. **차이는 Capability로 표현**: 백엔드와 장치가 `CapabilitySet`을 보고합니다. 지원하지 않는 기능을 호출하면 `ErrorCode::Unsupported`를 돌려줍니다. 크래시나 조용한 무시는 없습니다.
5. **핫 패스에서 할당과 문자열 없음**: 64바이트 POD 이벤트, 미리 할당한 링 버퍼, 비트셋 상태, `ActionId` 인덱스, 해시 이름 조회는 설정할 때만 씁니다.
6. **결정성**: 같은 이벤트 열과 같은 틱 경계를 주면 같은 액션 상태가 나옵니다(`actionStateHash`로 비교하며 테스트로 검증).

## 모듈 (`cmake/AfferorytaModuleGraph.cmake`가 기준)

| 모듈 | 역할 | 의존 |
|---|---|---|
| Core | 자료형, 시간(`Timestamp` ns, `ManualClock`), 기하(`Vec2/3`, `Rect`, `WindowMetrics`), ID, Capability, 버전 | Axiontela Base |
| Device | `DeviceInfo`, `DeviceRegistry`(persistentKey 재연결), 범주 마스크 | Core |
| Keyboard | `Key`(물리 위치, USB HID 기준), `Modifiers`, `KeyboardState`(비트셋), `KeyboardLayout`(논리 문자) | Core |
| Mouse | `MouseState`, `CursorMode`, `ClickTracker`(더블클릭) | Core |
| Gamepad | `GamepadState`, 데드존과 곡선, 정규화, `GamepadMappingDatabase`, `PlayerSlots`, 배터리 | Core |
| Touch / Pen | 멀티터치 상태와 펜 표본(압력, 기울기, 회전, 지우개, 호버, 버튼) | Core |
| Event | `InputEvent`, `EventQueue`, `ConcurrentEventQueue`, `EventDispatcher`, `InputSnapshot`/`SnapshotBuilder` | 장치 상태 모듈 |
| TextInput | `TextInputAssembler`, `TextInputClient`, `SimpleTextBuffer`, UTF-8/16 | Event |
| Haptic | `HapticEffect`, `HapticController`(지속 시간, 강도, 백엔드 Capability) | Gamepad |
| Gesture | `GestureRecognizer`(터치, 선택적으로 마우스) | Event |
| Binding | `InputSource`, `Binding`(Single/Chord/Composite/Sequence), `Processor`, 텍스트 형식 | 장치 상태 |
| Action | `ActionMap`, `ActionState`, 트리거, 재바인딩, `InputMask`, 액션 프레임 인코딩 | Binding, Event |
| Context | `ContextStack`(우선순위, 소비, 모달, 필터, 창, 전환) | Action |
| Input | `InputSystem`(통합 진입점), `InputBackend` 인터페이스 | 위 전부 |
| Recording | 기록 파일 v1, `Recorder`, `Replayer` | Event |
| VirtualDevice | 가상 키보드, 마우스, 패드, 터치, 펜(애플리케이션 내부) | Input |
| Serialization | 텍스트 입력 프로파일 | Action |
| Diagnostics | 설명 문자열, 지연 히스토그램, 통계 | Input |
| Platform | `Win32Backend`, `HeadlessBackend`, 키 맵, `createDefaultBackend` | Input |
| FFI | C ABI(`afferoryta.h`) | Input 등 |

선택 통합(`integrations/`): `Afferoryta::Sdl3`, `Afferoryta::Glfw`, `Afferoryta::SerivexaProfile`. 핵심 모듈은 이 통합들을 include하지 않습니다.

## 게임 입력과 텍스트 입력의 분리

- 키 이벤트(`KeyDown/Up`)는 **물리 키**입니다. 스캔 코드 기반이라 배열이 바뀌어도 WASD 위치가 같습니다. 논리 문자는 `KeyPayload::logical`과 `KeyboardLayout`으로 따로 얻습니다.
- 텍스트(`TextInput`, `Composition*`)는 별도 이벤트이며, `startTextInput`을 호출했을 때만 `TextInputClient`로 전달됩니다.
- 텍스트 입력이 켜져 있으면 키 누름이 게임 스냅샷과 액션에 들어가지 않습니다(`textInputBlocksKeys`, 통과 키 기본값은 Escape). 텍스트 입력 컨텍스트(`ContextConfig::textInput`)도 아래 컨텍스트에 키보드를 보내지 않습니다.
- IME가 처리한 키(`kFlagImeProcessed`)와 조합 중인 키는 편집기가 처리하면 안 됩니다. `shouldEditorHandleKey`로 판단하며, 이렇게 해서 Backspace가 두 번 적용되는 오류를 막습니다.

## 좌표계

| 좌표 | 어디서 |
|---|---|
| 창 논리 좌표(DIP) | `MouseState::position`, 터치, 펜, `MouseMovePayload` |
| 물리 픽셀 | `WindowMetrics::physicalSize`, `contentScale`으로 변환 |
| 화면 좌표 | `WindowMetrics::screenOrigin` + 창 좌표 |
| 장치 카운트 | `MouseState::rawDelta`(가속 없음, 상대 마우스 모드와 FPS 카메라용) |

## 백엔드 인터페이스 (`InputBackend`)

`attach/detach`, `poll(now)`, `registerWindow/unregisterWindow`, `setCursorMode`, `setTextInputEnabled`, `setTextInputRect`, `keyboardLayout`,
`capabilities`, 그리고 `HapticBackend`(`hapticCapabilities`, `setMotors`)로 구성됩니다. 기본 구현은 `Unsupported`를 돌려줍니다.
새 OS 백엔드는 이벤트를 `InputSystem::post`로 넣기만 하면 됩니다. 상태, 액션, 컨텍스트는 공통 코드가 처리합니다.

## 범위 밖 (의도적으로 넣지 않음)

- 네트워크 전송, 클라이언트 예측, 롤백: 액션 프레임 인코딩(`encodeActionFrame`)과 결정적 해시만 제공합니다.
- 전역 입력 수집(포커스 없을 때의 키 로깅): Raw Input에 `RIDEV_INPUTSINK`를 쓰지 않으며, 기록은 애플리케이션이 받은 이벤트만 담습니다.
- OS 전역 입력 주입(SendInput 등): 가상 장치는 애플리케이션 내부 이벤트만 만듭니다(`kFlagSynthetic`).
