#pragma once
// 입력 진단 (Diagnostics 모듈): 이벤트 설명 · 지연 히스토그램 (평균 · P50/P95/P99) · 프레임 통계 · 상태 요약.
//
//   InputDiagnostics diag;
//   input.update();
//   diag.sample(input, input.now());       // 매 프레임: 이번 프레임 이벤트의 지연 (처리 시각 − 이벤트 시각) · 종류별 수
//   std::puts(diag.report().c_str());
//
// LatencyHistogram 은 고정 크기 (로그 눈금 버킷) — 기록에 할당이 없다. 백분위수는 버킷 경계로 근사한다 (오차 ≤ 버킷 폭 ~9%).
// 스레드 안전: 없음 (입력 스레드).

#include <array>
#include <string>

#include <afferoryta/input/InputSystem.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

[[nodiscard]] std::string describeEvent(const InputEvent& e);
[[nodiscard]] std::string describeSnapshot(const InputSnapshot& s);
[[nodiscard]] std::string describeDevice(const DeviceInfo& d);

class LatencyHistogram {
public:
    // 100 ns ~ 약 10 s 를 버킷 하나당 약 9% 폭으로 (200 개)
    static constexpr usize kBuckets = 200;

    void record(Duration d) noexcept;
    void reset() noexcept { *this = LatencyHistogram{}; }
    [[nodiscard]] u64 count() const noexcept { return m_count; }
    [[nodiscard]] Duration min() const noexcept { return m_count ? m_min : 0; }
    [[nodiscard]] Duration max() const noexcept { return m_max; }
    [[nodiscard]] f64 mean() const noexcept { return m_count ? static_cast<f64>(m_sum) / static_cast<f64>(m_count) : 0.0; }
    // p = 0..100. 버킷 상한으로 근사 (최댓값을 넘지 않게)
    [[nodiscard]] Duration percentile(f64 p) const noexcept;

private:
    static usize bucketOf(Duration d) noexcept;
    static Duration upperBound(usize bucket) noexcept;
    std::array<u64, kBuckets> m_buckets{};
    u64 m_count = 0;
    i64 m_sum = 0;
    Duration m_min = 0;
    Duration m_max = 0;
};

class InputDiagnostics {
public:
    void sample(const InputSystem& input, Timestamp now);
    void reset();
    [[nodiscard]] const LatencyHistogram& latency() const noexcept { return m_latency; }
    [[nodiscard]] u64 eventCount(EventType t) const noexcept { return m_counts[static_cast<usize>(t)]; }
    [[nodiscard]] u64 totalEvents() const noexcept { return m_total; }
    [[nodiscard]] u64 frames() const noexcept { return m_frames; }
    // 이벤트/초 (첫 sample 부터 마지막 sample 까지)
    [[nodiscard]] f64 eventsPerSecond() const noexcept;
    [[nodiscard]] std::string report(const InputSystem* input = nullptr) const;

private:
    LatencyHistogram m_latency;
    std::array<u64, static_cast<usize>(EventType::Count)> m_counts{};
    u64 m_total = 0;
    u64 m_frames = 0;
    u64 m_maxPerFrame = 0;
    Timestamp m_first = 0;
    Timestamp m_last = 0;
};

} // namespace afferoryta
