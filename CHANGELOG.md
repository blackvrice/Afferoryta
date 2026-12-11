# Changelog

이 파일은 [Keep a Changelog](https://keepachangelog.com/ko/1.1.0/) 형식을 따르며, 버전은 SemVer를 따릅니다. 0.x에서는 MINOR가 같아야 ABI가 호환됩니다.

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
