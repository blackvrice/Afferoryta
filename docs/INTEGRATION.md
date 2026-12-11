# 연동 안내

## 공통: 창과 이벤트 펌프

Afferoryta는 창을 만들지 않습니다. 애플리케이션은 다음 순서로 연동합니다.
1. 창을 만들고 `input.registerWindow({.native = {kind, handle, display}, .metrics = {...}})`로 등록합니다.
2. 자기 이벤트 펌프에서 플랫폼 메시지를 백엔드나 어댑터에 넘깁니다.
3. 프레임마다 `input.update()`를 호출하고, 시뮬레이션을 쓰면 `consumeTick()`도 호출합니다.
4. 텍스트 위젯에 포커스가 가면 `startTextInput(window, client)`와 `setTextInputRect(caret)`를, 벗어나면 `stopTextInput()`을 호출합니다.

| 환경 | 방법 |
|---|---|
| 네이티브 Win32 | `Win32Backend` + WndProc에서 `handleMessage`(또는 `subclassWindows`) |
| SDL3 | `#include <afferoryta/integrations/sdl/Sdl3Backend.hpp>`, `input.setBackend(make_unique<Sdl3Backend>())`, `SDL_PollEvent` 루프에서 `handleEvent(ev)` 호출. 창 종류는 `NativeWindowKind::Sdl` |
| GLFW | `GlfwAdapter adapter(input, windowId)`, GLFW 콜백에서 `onKey`, `onChar`, `onCursorPos`, `onMouseButton`, `onScroll`, `onFocus` 등 호출. 패드는 `glfwGetGamepadState` → `pollGamepad`. GLFW는 IME 조합 문자열을 주지 않습니다 |
| Graphics SDK | Graphics SDK가 만든 창의 네이티브 핸들(Win32 HWND)을 등록하고, Graphics SDK의 메시지 처리기에서 `Win32Backend::handleMessage`를 호출합니다. Graphics SDK가 SDL을 쓰는 구성이면 SDL3 경로를 씁니다. Afferoryta가 Graphics SDK에 의존하지 않으므로 연결 코드는 애플리케이션 쪽에 둡니다 |

## Genesyra (GUI 프레임워크)

이 개발 환경에는 "Genesyra" 저장소가 없습니다. GUI 프레임워크 코드는 `GraphicsUI` 저장소와 Sandbox의 `external/graphics-ui`에 있었습니다.
그래서 Genesyra 통합 코드는 작성하지 않았고, 연결 방식만 정해 두었습니다. 어댑터는 Genesyra 쪽에 두거나 `integrations/genesyra`처럼 별도 통합 모듈로 만듭니다.

| Genesyra 측 | Afferoryta |
|---|---|
| 위젯 트리 입력(클릭, 스크롤, 키) | `input.events().subscribe(filter, handler, priority)`. 위젯이 처리한 이벤트는 `EventReply::consumed()`를 돌려줍니다. 그러면 같은 클릭이 게임에 들어가지 않습니다 |
| 팝업과 모달 | `ContextConfig{.modal = true}` 컨텍스트를 push. 닫으면 pop |
| TextBox, CodeEditor | `TextInputClient`를 구현합니다(`insertText`, `setComposition`, `commit`, `cancelComposition`, `caretRect`). 포커스를 받을 때 `startTextInput(win, this)`를 호출하고, 캐럿이 움직일 때마다 `setTextInputRect`를 호출합니다. 키 처리 전에는 `input.text().shouldEditorHandleKey(e)`를 확인합니다(IME가 처리한 Backspace와 화살표 키 무시) |
| 터치 UI, 그래픽 편집기 | `GestureRecognizer`(Pinch, Rotate, Pan, Drag), 펜 압력과 기울기(`PenState`) |
| 키보드 단축키 | `ActionMap`의 `Ctrl+S` 같은 바인딩(`ModifierMatch::Exact`)이나 `bindChord` |
| 포커스 | `ContextConfig::window` 또는 `focusWindow()` |

## Sandbox

Sandbox 마이그레이션은 **별도 작업**입니다. Afferoryta의 기능이 Sandbox와 같아지고 바이너리 패키지 통합이 검증된 뒤에 진행합니다. 이번 작업에서는 Sandbox 코드를 수정하지 않았습니다.
1. Sandbox CMake에서 `find_package(Afferoryta 0.1 CONFIG REQUIRED)`를 쓰거나, Axiontela와 같은 방식으로 `AfferorytaDependency.cmake` 잠금 파일 모드를 씁니다.
2. `platform/common/InputSystem`의 상태 조회를 `afferoryta::InputSystem::frame()`으로 바꿉니다.
3. `ActionMap`과 `user input.json` 키 재정의(ADR 0102)를 Afferoryta 액션과 텍스트 프로파일로 바꿉니다. Serivexa가 있으면 JSON 프로파일을 씁니다.
4. 입력 컨텍스트(ADR 0143 "메뉴가 게임 키를 소비")를 `ContextStack`으로 바꿉니다.
5. 권위 서버와 예측 경로에는 고정 틱 `consumeTick`과 `encodeActionFrame`(틱 번호, 레이아웃 해시, 비트와 양자화한 축)을 씁니다. 실제 전송과 롤백은 Sandbox에 둡니다.
6. 리플레이 타임라인(ADR 0276)은 `Recorder`/`Replayer`와 `actionStateHash`로 재생 결과가 같은지 확인합니다.

제거 후보 목록은 docs/SDK_ANALYSIS.md에 있습니다.

## Serivexa

`AFFERORYTA_INTEGRATION_SERIVEXA=AUTO`로 두면 `find_package(Serivexa 0.1.0)`에 성공했을 때 `Afferoryta::SerivexaProfile`이 생깁니다.
`profileToJson(profile)`과 `profileFromJson(text, &warnings)`를 제공합니다. Serivexa가 없어도 핵심 텍스트 프로파일 `writeProfile`/`parseProfile`은 그대로 쓸 수 있습니다.

## Nova

docs/C_API.md의 "Nova 연동 요구사항"을 참고하세요.
