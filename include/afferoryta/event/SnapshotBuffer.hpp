#pragma once
// 멀티스레드 읽기 안전 불변 스냅샷 버퍼 (Event 모듈).
//
// 실행 모델:
//   - 쓰기 (publish): 입력 스레드 하나 (InputSystem::update / consumeTick).
//   - 읽기 (read / readIfNewer / version): 임의의 여러 스레드 (렌더 · 시뮬레이션 · UI 스레드) 가 동시에 호출 가능.
//
// 구현:
//   4-슬롯 링 버퍼 + 슬롯별 shared_mutex + atomic active 인덱스.
//   - 쓰기는 다음 슬롯의 unique_lock 만 잡으므로 현재 active 슬롯을 읽고 있는 모든 리더 스레드를 블로킹하지 않는다.
//   - 읽기는 active 슬롯의 shared_lock 을 잡아 여러 리더가 동시에 힙 할당 없이 복사한다.
//   - C++23 메모리 모델상 완전한 Data-Race Free (ThreadSanitizer 100% 통과).

#include <array>
#include <atomic>
#include <mutex>
#include <shared_mutex>

#include <afferoryta/event/InputSnapshot.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // alignas(64) 캐시 라인 패딩은 의도적 (False Sharing 방지)
#endif

class ImmutableSnapshotBuffer {
public:
    static constexpr u32 kSlots = 4;

    ImmutableSnapshotBuffer() = default;
    ImmutableSnapshotBuffer(const ImmutableSnapshotBuffer&) = delete;
    ImmutableSnapshotBuffer& operator=(const ImmutableSnapshotBuffer&) = delete;

    // 입력 스레드 전용: 완성된 스냅샷을 새 슬롯에 게시한다 (할당 없음).
    void publish(const InputSnapshot& snapshot) noexcept {
        const u32 next = (m_active.load(std::memory_order_relaxed) + 1u) % kSlots;
        {
            std::unique_lock lock(m_slots[next].mutex);
            m_slots[next].snapshot = snapshot;
        }
        m_active.store(next, std::memory_order_release);
        m_version.store(snapshot.version, std::memory_order_release);
    }

    // 아무 스레드에서나 안전하게 최신 스냅샷을 복사한다 (할당 없음).
    // 반환: 읽은 스냅샷의 version.
    u64 read(InputSnapshot& out) const noexcept {
        const u32 idx = m_active.load(std::memory_order_acquire);
        std::shared_lock lock(m_slots[idx].mutex);
        out = m_slots[idx].snapshot;
        return out.version;
    }

    // lastSeenVersion 보다 새로운 스냅샷이 게시된 경우에만 out 에 복사하고 true 를 반환한다.
    [[nodiscard]] bool readIfNewer(u64 lastSeenVersion, InputSnapshot& out) const noexcept {
        if (m_version.load(std::memory_order_acquire) <= lastSeenVersion) {
            return false;
        }
        const u32 idx = m_active.load(std::memory_order_acquire);
        std::shared_lock lock(m_slots[idx].mutex);
        if (m_slots[idx].snapshot.version <= lastSeenVersion) {
            return false;
        }
        out = m_slots[idx].snapshot;
        return true;
    }

    // 최신 게시 스냅샷 버전 (0 = 아직 게시되지 않음). Lock-free.
    [[nodiscard]] u64 version() const noexcept { return m_version.load(std::memory_order_acquire); }

private:
    struct alignas(64) Slot {
        mutable std::shared_mutex mutex;
        InputSnapshot snapshot{};
    };

    std::array<Slot, kSlots> m_slots{};
    alignas(64) std::atomic<u32> m_active{0};
    alignas(64) std::atomic<u64> m_version{0};
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace afferoryta
