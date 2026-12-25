# Changelog

이 파일은 [Keep a Changelog](https://keepachangelog.com/ko/1.1.0/) 형식을 따르며, 버전은 SemVer를 따릅니다. 0.x에서는 MINOR가 같아야 ABI가 호환됩니다.

## [0.2.0] — 개발 중 (Windows x64 검증 완료, Axiontela 0.3.x 공식 릴리스 및 Linux/macOS 실기기 검증 대기)

### 추가
- **Event / Snapshot**:
  - `ConcurrentEventQueue::pushBatch`, `InputSystem::postBatch` (단일 락 배치 제출 — 4스레드 경합 기준 단건 대비 4.3배 처리량 향상)
  - `ImmutableSnapshotBuffer` (`<afferoryta/event/SnapshotBuffer.hpp>`): 4-슬롯 + 슬롯별 `shared_mutex` 기반 다중 리더 스레드 안전 불변 스냅샷 버퍼(0 할당, TSan 안전)
  - `InputSnapshot::version`, `InputSnapshot::isTick`, `InputSystem::readFrameSnapshot`/`readTickSnapshot`/`readFrameSnapshotIfNewer`
  - 고해상도 휠 이벤트 병합(`coalesceEvents`에서 `MouseWheel` 누적, Critical 이벤트는 병합 금지)
- **Fixed Tick**: `FixedTickScheduler` (`<afferoryta/input/FixedTick.hpp>`): 사용자 정의 틱레이트/간격, `pause()`/`resume()`, `maxStepsPerFrame`
- **Platform**:
  - 백엔드 선택·조회 API: `BackendKind` 확장(`Auto`, `Win32`, `GameInput`, `X11`, `Wayland`, `Cocoa`, `Sdl3`, `Glfw`, `Headless`, `Custom`), `BackendDescriptor`, `BackendCreationResult`, `availableBackends()`, `createBackend()`, `BackendPermissionState`
  - `Win32Backend`: 다중 키보드 Raw Input 장치 ID 추적(중복 키 이벤트 없음), `enableCursorCapture` 옵션, `GameInput.dll` 동적 로드 탐지 및 XInput 자동 폴백·진단
  - Linux 네이티브 백엔드 기반: `WaylandBackend`, `X11Backend`, `EvdevGamepadBackend` (`include/afferoryta/platform/LinuxBackend.hpp`, `src/platform/linux/`, non-root 설계)
  - macOS 네이티브 백엔드 기반: `CocoaBackend` (`include/afferoryta/platform/CocoaBackend.hpp`, Objective-C++ `src/platform/macos/CocoaBackend.mm`)
- **TextInput · Context · Diagnostics**:
  - `ClipboardProvider`, `TextSelectionRange`, `ContextPreset` / `makeContextConfig()`
  - `InputSystemConfig::enableDiagnostics` 및 `InputSystemStats` SDK 내부 monotonic 타이밍(`lastPollTimeNs`, `lastSnapshotTimeNs`, `lastActionEvalTimeNs`, `lastUpdateTimeNs`), `queueCapacity`, `queueUsage`, `deviceCount`, `estimatedMemoryBytes`
- **C ABI v2 (v1 하위 호환)**: `afferoryta_post_events_batch`, `afferoryta_backend_get_info`, `afferoryta_device_count`, `afferoryta_device_get_info`, `afferoryta_snapshot_version`, `afferoryta_snapshot_read`, `afferoryta_diagnostics_get`, `afferoryta_replay_seek`, `afferoryta_replay_set_paused`
- **예제 · 테스트 · 문서**: Graphoryta/Interforyta/Nova FFI 연동 예제(`13_graphoryta_integration`, `14_interforyta_integration`, `15_nova_ffi_integration`), 스트레스·퍼즈 테스트(`UpgradeV02Tests`), `docs/MIGRATION_0_1_TO_0_2.md`

### 수정
- `CMakeLists.txt`: `SOURCE` 모드에서 `Axiontela` 버전 추출 정규식 이스케이프 오류(`^project\\(Axiontela VERSION`) 수정 및 호환성 테스트용 `AFFERORYTA_AXIONTELA_ALLOW_VERSION_OVERRIDE` 옵션 추가
- `Win32Backend`: MSVC Debug 빌드에서 `XINPUT_GAMEPAD_*` → `WORD` 축소 변환 경고(C4244) 제거

---

## [0.1.0] — 미배포 (개발 중)

ROADMAP의 0.1.0부터 0.9.0까지 범위 가운데 아래 항목을 먼저 구현했습니다. 완료 여부는 ROADMAP.md와 docs/PLATFORM_SUPPORT.md를 기준으로 판단합니다.

### 추가
- Core, Device, Event: 64바이트 `InputEvent`, 미리 할당한 링 버퍼 `EventQueue`(넘침 및 합치기 정책), 스레드 안전 `ConcurrentEventQueue`(빈틈없는 sequence), `EventDispatcher`(우선순위, 소비, RAII 구독), Capability 시스템, 장치 레지스트리(persistentKey로 재연결)
- Keyboard, Mouse, Gamepad, Touch, Pen 상태: 비트셋 키 상태, 물리 키와 논리 문자 구분(`KeyboardLayout`), 원 마우스 이동, 고해상도 휠, 더블클릭, 데드존과 응답 곡선, 배터리, 플레이어 슬롯
- TextInput: IME 조합 조립기(`TextInputAssembler`), `TextInputClient` 인터페이스, UTF-8과 UTF-16 변환
- Gesture(Tap, DoubleTap, LongPress, Swipe, Drag, Pinch, Rotate, Pan), Haptic(지속 시간 및 강도 관리)
- Binding, Action: Digital/Axis1D/2D/3D, 트리거 10종, 프로세서 8종, 텍스트 바인딩 형식, 재바인딩(`RebindSession`, 충돌 정책 4종), 기본값 복원, 결정적 액션 프레임 인코딩과 해시
- Context: 우선순위 스택, 입력 소비와 전파, 모달, 텍스트 입력 컨텍스트, 장치와 액션 필터, 창 포커스 바인딩, 전환 이벤트
- Input: `InputSystem`(프레임 및 고정 틱 스냅샷, 포커스 잃음 처리, 큐 넘침 시 입력 해제, 텍스트 입력 중 게임 키 차단)
- Recording, VirtualDevice: 기록 파일 형식 v1(체크섬), 재생(속도, 일시 정지, seek, 틱 단위), 가상 키보드, 마우스, 패드, 터치, 펜
- Serialization: 텍스트 프로파일. 선택 통합으로 Serivexa JSON 프로파일
- Diagnostics: 이벤트, 스냅샷, 장치 설명, 지연 히스토그램
- Platform: **Win32Backend**(키보드, Raw Input 마우스, IMM32 IME, WM_POINTER 터치와 펜, XInput, 커서 모드, DPI), Headless 백엔드, Win32/evdev/xkb/macOS/HID 키 맵
- FFI: C ABI(`afferoryta.h`, `afferoryta_c`)
- 통합: SDL3 백엔드(헤더 전용), GLFW 어댑터(헤더 전용), Serivexa JSON 프로파일
- 테스트(doctest, 순수 C 테스트), 벤치마크, 예제 12개, 패키지와 소비자 검증 스크립트, GitHub Actions

### 수정 (개발 중 테스트로 발견)
- `ActionUpdateMode::Tick`에서 첫 `consumeTick` 전에 처리된 프레임의 이벤트를 틱이 받지 못하던 문제. `enableTicks()`를 추가했습니다
- 가상 키보드와 마우스가 사라질 때 눌린 키와 버튼이 남던 문제
