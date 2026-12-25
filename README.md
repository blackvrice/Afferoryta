# Afferoryta

**Afferoryta**(Afferent + -oryta)는 크로스 플랫폼 입력 SDK입니다. 입력 장치가 보내는 신호를 모으고 정규화해서 애플리케이션에 전달합니다.
특정 엔진이나 애플리케이션에 묶여 있지 않으며, 게임 클라이언트(Sandbox), GUI 프레임워크(Genesyra), Graphics SDK 애플리케이션, Nova 언어, 데스크톱 및 시뮬레이션 프로그램에서 함께 쓰도록 만들었습니다.

- C++23 · CMake ≥ 3.28 · 네임스페이스 `afferoryta` (ABI 인라인 네임스페이스 `abi_v0_2`)
- 우산 타깃 `Afferoryta::Afferoryta`, 모듈 타깃 `Afferoryta::<Module>`, C ABI 공유 라이브러리 `Afferoryta::C` (C API v2)
- 필수 의존성은 **Axiontela 0.1.0** (실제 배포된 최신 안정 패키지; Axiontela 0.3.0 소스 호환 검증 완료, 공식 0.3.x 릴리스 대기 중)입니다. Serivexa, SDL3, GLFW는 선택 통합입니다.
- 상태: **0.2.0 (개발 중)**. 플랫폼별 지원 현황과 릴리스 차단 요소는 [docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md)와 [ROADMAP.md](ROADMAP.md)에 그대로 적어 두었습니다.

## 빠른 시작

```cpp
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Platform.hpp>

using namespace afferoryta;

InputSystem input;
input.setBackend(createDefaultBackend());                 // Windows: Win32Backend. 다른 OS: Headless (0.1.0)
WindowId win = *input.registerWindow({.native = {NativeWindowKind::Win32, hwnd}});

ActionMap actions("Gameplay");
ActionId jump = actions.addAction("Jump", ActionType::Digital)
                    .bind(Key::Space)
                    .bind(GamepadButton::South);
ActionId move = actions.addAction("Move", ActionType::Axis2D)
                    .bindComposite(Key::W, Key::S, Key::A, Key::D)
                    .bind(GamepadStick::Left, Processor::deadZone(0.2f));
ContextId gameplay = input.contexts().create({.name = "Gameplay"}, std::move(actions));
input.contexts().push(gameplay);

// 매 프레임
input.update();
const ActionState& a = input.contexts().state(gameplay);
if (a.pressed(jump)) { /* … */ }
Vec2 m = a.axis2D(move);
```

창 프로시저에서는 `win32Backend->handleMessage({hwnd, msg, wp, lp})`를 호출합니다. 반환값의 `handled`가 참이면 `result`를 그대로 돌려주세요. `Win32BackendOptions::subclassWindows = true`로 설정하면 이 연결을 자동으로 처리합니다.

## 빌드

```powershell
.\build.cmd --preset windows-msvc
.\build.cmd --build --preset windows-msvc-release
ctest --test-dir build\windows-msvc -C Release
```

Linux와 macOS에서는 `cmake --preset linux-gcc` 또는 `cmake --preset macos-appleclang`을 사용합니다(CI에서 빌드하고 테스트합니다).

| 옵션 | 기본값 | 의미 |
|---|---|---|
| `AFFERORYTA_MODULE_<NAME>` | ON | 모듈 켜기/끄기. 의존하는 모듈은 자동으로 켜집니다 (`cmake/AfferorytaModuleGraph.cmake`) |
| `AFFERORYTA_BUILD_C_SHARED` | ON | C ABI 공유 라이브러리 `afferoryta_c` |
| `BUILD_SHARED_LIBS` | OFF | C++ 모듈을 공유 라이브러리로 빌드 |
| `AFFERORYTA_INTEGRATION_SERIVEXA` / `_SDL` | AUTO | 해당 패키지나 헤더를 찾으면 빌드합니다 |
| `AFFERORYTA_INTEGRATION_GLFW` | ON | GLFW 어댑터. 헤더 전용이며 GLFW 의존성이 없습니다 |
| `AFFERORYTA_BUILD_TESTS` / `_EXAMPLES` / `_BENCHMARKS` | 최상위 프로젝트일 때 ON / ON / OFF | |
| `AFFERORYTA_ENABLE_SANITIZERS` / `_TSAN` | OFF | ASan+UBSan / TSan |

## 바이너리 패키지로 사용

```cmake
find_package(Afferoryta 0.2 CONFIG REQUIRED)
target_link_libraries(Application PRIVATE Afferoryta::Afferoryta)
```

패키지 형식과 잠금 파일 모드는 [docs/PACKAGING.md](docs/PACKAGING.md)에서 설명합니다. 소스 트리 없이 패키지만으로 빌드하는 외부 프로젝트 예제는 [examples/12_package_consumer](examples/12_package_consumer)에 있습니다.

## 문서

| 문서 | 내용 |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | 모듈 구성, 의존 그래프, 데이터 흐름, 설계 결정 |
| [docs/API.md](docs/API.md) | 공개 C++ API 안내 |
| [docs/THREADING.md](docs/THREADING.md) | 실행 모델, 스레드 안전성, 이벤트 순서, 큐 크기와 넘침 정책 |
| [docs/C_API.md](docs/C_API.md) | C ABI: 핸들, 오류, 수명, 스레드 규칙, Nova/C#/Rust/Python/Lua 사용법 |
| [docs/PLATFORM_SUPPORT.md](docs/PLATFORM_SUPPORT.md) | 운영체제와 기능별 지원 현황(구현됨, 미구현, 미검증) |
| [docs/INTEGRATION.md](docs/INTEGRATION.md) | Sandbox, Genesyra, Graphics SDK, SDL3, GLFW, Serivexa, Nova 연동 |
| [docs/BENCHMARKS.md](docs/BENCHMARKS.md) | 측정 환경과 실측 결과 |
| [docs/MANUAL_VERIFICATION.md](docs/MANUAL_VERIFICATION.md) | 실제 장치가 필요한 수동 검증 절차 |
| [docs/SDK_ANALYSIS.md](docs/SDK_ANALYSIS.md) | 기존 SDK와 Sandbox 입력 코드 분석, 재사용 및 중복 제거 대상 |
| [docs/MIGRATION_0_1_TO_0_2.md](docs/MIGRATION_0_1_TO_0_2.md) | 0.1 → 0.2 마이그레이션 가이드 |
| [ROADMAP.md](ROADMAP.md) · [CHANGELOG.md](CHANGELOG.md) | 단계별 계획과 변경 내역 |

## 라이선스

[LICENSE](LICENSE)를 참고하세요. 서드파티 고지는 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)에 있습니다.
