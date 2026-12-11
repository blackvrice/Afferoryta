# 플랫폼 지원 현황 (0.1.0)

| 표시 | 의미 |
|---|---|
| ✅ | 구현했고 검증함(자동 테스트 또는 이 개발 환경에서 실행 확인) |
| 🟡 | 구현했지만 실제 장비나 OS에서 검증하지 않음 |
| ⬜ | 미구현 |

Headless 백엔드와 가상 장치는 테스트 도구일 뿐이며, OS 입력을 지원하는 것으로 보지 않습니다.

## 백엔드

| 백엔드 | OS | 상태 |
|---|---|---|
| `Win32Backend` | Windows 10/11 x64(ARM64는 코드상 지원하지만 빌드하지 않음) | ✅ 빌드, 실행, Raw Input 장치 열거를 실제 기기에서 확인 · 🟡 아래 항목별 표 참고 |
| `HeadlessBackend` | 모든 OS | ✅ 테스트 및 CI용 |
| `Sdl3Backend`(통합) | SDL3가 지원하는 모든 OS | 🟡 SDL 3.5 헤더로 컴파일만 확인했고 실행하지 않음 |
| `GlfwAdapter`(통합) | GLFW가 지원하는 모든 OS | ✅ 콜백 경로 자동 테스트 · 🟡 실제 GLFW로 실행하지 않음 |
| Linux 네이티브(Wayland, X11, evdev, libinput) | Linux | ⬜ 키 맵만 구현(✅ 테스트) |
| macOS 네이티브(AppKit, GameController, IOHID) | macOS | ⬜ 키 맵만 구현(✅ 테스트) |

`createDefaultBackend()`는 Windows에서 `Win32Backend`를, 그 밖의 OS에서는 `HeadlessBackend`를 돌려줍니다. `hasNativeBackend()`는 Windows에서만 true입니다.

## Windows 기능별

| 기능 | 기술 | 상태 |
|---|---|---|
| 키 누름/뗌/반복, 스캔 코드 기반 물리 키, 수정자, Lock | WM_KEY*, 스캔 코드 | 🟡 (AltGr 가짜 Ctrl, PrintScreen, 양쪽 Shift 처리를 코드로 구현했으나 수동 검증 필요) |
| 키보드 배열과 논리 문자 | ToUnicodeEx | 🟡 |
| 키보드와 마우스 연결/해제 | Raw Input `RIDEV_DEVNOTIFY` | ✅ 열거 확인 · 🟡 핫플러그 |
| 원 마우스 이동과 다중 마우스 식별 | Raw Input(`RIDEV_INPUTSINK` 사용 안 함: 포커스가 있을 때만 수집) | ✅ 장치 식별 · 🟡 이동 |
| 고해상도 휠과 가로 휠 | WM_MOUSEWHEEL/HWHEEL ÷ 120 | 🟡 |
| 커서 숨김/가두기/잠금 | WM_SETCURSOR, ClipCursor | 🟡 |
| IME 조합, 확정, 취소, 후보 창 위치 | IMM32 | 🟡 (조립 로직 ✅, 실제 Microsoft 한국어/일본어/중국어 IME는 수동 검증 필요) |
| TSF | Text Services Framework | ⬜ |
| 터치, 펜(압력, 기울기, 회전, 지우개, 호버, 버튼) | WM_POINTER | 🟡 장비 없음 |
| 게임패드(버튼, 축, 핫플러그, 배터리, 진동) | XInput(동적 로드) | 🟡 패드 없음 |
| GameInput, DualSense/Switch 전용, HID 조이스틱, 휠, 플라이트 스틱 | | ⬜ |
| 트리거 진동(Impulse Trigger) | XInput 미지원 | ⬜ (SDL3 통합에서는 SDL이 지원하면 사용 가능) |
| 포커스, 크기, DPI 이벤트 | WM_SETFOCUS/KILLFOCUS, WM_SIZE, GetDpiForWindow | 🟡 |

## 공통(플랫폼 독립) — 모든 OS에서 자동 테스트

Event, Keyboard/Mouse/Gamepad/Touch/Pen 상태, TextInput 조립(한글 중복/유실/Backspace), Action, Binding, Context, Gesture, Haptic 관리,
Recording/Replay, 고정 틱, VirtualDevice, Serialization, Diagnostics, C ABI, 키 맵: ✅

## 빌드 환경

| 환경 | 상태 |
|---|---|
| Windows x64, MSVC 19.44(VS 2022), Debug/Release, 정적 | ✅ 이 개발 환경에서 빌드하고 테스트함 |
| Windows x64 MSVC ASan(`windows-msvc-asan`, Debug) | ✅ afferoryta_tests 53건(Serivexa 통합 제외)과 C ABI 테스트 통과 |
| Windows x64 C++ 공유(`BUILD_SHARED_LIBS=ON`, Release) | ✅ 이 개발 환경에서 빌드하고 테스트함(`CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS`) |
| Linux x64 GCC/Clang, ASan/UBSan, TSan | 🟡 CI 작업만 작성(이 환경에서 실행하지 않음) |
| macOS ARM64 AppleClang | 🟡 CI 작업만 작성 |
| ARM64 Windows/Linux | ⬜ 빌드하지 않음(코드에 아키텍처 가정 없음. 리틀 엔디언만 `static_assert`) |
