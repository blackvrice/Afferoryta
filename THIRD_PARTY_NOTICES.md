# Third-Party Notices

## 바이너리 패키지에 포함되는 것

없음. Afferoryta 라이브러리와 `afferoryta_c` 공유 라이브러리는 Afferoryta 소스와 **Axiontela 0.1.0**(MIT, 같은 저자의 SDK)으로만 빌드됩니다.
`afferoryta_c`에는 Axiontela가 정적으로 링크되어 들어갑니다.

## 저장소에만 있는 것 (패키지에는 들어가지 않음)

| 구성 요소 | 위치 | 라이선스 | 용도 |
|---|---|---|---|
| doctest 2.5.0 | `tests/third_party/doctest` | MIT (`tests/third_party/doctest/LICENSE.txt`) | 단위 테스트 |

## 선택 통합 (Afferoryta가 포함하거나 재배포하지 않음)

| 구성 요소 | 라이선스 | 비고 |
|---|---|---|
| Serivexa 0.1.0 | MIT | `Afferoryta::SerivexaProfile`을 빌드할 때만 링크합니다 |
| SDL3 | zlib | `Afferoryta::Sdl3` 헤더를 포함하는 애플리케이션이 직접 링크합니다 |
| GLFW | zlib | 의존하지 않습니다. 어댑터는 GLFW 콜백 인자(정수)만 받습니다 |

## 운영체제 라이브러리 (Windows)

`user32`, `imm32`, `comctl32`를 링크하며, XInput(`xinput1_4.dll` → `xinput9_1_0.dll`)은 실행 중에 동적으로 불러옵니다.

## 출처 표시

`src/platform/keymaps/KeyMaps.cpp`의 스캔 코드 표 일부는 같은 저자의 Sandbox(`platform/windows/Win32KeyMap.cpp`,
`platform/linux/X11KeyMap.cpp`, `platform/macos/MacKeyMap.cpp`)에서 옮겨 와 확장한 것입니다.
