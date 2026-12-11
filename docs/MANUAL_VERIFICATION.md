# 수동 검증 절차 (실제 장치 필요)

자동 테스트는 Headless 백엔드와 가상 장치로 공통 로직을 검증합니다. 아래 항목은 실제 OS 입력과 장비가 필요하므로 CI에서 돌리지 않습니다.
결과는 이 파일 아래쪽 기록 표에 날짜, 장비, 결과를 적어 남깁니다.

빌드: `.\build.cmd --build --preset windows-msvc-debug`. 실행 파일은 `build\windows-msvc\bin\Debug\` 아래에 있습니다.

## Windows

| ID | 예제 | 절차 | 기대 결과 |
|---|---|---|---|
| W-1 | `afferoryta_example_basic` | 글자, 숫자, F키, 방향키, 키패드를 누르고 뗌 | pressed/released와 지속 시간이 출력됨. 키는 물리 위치로 보고됨(AZERTY 배열에서 "A" 글자가 찍히는 자리는 `Key::Q`로 보고되고, 논리 문자는 `a`) |
| W-2 | basic | 왼쪽/오른쪽 Shift를 함께 눌렀다가 하나씩 뗌. AltGr(독일/프랑스 배열), PrintScreen | 각 키가 따로 보고되고, AltGr에서 LeftCtrl이 가짜로 남지 않음. PrintScreen은 pressed와 released가 모두 나옴 |
| W-3 | basic | 키를 누른 채 Alt+Tab | 창이 포커스를 잃으면 released가 출력되고, 다시 돌아와도 눌린 채 고정되지 않음 |
| W-4 | basic | L(상대 마우스 모드)을 켜고 마우스를 이동 | 커서가 숨고 창에 갇히며 raw delta가 출력됨. L을 다시 누르면 원래대로 |
| W-5 | basic | 더블클릭, 휠, 가로 휠(지원 마우스), 고해상도 휠 | clicks=2, 휠은 소수 단위 |
| W-6 | basic | 125%/150% DPI 모니터 사이로 창을 옮김 | 위치가 논리 좌표로 일관됨 |
| W-7 | `afferoryta_example_ime` | Microsoft 한국어 IME: "한글 입력" → Space → Backspace 3번 → "가나" → 다른 창 클릭 | compose와 commit이 순서대로 나오고 글자 중복이 없음. Backspace는 조합 중에는 조합만 지우고, 조합이 끝난 뒤에는 확정 글자를 지움. 포커스를 잃을 때 "나"가 확정됨(유실 없음) |
| W-8 | ime | 일본어 IME: "にほんご" 입력 → 변환 → 확정. 중국어 병음 IME: "zhongwen" → 후보 선택 | 조합, 변환 대상 절, commit. 후보 창이 캐럿 근처(set_rect 위치)에 뜸 |
| W-9 | `afferoryta_example_gamepad` | Xbox 패드 연결/해제(USB, Bluetooth), 모든 버튼과 축, South 버튼으로 진동 | 장치 목록이 갱신되고, 축 범위는 −1..1이며 위쪽이 +. 진동이 200 ms 지속. 배터리 상태 표시(무선 패드) |
| W-10 | gamepad | 패드 4개 동시 연결 | 슬롯 0~3. 하나를 해제해도 다른 슬롯은 유지됨 |
| W-11 | `afferoryta_example_multiwindow` | 두 창을 번갈아 클릭하며 Ctrl+S와 WASD 입력 | 포커스가 있는 창의 컨텍스트만 activated. 다른 창의 입력이 섞이지 않음 |
| W-12 | basic(터치 화면, 펜 장비) | 손가락 두 개로 터치, 펜 압력, 기울기, 지우개, 호버 | `WM_POINTER` 경로(이 버전은 콘솔 출력을 추가해야 확인 가능. 예제 10의 진단 출력으로 확인) |
| W-13 | `afferoryta_example_diagnostics` | 실제 마우스를 빠르게 이동(1 kHz 이상 마우스) | 큐 통계에서 버림 0, 넘침 0 |

## SDL3 / GLFW 통합

| ID | 절차 | 기대 결과 |
|---|---|---|
| S-1 | SDL3 애플리케이션에서 `Sdl3Backend`로 W-1, W-4, W-7, W-9를 반복(Windows, Linux X11/Wayland + IBus/Fcitx5, macOS) | 같은 결과. 조합은 TEXT_EDITING을 거침 |
| G-1 | GLFW 애플리케이션에서 `GlfwAdapter`로 W-1, W-5, W-9를 반복 | 같은 결과(IME 조합 표시는 GLFW 제한으로 없음) |

## 기록

| 날짜 | ID | 장비 / OS | 결과 | 비고 |
|---|---|---|---|---|
| 2026-12-11 | 장치 열거 | Windows 11, Razer 키보드와 마우스 | ✅ Raw Input으로 키보드와 마우스 장치(VID/PID)를 열거함(예제 10) | 키 입력, IME, 패드, 터치는 아직 수행하지 않음 |
