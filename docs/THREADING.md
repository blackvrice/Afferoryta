# 실행 모델 · 스레드 안전성 · 이벤트 순서

## 요약

| 동작 | 호출할 수 있는 스레드 |
|---|---|
| `InputSystem::post`, `postBatch`, `postText`, `connectDevice`/`disconnectDevice`(백엔드나 가상 장치 경유) | **아무 스레드**(내부 뮤텍스 하나; `postBatch`는 배치당 락 1회) |
| `readFrameSnapshot`, `readFrameSnapshotIfNewer`, `frameSnapshotVersion`, `readTickSnapshot`, `readTickSnapshotIfNewer`, `tickSnapshotVersion` | **아무 스레드 (다중 리더 동시 안전)** — `ImmutableSnapshotBuffer` (4-슬롯 + 슬롯별 `shared_mutex`, 힙 할당 0, TSan 안전) |
| `update`, `consumeTick`, `frame()`/`tick()` 직접 참조, `contexts()`, `events().subscribe`, 창 등록, 텍스트 입력, 커서 모드, `releaseAll` | **입력 스레드 하나**(보통 메인 또는 창 스레드). 쓰기 동기화하지 않습니다 |
| `Win32Backend::handleMessage` | 창을 만든 스레드(Win32 규칙). 내부에서 `post`를 부릅니다 |
| `CocoaBackend::handleNSEvent` / `registerWindow` / `setCursorMode` | macOS 메인 스레드(AppKit 규칙) |
| 구독 콜백(`EventHandler`) | `update` 안에서, 입력 스레드에서 차례대로 호출됩니다 |
| C ABI | `afferoryta_post_event`, `afferoryta_post_events_batch`, `afferoryta_snapshot_read`, `afferoryta_snapshot_version`은 아무 스레드에서 호출 가능. 나머지는 컨텍스트를 만든 스레드에서 호출합니다 |

Afferoryta는 자체 스레드를 만들지 않습니다. 따라서 `update` 호출과 호출 사이에는 CPU를 전혀 쓰지 않습니다(유휴 비용은 docs/BENCHMARKS.md 참고).

## 데이터 흐름

```
백엔드/가상 장치/사용자 post (여러 스레드)
        │  ConcurrentEventQueue::push  — 뮤텍스, timestamp 채움(0이면 시계), sequence 할당
        ▼
   back 큐 ── update(): swapOut (뮤텍스를 짧게 잡고 버퍼 교환, 복사 없음) ──▶ front 큐 → pending 목록
        │
        ├─ 프레임 경로: timestamp ≤ frameEnd 인 이벤트를 sequence 순서로
        │     1) EventDispatcher(우선순위 순, 소비하면 kFlagConsumed)
        │     2) 텍스트 입력 중 게임 키 차단(kFlagConsumed)
        │     3) TextInputAssembler → TextInputClient
        │     4) 포커스와 창 상태
        │     5) 프레임 SnapshotBuilder(소비된 누름은 무시하고, 뗌은 항상 적용)
        │     6) ActionUpdateMode::Frame 이면 ContextStack::update
        └─ 틱 경로: consumeTick(tickEnd) — 프레임 경로를 이미 지난 이벤트 중 timestamp ≤ tickEnd 인 것
                     ActionUpdateMode::Tick 이면 ContextStack::update(틱 스냅샷)
```

## 순서 보장

- `sequence`는 성공한 push마다 1씩 늘며 빈틈이 없습니다. 버려진 이벤트는 번호를 받지 않고, 합쳐진 이벤트는 마지막 번호를 가집니다.
- 같은 스레드에서 post한 이벤트는 post한 순서대로 처리됩니다. 서로 다른 스레드 사이의 순서는 뮤텍스를 얻은 순서(= sequence)를 따릅니다.
- 프레임 경로는 `timestamp > frameEnd`인 이벤트를 만나면 거기서 멈춥니다. 뒤 이벤트가 앞 이벤트를 앞지르지 않습니다. 단, timestamp가 거꾸로 들어오면 그 이벤트를 만난 프레임에서 처리합니다.
- 틱 경로는 프레임 경로를 지난 이벤트만 받으므로 UI가 소비한 누름은 시뮬레이션에도 들어가지 않습니다. 각 이벤트는 틱에 정확히 한 번 적용되므로 누락과 중복이 없습니다(테스트: `Fixed tick …`).
- 틱을 쓰려면 `ActionUpdateMode::Tick`으로 시작하거나 `enableTicks()`를 호출하세요. 그 전에 처리된 이벤트는 틱 경로에 남아 있지 않습니다.

