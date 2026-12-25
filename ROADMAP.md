# Afferoryta Roadmap

모든 기능의 상태는 다음 다섯 가지로 구분합니다.

- ✅ **구현 및 검증 완료** — 구현되었고 자동 테스트 또는 실제 환경에서 검증됨
- 🟡 **구현 완료, 실제 장치 미검증** — 구현·컴파일되었으나 실제 OS/하드웨어 장치 검증이 남아 있음
- 🟠 **부분 구현** — 핵심 기반은 구현되었으나 일부 고급 확장이 남아 있음
- ⬜ **미구현**
- ⛔ **외부 의존성으로 인한 차단** — 외부 SDK 릴리스 또는 환경 미배포로 차단됨

Headless 백엔드, Stub, 가상 장치는 실제 운영체제 및 하드웨어 지원 완료로 간주하지 않습니다.

---

## 0.1.0 — 초기 기반 (완료)
- ✅ 21개 모듈 그래프(`cmake/AfferorytaModuleGraph.cmake`), Core/Device/Keyboard/Mouse/Gamepad/Touch/Pen/Event/TextInput/Haptic/Gesture/Binding/Action/Context/Input/Recording/VirtualDevice/Serialization/Diagnostics/Platform/FFI
- ✅ 64B `InputEvent`, `EventQueue`, `ConcurrentEventQueue`, `EventDispatcher`
- ✅ `Win32Backend` (키보드, Raw Input, IMM32, WM_POINTER, XInput), `HeadlessBackend`, SDL3/GLFW/Serivexa 선택 통합
- ✅ C ABI v1 (`Afferoryta::C`), 바이너리 패키징 및 외부 소비자 테스트

## 0.2.0 — 아키텍처 고도화 · 멀티스레드 스냅샷 · 멀티플랫폼 네이티브 기반 (현재 개발 중)
- ⛔ **Axiontela 0.3.x 릴리스 전환 (의존성 마이그레이션 차단)**: 로컬 Axiontela 0.3.0 `SOURCE` 모드 빌드 및 테스트 호환성은 검증 완료되었으나, GitHub `blackvrice/Axiontela`에 `v0.3.x` 공식 바이너리 릴리스가 아직 배포되지 않아 `axiontela.lock.json`은 실제 배포된 최신 안정 버전인 `0.1.0`을 유지합니다.
- ✅ **이벤트 큐 배치 제출 및 False Sharing 방지**: `ConcurrentEventQueue::pushBatch`, `InputSystem::postBatch`, 캐시 라인 정렬(`alignas(64)`), 고해상도 휠 병합(`coalesceEvents`). (4스레드 경합 `pushBatch(16)` 71.11 M events/s — 단건 대비 4.3배 향상)
- ✅ **멀티스레드 읽기 안전 불변 스냅샷**: `ImmutableSnapshotBuffer` (4-슬롯 + 슬롯별 `shared_mutex` + 원자적 인덱스, 0 할당, TSan 안전), `InputSnapshot::version` 및 `isTick`, `readFrameSnapshot`/`readTickSnapshot`.
- ✅ **Fixed Tick 스케줄러**: 사용자 정의 틱레이트/틱 간격, `pause()`/`resume()`, `maxStepsPerFrame` (`FixedTickScheduler`).
- ✅ **플랫폼 백엔드 선택 및 진단 시스템**: `BackendKind` (`Auto`, `Win32`, `GameInput`, `X11`, `Wayland`, `Cocoa`, `Sdl3`, `Glfw`, `Headless`, `Custom`), `availableBackends()`, `createBackend()` (Headless 폴백 시 명확한 진단 제공), `BackendPermissionState`.
- ✅ **Windows 백엔드 고도화**: 다중 키보드 Raw Input 장치 ID 추적(중복 키 이벤트 방지), `enableCursorCapture` 옵션, `GameInput.dll` 동적 로드 탐지 및 XInput 자동 폴백·중복 등록 방지. 🟡 실제 GameInput 컨트롤러 및 다중 키보드 실기기 수동 검증 필요.
- 🟡 **Linux 네이티브 백엔드 기반**: `WaylandBackend` (`wl_seat`, `wl_keyboard`, `wl_pointer`, `wl_touch`, `xkbcommon`, non-root), `X11Backend` (`XInput2`, `XKB`, `XIM`), `EvdevGamepadBackend` (`/dev/input/event*` non-root, 선택 `libudev` 핫플러그, `FF_RUMBLE`). Linux CI/실기기 검증 필요.
- 🟡 **macOS 네이티브 백엔드 기반**: `CocoaBackend` (순수 C++ 공개 헤더 + Objective-C++ `CocoaBackend.mm`, AppKit `NSEvent`/`NSWindow`/`NSCursor`, CoreGraphics 상대 마우스/커서 잠금, `GameController.framework`, `NSTextInputClient` 연동 훅, 메인 스레드 검사). macOS CI/실기기 검증 필요.
- ✅ **Diagnostics 확장**: `poll`/`snapshot`/`actionEval`/`update` SDK 내부 monotonic 타이밍, `queueCapacity`/`queueUsage`/`deviceCount`/`estimatedMemoryBytes`, 런타임 `enableDiagnostics` 제어.
- ✅ **TextInput · Context 보강**: `ClipboardProvider`, `TextSelectionRange`, `ContextPreset` (`Gameplay`, `CameraControl`, `Editor`, `Ui`, `TextEditing`, `Console`, `ModalDialog`, `Debugging`).
- ✅ **C ABI v2 확장 (v1 하위 호환)**: `afferoryta_post_events_batch`, `afferoryta_backend_get_info`, `afferoryta_device_count`/`get_info`, `afferoryta_snapshot_read`/`version`, `afferoryta_diagnostics_get`, `afferoryta_replay_seek`/`set_paused`.
- ✅ **테스트 · 벤치마크 · 연동 예제**: 스트레스·퍼즈 테스트(`UpgradeV02Tests`), Graphoryta/Interforyta/Nova FFI 연동 예제, v0.2.0 Windows 바이너리 패키지 및 소비자 검증.

## 0.3.0+ — P2 고급 기능 및 상위 프로젝트 통합
- ⬜ Axiontela 0.3.x 공식 릴리스 배포 시 `axiontela.lock.json` 전환 및 Time/Memory/Threading 모듈 재사용 확대 검토
- ⬜ Windows TSF(Text Services Framework) 고급 입력 백엔드 (현재 IMM32 사용)
- ⬜ Wayland `zwp_relative_pointer_v1`, `zwp_pointer_constraints_v1`, `zwp_text_input_v3` 프로토콜 바인딩 완성
- ⬜ GameInput 전체 게임패드/트리거 진동(Impulse Trigger) 및 DualSense/Switch Pro 자이로·적응형 트리거
- ⬜ Sandbox, Interforyta, Graphoryta 실제 저장소 마이그레이션 및 통합 검증
- ⬜ Windows/Linux/macOS ARM64 패키징 검증 및 실제 8 kHz 마우스 하드웨어 측정

## 1.0.0 — API 및 ABI 안정화
- ⬜ 공개 C++ 헤더 및 C ABI v1/v2 동결, `abi_v1` 전환
