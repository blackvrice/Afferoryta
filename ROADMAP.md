# Afferoryta Roadmap

상태 표시는 다음 네 가지입니다.
- ✅ 구현했고 자동 테스트를 통과함
- 🟡 구현했지만 실제 장치나 OS에서 검증하지 않았거나 일부만 구현함
- ⬜ 미구현
- 🔁 다른 단계로 넘김

Stub, Headless, 가상 장치는 운영체제 기능을 구현한 것으로 치지 않습니다.
현재 코드는 단일 0.1.0 개발 버전입니다. 원래 계획은 아래 각 단계를 별도 버전으로 내는 것이었지만, 공통 기반을 먼저 만들다 보니 여러 단계의 범위를 한 번에 구현했습니다. 버전 태그는 아직 만들지 않았습니다.

## 0.1.0 — 프로젝트 기반, Core, Device, Event
- 요구사항: CMake 모듈 그래프, 프리셋, 설치와 패키지 규칙(형제 SDK와 동일), Axiontela 잠금 파일, Core 자료형, Capability, 장치 레지스트리, 이벤트 큐와 디스패처
- 완료 기준: Windows, Linux, macOS CI에서 빌드되고, 패키지 → 외부 소비자 빌드를 검증
- 테스트: EventTests(큐 넘침, 합치기, sequence, 멀티스레드 post, 디스패처), 모듈 의존 검사
- 의존성: Axiontela 0.1.0(Base, Utility, Text, Serialization, IO)
- 상태: ✅ Windows에서 검증. 🟡 Linux와 macOS CI 작업은 작성만 했고 이 개발 환경에서 실행하지는 않았습니다

## 0.2.0 — Keyboard, Mouse, Windows Backend
- 요구사항: 물리 키와 논리 문자, 수정자, 반복, 지속 시간, Raw Input, 상대 마우스, 고해상도 휠, 더블클릭, 커서 숨김/가두기/잠금, DPI
- 완료 기준: Win32Backend가 실제 창에서 동작하고, 포커스를 잃어도 키가 눌린 채 고정되지 않음
- 테스트: DeviceStateTests, 수동 검증 W-1~W-6
- 상태: ✅ 상태 로직. 🟡 Win32Backend는 실행해서 Raw Input 장치 열거까지 확인했고, 키와 마우스 상호작용은 수동 검증이 필요합니다

## 0.3.0 — Gamepad, Hot Plug, Haptic
- 요구사항: 공통 패드 상태, 데드존과 곡선, 핫플러그, 슬롯과 플레이어, 배터리, 진동, Capability 조회
- 상태: ✅ 공통 로직과 가상 패드. 🟡 XInput 백엔드는 구현했지만 실제 패드로 검증하지 않았습니다(이 환경에 패드 없음)
- ⬜ GameInput, DualSense/Switch 전용 기능(자이로, 터치패드, 적응형 트리거), Windows HID 일반 조이스틱, 휠, 플라이트 스틱. 현재는 SDL3 통합을 쓰면 SDL이 지원하는 범위에서 사용할 수 있습니다

## 0.4.0 — Action, Binding, Remapping
- 상태: ✅ 액션 타입 4종, 트리거 10종(Press, Release, Hold, Tap, DoubleTap, Repeat, Toggle, Chord, Sequence, AxisThreshold), 프로세서 8종, 재바인딩, 충돌 감지, 기본값 복원, 장치 묶음 자동 전환 감지, 프로파일

## 0.5.0 — Context, Multi-Window, Focus
- 상태: ✅ 컨텍스트 스택, 소비와 전파, 모달, 장치와 액션 필터, 창 바인딩, 전환 이벤트, 포커스 잃음 처리, 다중 창 등록. 🟡 실제 다중 창은 예제 05로 수동 검증해야 합니다

## 0.6.0 — Text Input, IME, Touch, Pen
- 상태: ✅ 플랫폼 독립 조립기와 한글 조합 테스트(중복, 유실, Backspace). 🟡 IMM32 백엔드는 실제 IME로 수동 검증이 필요합니다. 🟡 WM_POINTER 터치와 펜은 장비가 없어 검증하지 못했습니다
- ⬜ TSF(Text Services Framework). 현재는 IMM32를 쓰고, TSF 기반 IME는 Windows의 IMM32 호환 계층을 거쳐 동작합니다

## 0.7.0 — Linux, macOS Backend
- 상태: ⬜ **네이티브 백엔드 미구현.** 키 맵(evdev, xkb keycode, macOS keyCode, HID)만 구현하고 테스트했습니다
- 대안: SDL3 통합 백엔드(`Afferoryta::Sdl3`)를 쓰면 Linux(X11/Wayland, IBus/Fcitx5 IME 포함)와 macOS에서 입력을 받을 수 있습니다. 🟡 SDL3 헤더로 컴파일만 확인했습니다
- 남은 작업: Wayland(`wl_seat`, `zwp_relative_pointer_v1`, `zwp_pointer_constraints_v1`, `zwp_text_input_v3`, xkbcommon), X11(XInput2, XIM), evdev 게임패드(사용자 권한으로 접근 가능한 `/dev/input/event*`만), macOS(NSEvent, NSTextInputClient, GameController.framework, IOHIDManager). 일반 데스크톱 앱이 장치 파일 권한을 따로 요구하지 않도록 설계합니다

## 0.8.0 — Recording, Replay, Fixed Tick, Virtual Device
- 상태: ✅ 기록 파일 v1, 재생(Preserve/Rebase, 속도, 일시 정지, seek, 틱 단위), 결정적 재생 테스트(액션 상태 해시 비교), 고정 틱(프레임과 독립, 누락과 중복 없음), 가상 장치 5종

## 0.9.0 — C ABI, Serialization, Benchmark, Binary Package
- 상태: ✅ C ABI(순수 C 테스트), 텍스트 프로파일, Serivexa JSON 통합, 벤치마크(실측은 docs/BENCHMARKS.md), 패키지 스크립트와 소비자 검증. 🟡 GitHub Releases 업로드는 하지 않았습니다(저장소 공개와 배포는 사용자가 결정)

## 0.10.0 — Sandbox, Genesyra 통합 검증
- ⬜ Sandbox의 `platform/common/InputSystem`, `ActionMap`, 키 맵을 Afferoryta 바이너리 패키지로 대체하는 마이그레이션 브랜치(별도 작업, docs/SDK_ANALYSIS.md)
- ⬜ Genesyra(또는 GraphicsUI)의 TextBox와 CodeEditor를 `TextInputClient`에 연결하는 어댑터

## 0.11.0 — 성능 최적화, 안정성
- ⬜ Linux와 macOS에서 벤치마크, 실제 8 kHz 마우스로 측정, 장시간 퍼징(기록 파일과 프로파일 파서)

## 1.0.0 — API와 ABI 안정화
- ⬜ 공개 헤더 동결, ABI 네임스페이스 `abi_v1`, C ABI v1 동결, 문서 완성
