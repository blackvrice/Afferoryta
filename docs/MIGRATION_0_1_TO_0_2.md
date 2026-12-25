# Afferoryta 0.1 → 0.2 마이그레이션 가이드

## 1. CMake 및 ABI 변경

- 패키지 버전이 `0.1`에서 `0.2`로 변경되었습니다.
  ```cmake
  find_package(Afferoryta 0.2 CONFIG REQUIRED)
  target_link_libraries(Application PRIVATE Afferoryta::Afferoryta)
  ```
- C++ 인라인 네임스페이스가 `afferoryta::abi_v0_1`에서 `afferoryta::abi_v0_2`로 변경되었습니다. 0.1로 빌드된 바이너리와 0.2 헤더를 섞을 수 없으며, 재컴파일이 필요합니다. 소스 레벨 API는 대부분 하위 호환됩니다.
- C ABI(`afferoryta/ffi/afferoryta.h`)는 `AFFERORYTA_C_API_VERSION`이 `2`로 증가했습니다. v1의 모든 함수와 구조체 배치를 그대로 유지하며, 신규 API만 끝에 추가했습니다.

## 2. 플랫폼 백엔드 선택 API

- 기존 `createDefaultBackend()`는 계속 동작합니다.
- 상세 진단(Headless 폴백 여부, 권한 상태, 사용 가능한 백엔드 목록)이 필요하면 `createBackend()`와 `availableBackends()`를 사용하세요.
  ```cpp
  auto created = afferoryta::createBackend({.kind = afferoryta::BackendKind::Auto});
  if (created.fellBackToHeadless) {
      // created.diagnostic 에 원인이 기록됩니다
  }
  input.setBackend(std::move(created.backend));
  ```
- `BackendKind::Default`는 `BackendKind::Auto`의 별칭으로 유지됩니다.

## 3. 멀티스레드 스냅샷 읽기 (신규)

- 0.1에서는 `input.frame()` / `input.tick()`을 입력 스레드에서만 읽을 수 있었습니다.
- 0.2부터 `InputSystem`이 `update()` 및 `consumeTick()` 완료 시 내부 `ImmutableSnapshotBuffer`에 불변 스냅샷을 게시합니다.
- 렌더 스레드, 시뮬레이션 스레드, UI 스레드에서 다음 함수들을 **아무 스레드에서나 동시에** 호출할 수 있습니다(힙 할당 0회, TSan 안전).
  ```cpp
  afferoryta::InputSnapshot snap;
  if (input.readFrameSnapshotIfNewer(lastVersion, snap)) {
      lastVersion = snap.version;
      // snap 읽기 전용 사용
  }
  ```
- `InputSnapshot`에 `version`(단조 증가)과 `isTick`(프레임/틱 구분) 필드가 추가되었습니다.

## 4. 배치 이벤트 제출 및 고정 틱 스케줄러

- 고빈도 마우스(4~8 kHz)나 다중 생산자 환경에서는 `InputSystem::postBatch(events)` 또는 `afferoryta_post_events_batch()`를 사용하면 단일 락 획득으로 여러 이벤트를 제출할 수 있습니다.
- 고정 틱 시뮬레이션(예: Sandbox)은 특정 틱레이트를 하드코딩하지 않는 `FixedTickScheduler` (`<afferoryta/input/FixedTick.hpp>`)를 사용해 `pause()`/`resume()` 및 누적 스텝을 관리할 수 있습니다.

## 5. Axiontela 의존성 참고

- `axiontela.lock.json`은 현재 GitHub에 실제 배포된 최신 안정 릴리스인 **Axiontela 0.1.0**을 유지합니다.
- 로컬 Axiontela 0.3.0 소스와의 호환성은 검증 완료되었으나, Axiontela 0.3.x 공식 GitHub Release가 배포되면 `axiontela.lock.json`의 URL과 SHA-256을 갱신하여 전환할 수 있습니다.
- SDK 개발/호환성 테스트 시 `-DAFFERORYTA_AXIONTELA_MODE=SOURCE -DAFFERORYTA_AXIONTELA_ALLOW_VERSION_OVERRIDE=ON`으로 로컬 Axiontela 0.3.x와 빌드할 수 있습니다.
