# Afferoryta 모듈 의존 그래프 — 단일 진실원.
#
# CMakeLists.txt (타깃 생성) 와 tools/check_module_deps.cmake (include 검사) 가 같이 읽는다.
# 규칙
#   - AFFERORYTA_MODULES 는 위상 순서다: 모듈은 자기보다 앞에 있는 모듈에만 의존할 수 있다 (순환 금지).
#   - AFFERORYTA_MODULE_DEPS_<M>           : 직접 include 하는 Afferoryta 모듈.
#   - AFFERORYTA_MODULE_AXIONTELA_DEPS_<M> : 직접 include 하는 Axiontela 모듈 (Axiontela::<Name>).
#   - 모듈 이름은 PascalCase (타깃 Afferoryta::<Name>), 디렉터리는 snake_case (include/afferoryta/<dir>, src/<dir>).
#   - Afferoryta 는 Axiontela 에만 필수로 의존한다. Serivexa · GLFW · SDL · GUI 프레임워크는 integrations/ (선택) 에서만.
#
#   Core           공통 자료형 · 오류 · 시간 (Timestamp) · ID (DeviceId · WindowId) · 좌표계 · Capability
#   Device         장치 정보 · 장치 레지스트리 (핫플러그 · 세대 · 가상 장치 구분)
#   Keyboard       물리 Key · 수정자 · 논리 키 (레이아웃) · KeyboardState (비트셋)
#   Mouse          MouseButton · MouseState · 커서 모드 · 더블클릭 판정
#   Gamepad        버튼 · 축 · 데드존 · 응답 곡선 · 장치 종류 · 매핑 · 플레이어 슬롯
#   Touch          접촉점 · 멀티터치 상태
#   Pen            스타일러스 상태 (압력 · 기울기 · 회전 · 지우개 · 호버)
#   Event          InputEvent (64 바이트 POD) · 링 버퍼 큐 · 다중 생산자 큐 · 구독/소비 · 스냅샷 빌더
#   TextInput      UTF-8 텍스트 입력 · IME 조합 상태 · 텍스트 클라이언트 인터페이스
#   Haptic         진동 효과 · 백엔드 인터페이스 · 지속시간 관리
#   Gesture        탭 · 더블탭 · 롱프레스 · 스와이프 · 드래그 · 핀치 · 회전 · 팬
#   Binding        입력 소스 · 바인딩 (단일 · 조합 · 복합 · 시퀀스) · 문자열 형식 · 충돌 검사
#   Action         액션 맵 · 트리거 · 수정자 (프로세서) · 평가기 · 틱 프레임 인코딩 · 리바인드 캡처
#   Context        입력 컨텍스트 스택 · 우선순위 · 모달 · 소비 · 필터 · 포커스
#   Input          InputSystem (창 등록 · 이벤트 수신 · 프레임/고정 틱 스냅샷 · 백엔드 인터페이스)
#   Recording      입력 기록 · 재생 · 파일 형식 (버전)
#   VirtualDevice  가상 키보드 · 마우스 · 게임패드 · 터치 · 펜 (애플리케이션 내부 주입)
#   Serialization  입력 프로파일 텍스트 형식 (의존성 없음). JSON 은 integrations/serivexa
#   Diagnostics    통계 · 지연 히스토그램 · 이벤트 문자열화
#   Platform       운영체제 백엔드: Windows (Win32 · Raw Input · XInput · IMM32 · Pointer), headless, 키맵 표
#   FFI            안정 C ABI (afferoryta.h)
set(AFFERORYTA_MODULES
    Core
    Device
    Keyboard
    Mouse
    Gamepad
    Touch
    Pen
    Event
    TextInput
    Haptic
    Gesture
    Binding
    Action
    Context
    Input
    Recording
    VirtualDevice
    Serialization
    Diagnostics
    Platform
    FFI
)

set(AFFERORYTA_MODULE_DEPS_Core "")
set(AFFERORYTA_MODULE_DEPS_Device Core)
set(AFFERORYTA_MODULE_DEPS_Keyboard Core)
set(AFFERORYTA_MODULE_DEPS_Mouse Core)
set(AFFERORYTA_MODULE_DEPS_Gamepad Core)
set(AFFERORYTA_MODULE_DEPS_Touch Core)
set(AFFERORYTA_MODULE_DEPS_Pen Core)
set(AFFERORYTA_MODULE_DEPS_Event Core Device Keyboard Mouse Gamepad Touch Pen)
set(AFFERORYTA_MODULE_DEPS_TextInput Core Event)
set(AFFERORYTA_MODULE_DEPS_Haptic Core Gamepad)
set(AFFERORYTA_MODULE_DEPS_Gesture Core Event Touch Mouse)
set(AFFERORYTA_MODULE_DEPS_Binding Core Keyboard Mouse Gamepad)
set(AFFERORYTA_MODULE_DEPS_Action Core Device Keyboard Mouse Gamepad Touch Pen Event Binding)
set(AFFERORYTA_MODULE_DEPS_Context Core Event Binding Action)
set(AFFERORYTA_MODULE_DEPS_Input Core Device Keyboard Mouse Gamepad Event TextInput Haptic Action Context)
set(AFFERORYTA_MODULE_DEPS_Recording Core Device Event)
set(AFFERORYTA_MODULE_DEPS_VirtualDevice Core Device Keyboard Mouse Gamepad Touch Pen Event Input)
set(AFFERORYTA_MODULE_DEPS_Serialization Core Binding Action)
set(AFFERORYTA_MODULE_DEPS_Diagnostics Core Device Keyboard Mouse Gamepad Event Input)
set(AFFERORYTA_MODULE_DEPS_Platform Core Device Keyboard Mouse Gamepad Touch Pen Event TextInput Haptic Input)
set(AFFERORYTA_MODULE_DEPS_FFI Core Device Keyboard Mouse Gamepad Event TextInput Binding Action Context Input
    Recording VirtualDevice Serialization Platform)

set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Core Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Device Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Keyboard Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Mouse Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Gamepad Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Touch Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Pen Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Event Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_TextInput Base Text)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Haptic Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Gesture Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Binding Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Action Base Utility Serialization)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Context Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Input Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Recording Base Utility Serialization IO)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_VirtualDevice Base Text)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Serialization Base IO)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Diagnostics Base)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_Platform Base Text Diagnostics)
set(AFFERORYTA_MODULE_AXIONTELA_DEPS_FFI Base)

# 이 SDK 가 쓰는 Axiontela 모듈 전체 (find_package COMPONENTS)
set(AFFERORYTA_AXIONTELA_COMPONENTS Base Text Utility Serialization IO Diagnostics)
