# 바이너리 패키지

형제 SDK(Axiontela, Serivexa, Thesoryta)와 같은 형식입니다.

## 만들기

```powershell
.\build.cmd --preset windows-msvc
.\build.cmd --build --preset windows-msvc-debug
.\build.cmd --build --preset windows-msvc-release
cmake -DPRESET=windows-msvc -P tools/package.cmake
cmake -DPACKAGE_DIR=out/packages/Afferoryta-0.1.0-windows-x64-msvc -P tools/test_consumer.cmake
```

## 구성 (`out/packages/Afferoryta-<ver>-<platform>/`)

| 경로 | 내용 |
|---|---|
| `include/afferoryta/**` | 공개 C++ 헤더, 생성된 `core/Version.hpp`, C ABI `ffi/afferoryta.h`, 통합 헤더(GLFW, SDL3, Serivexa) |
| `lib/Afferoryta<Module>.lib`, `…d.lib` | 정적 라이브러리. Release와 Debug(접미사 `d`)를 한 패키지에 담음 |
| `bin/afferoryta_c.dll`, `afferoryta_cd.dll` + `lib/afferoryta_c[d].lib` | C ABI 공유 라이브러리와 가져오기 라이브러리 |
| `lib/cmake/Afferoryta/` | `AfferorytaConfig.cmake`, `ConfigVersion`(SameMinorVersion), `Targets-*.cmake` |
| `lib/cmake/Afferoryta/consumer/` | `AfferorytaDependency.cmake`, `AxiontelaDependency.cmake`, `axiontela.lock.json`(잠금 파일 모드) |
| `docs/`, `LICENSE`, `THIRD_PARTY_NOTICES.md` | 문서와 라이선스 |
| `manifest.json` | 버전, git 커밋, OS, 아키텍처, 컴파일러, ABI 태그, MSVC 런타임, 모듈, Axiontela 버전(EXACT), 라이브러리 체크섬 |
| `checksums.sha256` | 모든 파일의 SHA-256 |
| `*-symbols.zip` | PDB(별도 아카이브) |
| `*.zip.sha256` | 아카이브 체크섬 |

## 버전, ABI, 런타임

- 0.x에서는 MAJOR.MINOR가 같아야 호환되며, 인라인 네임스페이스 `abi_v0_1`이 섞임을 막습니다. C ABI는 `AFFERORYTA_C_API_VERSION`으로 따로 관리합니다.
- Axiontela는 **같은 버전(EXACT)**이 필요합니다. `find_dependency(Axiontela 0.1.0 EXACT)`를 쓰며, 정적 라이브러리라 소비자도 링크합니다. `afferoryta_c`만 쓰는 C 소비자는 실행할 때 DLL 하나만 있으면 됩니다.
- MSVC 런타임은 `AFFERORYTA_MSVC_STATIC_RUNTIME`(기본 OFF, `/MD`)이며 매니페스트에 기록됩니다. 소비자도 같은 런타임을 써야 합니다.
- Windows 시스템 라이브러리 `user32`, `imm32`, `comctl32`는 타깃의 INTERFACE로 전달됩니다.

## GitHub Releases

`.github/workflows/release.yml`은 태그 `v*`를 push하면 패키지를 만들어 Release 초안에 올립니다. 이번 작업에서는 태그를 push하거나 Release를 만들지 않았습니다.

## 크기 실측 (Windows x64, MSVC 19.44, 2026-12-11)

| 항목 | 크기 |
|---|---|
| 패키지 zip | 8.48 MiB(압축 해제 41 MiB, 115 파일) |
| 심볼 zip(PDB) | 15.41 MiB |
| 정적 라이브러리, Release | 21개, 17.5 MiB(가장 큰 것: Action 2.5 MiB, FFI 2.0 MiB, Platform 1.9 MiB) |
| 정적 라이브러리, Debug | 21개, 19.4 MiB |
| `afferoryta_c.dll`(Release / Debug) | 516 KiB / 2.13 MiB |
| 링크된 예제 `afferoryta_example_basic.exe`(Release) | 144.5 KiB |

정적 `.lib` 파일이 큰 이유는 링크 전 단계의 오브젝트(COMDAT, 인라인 템플릿)를 그대로 담기 때문입니다. 실제 실행 파일에 더해지는 크기는 예제와 DLL 크기를 기준으로 보세요.
