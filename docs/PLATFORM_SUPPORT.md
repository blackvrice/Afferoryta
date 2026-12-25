# 플랫폼 지원 현황 (0.2.0)

| 표시 | 의미 |
|---|---|
| ✅ | 구현 및 검증 완료 (자동 테스트 또는 실제 환경에서 확인) |
| 🟡 | 구현 완료, 실제 장치/OS 미검증 |
| 🟠 | 부분 구현 |
| ⬜ | 미구현 |
| ⛔ | 외부 의존성으로 인한 차단 |

Headless 백엔드와 가상 장치는 테스트 도구일 뿐이며, 실제 운영체제 및 하드웨어 지원 완료로 표시하지 않습니다.

## 백엔드

| 백엔드 | OS | 상태 |
|---|---|---|
| `Win32Backend` | Windows 10/11 x64 (ARM64는 코드상 지원, 미빌드) | ✅ 빌드·실행·Raw Input 열거 확인 · 🟡 장치별 수동 검증 필요 |
| `GameInput` (Win32 통합) | Windows 10/11 | 🟠 `GameInput.dll` 동적 탐지 및 XInput 자동 폴백/중복 방지 구현 · ⬜ GameInput 전체 폴링 및 트리거 진동 |
| `WaylandBackend` + `EvdevGamepadBackend` | Linux | 🟡 네이티브 구현 완료 (`wl_seat`, `xkbcommon`, non-root `/dev/input/event*`, 선택 `libudev`) · 실제 Linux OS/장치 미검증 |
| `X11Backend` + `EvdevGamepadBackend` | Linux | 🟡 네이티브 구현 완료 (`XInput2`, `XKB`, `XIM` 훅, `evdev`) · 실제 Linux OS/장치 미검증 |
| `CocoaBackend` | macOS | 🟡 Objective-C++ 네이티브 구현 완료 (`AppKit`/`NSEvent`, `CoreGraphics`, `GameController.framework`, `NSTextInputClient` 훅) · 실제 macOS/장치 미검증 |
| `HeadlessBackend` | 모든 OS | ✅ 테스트·CI·서버용 (실제 OS 지원 아님) |
| `Sdl3Backend` (통합) | SDL3 지원 OS | 🟡 SDL3 헤더 컴파일 확인 · 실기기 미검증 |
| `GlfwAdapter` (통합) | GLFW 지원 OS | ✅ 콜백 경로 자동 테스트 · 🟡 실제 GLFW 창 미검증 |

## Windows 기능별

| 기능 | 기술 | 상태 |
|---|---|---|
| 물리/논리 키, 스캔 코드, 좌우 수정자, AltGr, 반복, 다중 키보드 ID | WM_KEY*, Raw Input `RIM_TYPEKEYBOARD` | 🟡 코드 구현 완료, 실제 다중 키보드/국가 배열 수동 검증 필요 |
| 키보드 배열과 논리 문자 | ToUnicodeEx | 🟡 |
| 키보드/마우스 연결·해제 | Raw Input `RIDEV_DEVNOTIFY` | ✅ 열거 확인 · 🟡 핫플러그 |
| 원 마우스 이동, 다중 마우스, 커서 숨김/가두기/잠금/캡처 | Raw Input, `ClipCursor`, `SetCapture` | ✅ 장치 식별 · 🟡 실기기 이동/잠금 |
| 고해상도 휠과 가로 휠 | `WM_MOUSEWHEEL`/`WM_MOUSEHWHEEL` | 🟡 |
| IME 조합, 확정, 취소, 후보 창 위치 | IMM32 | ✅ 조립 로직 검증 · 🟡 실제 한/일/중 IME 수동 검증 필요 |
| TSF | Text Services Framework | ⬜ |
| 터치, 펜 (압력/기울기/회전/지우개/호버) | `WM_POINTER` | 🟡 장비 없음 |
| 게임패드 (버튼, 축, 핫플러그, 배터리, 진동) | XInput (동적 로드) + GameInput 동적 탐지 | 🟡 실기기 패드 없음 |
| DualSense/Switch 전용 (자이로, 적응형 트리거), Windows HID 휠/스틱 | | ⬜ |

## 공통(플랫폼 독립) — 자동 테스트 완료

EventQueue/ConcurrentEventQueue(`pushBatch`), `ImmutableSnapshotBuffer`(멀티스레드 동시 읽기/쓰기 스트레스), `FixedTickScheduler`, Keyboard/Mouse/Gamepad/Touch/Pen 상태, TextInput 조립/ClipboardProvider, Action/Binding/Context(`ContextPreset`), Gesture, Haptic, Recording/Replay, VirtualDevice, Serialization, Diagnostics, C ABI v2, 키 맵, 퍼즈 테스트: ✅

## 의존성 및 빌드 환경

| 환경 | 상태 |
|---|---|
| Axiontela 0.1.0 (`PACKAGE` 모드, lockfile) | ✅ Windows x64 Debug/Release 빌드, 12/12 CTest, 패키징 및 소비자 테스트(FIND_PACKAGE + LOCKFILE) 완료 |
| Axiontela 0.3.0 (`SOURCE` 모드, 호환성 검증) | ✅ 로컬 소스 호환 검증 · ⛔ GitHub `v0.3.x` 공식 릴리스 미배포로 `axiontela.lock.json` 전환 차단 |
| Windows x64, MSVC 19.44, Debug/Release | ✅ 빌드·테스트·벤치마크·패키징·소비자 테스트 통과 |
| Linux x64 GCC/Clang, ASan/UBSan, TSan | 🟡 CI 워크플로 구성 완료 (로컬 Windows 환경에서는 미실행) |
| macOS ARM64 AppleClang | 🟡 CI 워크플로 구성 완료 (로컬 Windows 환경에서는 미실행) |
| Windows/Linux ARM64 | ⬜ 미빌드 |
