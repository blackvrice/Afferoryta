# 기존 SDK 및 Sandbox 분석

분석 범위는 이 개발 환경의 `E:\source` 아래 로컬 체크아웃입니다.

## 접근 가능 여부

| 저장소 | 상태 | 사용한 것 |
|---|---|---|
| Axiontela | ✅ 로컬 + 0.1.0 패키지(잠금 파일) | 필수 의존성. 아래 API만 사용 |
| Serivexa | ✅ 로컬 + 0.1.0 패키지 | 선택 통합(JSON 프로파일) |
| Thesoryta | ✅ 로컬 | 빌드, 네이밍, 패키징, 모듈 그래프, 소비자 검증 스크립트 규칙을 그대로 따름 |
| Sandbox | ✅ 로컬(읽기 전용) | 기존 입력 구조 분석. 키 맵 표를 옮겨 옴. 이번 작업에서 수정하지 않음 |
| GraphicsSDK | ✅ 로컬 | SDL3 헤더(`.deps/SDL`)로 어댑터 컴파일만 확인. 의존하지 않음 |
| GraphicsUI | ✅ 로컬 | Genesyra 계열 GUI로 판단해 TextInputClient 연결 방식을 설계. 의존하지 않음 |
| Genesyra | ⬜ 저장소를 찾지 못함 | docs/INTEGRATION.md에 연결 방식만 정리 |
| Cytoryta, Nexoryta, Dynamoryta, Sonoryta | ✅ 로컬 | 직접 의존 금지 대상이며 참조하지 않음 |
| Nova | ⬜ 로컬 체크아웃 없음. FFI 문서는 초안 상태 | docs/C_API.md에 요구사항 정리 |

## Axiontela 0.1.0에서 실제로 쓰는 API

없는 API를 가정하지 않았습니다. 아래는 모두 패키지 헤더에서 확인한 것입니다.

| 영역 | API |
|---|---|
| Base | 기본 자료형(`u8`…`f64`, `usize`), `Error`, `ErrorCode`, `Result<T>`(`std::expected`), `Status`, `makeError` |
| Utility | `Fnv1a64`, `fnv1a64`(액션 이름 해시, 레이아웃 해시, 기록 체크섬) |
| Serialization | `ByteWriter`/`ByteReader`(varint, fixed, f32le, 문자열) |
| IO | `io::readFile`, `io::writeFileAtomic` |
| Text | `utf8::append` |

Axiontela에 없거나 쓰지 않은 것:
- 로깅: Afferoryta는 로그를 남기지 않고 오류를 `Result`로 돌려줍니다.
- 스레드 풀과 lock-free 큐: 필요하지 않습니다(docs/THREADING.md).
- 시간: Afferoryta 자체 `Timestamp`(`steady_clock`)와 `ManualClock`을 씁니다. Axiontela 0.1.0에 단조 시계 API가 없는지는 따로 확인하지 않았으므로, 있다면 다음 버전에서 맞춥니다.

## Sandbox 입력 구조 (읽기 전용 분석)

| 파일 | 줄 수 | 내용 | Afferoryta 대응 |
|---|---|---|---|
| `platform/common/Key.hpp/.cpp` | 92 + 63 | `Key`, `MouseButton`, `Modifiers`, 이름 | `keyboard/Key.hpp`(같은 개념, 키 확장) |
| `platform/common/PlatformEvent.hpp` | 97 | variant 이벤트(KeyDown, TextInput, Mouse…) | `event/InputEvent.hpp`(64바이트 POD + 큐) |
| `platform/common/InputSystem.hpp/.cpp` | 94 + 169 | 프레임 상태, `consume`, `releaseAll`, 캡처 | `input/InputSystem` + `event/InputSnapshot` |
| `platform/common/ActionMap.hpp/.cpp` | 126 + 403 | 이름 기반 액션, 바인딩, 충돌, 재정의 병합 | `action/*`, `binding/*`, `serialization/InputProfile` |
| `platform/common/Gamepad.hpp`, `GamepadSource.cpp` | 68 + 13 | 패드 상태, `IGamepadSource` | `gamepad/*`, `InputBackend` |
| `platform/windows/Win32KeyMap.*`, `XInputMap.*`, `Win32Gamepad.cpp` | 184 + 93 + 85 | 스캔 코드 표, XInput 대응, 폴링 | `platform/KeyMaps`(win32), `Win32Backend`(XInput) |
| `platform/windows/Win32Window.cpp`의 입력 부분 | 일부(전체 729) | WM_KEY*, WM_INPUT, WM_IME_* 처리 | `Win32Backend` |
| `platform/linux/X11KeyMap.*`, `WaylandInput.*` | 132 + 384 | evdev, xkb 키 맵, Wayland seat 입력과 text-input-v3 | 키 맵 ✅. Wayland 백엔드 ⬜(0.7.0에서 Sandbox 구현을 기준으로 옮길 예정) |
| `platform/macos/MacKeyMap.*` | 193 | macOS keyCode 표 | `platform/KeyMaps`(macos) |
| `apps/client/DefaultInput.*` | 91 | 기본 바인딩 | 애플리케이션 쪽에 남음(Afferoryta의 `ActionMap`으로 표현) |

관련 ADR: 0033(X11 XInput2 raw, XIM), 0034(Wayland xkbcommon, text-input-v3), 0102(키 재정의 JSON), 0103/0104(게임 UI 텍스트 입력 클라이언트),
0107(XInput UI 내비게이션), 0128(IME 영역), 0143(입력 컨텍스트, 메뉴가 게임 키 소비), 0160(게임패드 바인딩과 트리거), 0276(리플레이 타임라인).
Afferoryta의 설계(컨텍스트 소비, TextInputClient, 트리거, 기록)는 이 결정들을 일반화한 것입니다.

## 재사용한 것과 중복을 없앤 것

- **재사용**: 스캔 코드, evdev, macOS 키 표(출처를 THIRD_PARTY_NOTICES.md에 표시), 컨텍스트 소비 개념(ADR 0143), IME 영역 계약(ADR 0128).
- **Sandbox에서 제거 가능한 중복 코드**(마이그레이션 브랜치에서, 기능 동등성 검증 후):
  `platform/common/{Key,InputSystem,ActionMap,Gamepad,GamepadSource}.*`, `PlatformEvent.hpp`의 입력 이벤트 부분,
  `platform/windows/{Win32KeyMap,XInputMap,Win32Gamepad}.*`, `Win32Window.cpp`의 입력 메시지 처리, `platform/macos/MacKeyMap.*`,
  `platform/linux/X11KeyMap.*`. 합계는 대략 2,000줄 이상입니다(줄 수는 위 표 기준).
  `WaylandInput.*`는 Afferoryta의 Wayland 백엔드(⬜)가 나온 뒤에 제거할 수 있습니다.
- **제거하지 않음**: 창 생성(`Win32Window`, `X11Window`, `WaylandWindow`, `CocoaWindow`). Afferoryta는 창을 만들지 않기 때문입니다.