## 큐 크기와 넘침 정책 (`EventQueueConfig`)

| 설정 | 기본값 | 의미 |
|---|---|---|
| `capacity` | 4096 이벤트(256 KiB, 최소 16) | 미리 할당합니다. 정상 상태에서는 할당이 없습니다(벤치마크로 0회 확인) |
| `maxCapacity` | 2^20 이벤트(64 MiB) | 중요한 이벤트 때문에 늘릴 수 있는 한계 |
| `overflow` | `DropNewest` | 꽉 차면 손실 허용 이벤트(마우스 이동, 원 이동, 휠, 패드 축, 터치·펜 이동)를 버리고, 중요한 이벤트(키, 버튼, 텍스트, 장치, 포커스)는 `maxCapacity`까지 큐를 키웁니다. `Grow`는 손실 허용 이벤트도 키웁니다 |
| `coalesce` | `WhenFull` | 꽉 찼을 때 연속된 같은 종류의 이동을 하나로 합칩니다. 이동량은 더하므로 잃지 않습니다. `Always`/`Never`도 고를 수 있습니다 |

**손실 여부:**
- 손실 허용 이벤트가 버려지면 `EventQueueStats::droppedLossy`가 늘어납니다. 합치기를 거치면 이동량은 보존되고 중간 위치만 사라집니다.
- 중요한 이벤트가 `maxCapacity`를 넘으면 `droppedCritical`이 늘고 큐에 overflow 표시가 붙습니다. 다음 `update`는 프레임과 틱 스냅샷 모두에서 **모든 입력을 뗍니다**(`InputSnapshot::overflowed`, `stats().overflowResets`). 놓친 KeyUp 때문에 키가 눌린 채 고정되는 일을 막기 위해서입니다.
- 틱이 오래 멈춰 있으면 보류 목록이 `maxCapacity`를 넘는데, 이 경우 틱 경로를 넘침으로 처리합니다.

## 포커스 잃음

`FocusLost`가 오면(Win32: WM_KILLFOCUS, 실제 KeyUp은 오지 않음) 다음을 처리합니다.
- 키보드, 마우스 버튼, 터치, 펜을 떼고, 게임은 released를 한 번 봅니다.
- `SnapshotBuilderConfig::gamepadRequiresFocus`(기본 true)이면 패드 입력도 막습니다.
- 진동을 멈춥니다.
- IME 조합 중이면 취소합니다. Win32 백엔드는 그 전에 `CPS_COMPLETE`로 확정을 먼저 보내므로 조합 중이던 글자를 잃지 않습니다.

## 메모리 할당

| 단계 | 할당 |
|---|---|
| 생성 | 큐 두 개 + 보류/프레임 이벤트 예약(기본 약 1 MiB, 실측) |
| 이벤트마다 | 없음(64바이트 POD 복사) |
| 텍스트 이벤트 | 조각을 합칠 때 `std::string` 연산. 짧은 문자열은 SSO로 처리됩니다 |
| 액션 갱신 | 정상 상태에서 0회(벤치마크로 확인). 이름 조회는 해시 테이블을 쓰고, `ActionId` 조회는 인덱스 접근입니다 |
| 구독 추가와 제거, 컨텍스트 생성, 바인딩 변경 | 할당함(핫 패스 아님) |

## Lock-free를 쓰지 않은 이유

생산자 쪽 push는 짧은 임계 구역 하나뿐이고, 소비자는 프레임마다 버퍼를 한 번 교환합니다.
경쟁이 없을 때 실측 비용은 24 ns/이벤트입니다(docs/BENCHMARKS.md). 8 kHz 마우스 두 대를 합쳐도 초당 3만 번 미만이라 이 비용은 0.1% 미만입니다.
측정 결과 병목이 아니므로 lock-free 큐는 도입하지 않았습니다.
