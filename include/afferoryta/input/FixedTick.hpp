#pragma once
// 고정 틱 입력 스케줄러 (Input 모듈).
//
// 특정 틱레이트나 틱 간격을 하드코딩하지 않는다.
// 애플리케이션(예: Sandbox 권위 서버/클라이언트 시뮬레이션)이 원하는 tickRateHz 또는 tickInterval 을 설정하고,
// 프레임 델타를 누적해 InputSystem::consumeTick() 을 정확한 타임스탬프 경계로 구동한다.
//
// 지원:
//   - 사용자 정의 틱레이트(Hz) 및 틱 간격(ns)
//   - 프레임과 틱 완전 분리
//   - 시뮬레이션 일시 정지(pause) 및 재개(resume) — 재개 시 시간 점프 방지
//   - 프레임당 최대 틱 수 제한(maxStepsPerFrame)으로 spiral-of-death 방지

#include <algorithm>
#include <cmath>

#include <afferoryta/core/Time.hpp>
#include <afferoryta/input/InputSystem.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct FixedTickConfig {
    Duration tickInterval = 16'666'667; // 기본값 (약 60 Hz). 사용자 정의 가능 (하드코딩 없음)
    u32 maxStepsPerFrame = 8;           // 프레임당 최대 틱 처리 수 (0 = 무제한)

    [[nodiscard]] static FixedTickConfig fromRateHz(f64 hz, u32 maxSteps = 8) noexcept {
        FixedTickConfig cfg;
        if (hz > 0.0) {
            cfg.tickInterval = std::max<Duration>(1, static_cast<Duration>(std::llround(1e9 / hz)));
        }
        cfg.maxStepsPerFrame = maxSteps;
        return cfg;
    }
};

class FixedTickScheduler {
public:
    explicit FixedTickScheduler(FixedTickConfig config = {}) noexcept : m_config(config) {
        if (m_config.tickInterval <= 0) {
            m_config.tickInterval = 1;
        }
    }

    void setTickInterval(Duration intervalNs) noexcept {
        if (intervalNs > 0) {
            m_config.tickInterval = intervalNs;
        }
    }

    void setTickRateHz(f64 hz) noexcept {
        if (hz > 0.0) {
            m_config.tickInterval = std::max<Duration>(1, static_cast<Duration>(std::llround(1e9 / hz)));
        }
    }

    void setMaxStepsPerFrame(u32 maxSteps) noexcept { m_config.maxStepsPerFrame = maxSteps; }

    [[nodiscard]] Duration tickInterval() const noexcept { return m_config.tickInterval; }
    [[nodiscard]] f64 tickRateHz() const noexcept { return 1e9 / static_cast<f64>(m_config.tickInterval); }
    [[nodiscard]] bool isPaused() const noexcept { return m_paused; }
    [[nodiscard]] Timestamp currentTickTime() const noexcept { return m_tickTime; }
    [[nodiscard]] Duration accumulator() const noexcept { return m_accumulator; }
    [[nodiscard]] u64 executedTicks() const noexcept { return m_executedTicks; }

    // 기준 시각을 초기화한다 (첫 step 전 또는 씬 리셋 시).
    void reset(Timestamp startTime = 0) noexcept {
        m_tickTime = startTime;
        m_initialized = (startTime != 0);
        m_accumulator = 0;
        m_executedTicks = 0;
    }

    // 시뮬레이션 일시 정지: 누적된 잔여 시간을 비우고, 정지 중 accumulate 를 무시한다.
    void pause() noexcept {
        m_paused = true;
        m_accumulator = 0;
    }

    // 시뮬레이션 재개: resumeAt 을 지정하면 다음 틱 기준 시각을 재동기화해 시간 점프를 방지한다.
    void resume(Timestamp resumeAt = 0) noexcept {
        m_paused = false;
        m_accumulator = 0;
        if (resumeAt != 0) {
            m_tickTime = resumeAt;
            m_initialized = true;
        }
    }

    // 프레임 델타(ns)를 누적한다. 일시 정지 상태이거나 음수이면 무시한다.
    void accumulate(Duration deltaNs) noexcept {
        if (m_paused || deltaNs <= 0) {
            return;
        }
        m_accumulator += deltaNs;
    }

    // 누적된 시간만큼 고정 틱을 실행한다. 각 틱마다 onTick(const InputSnapshot&) 을 호출한다.
    // 반환: 이번 호출에서 실행된 틱 수.
    template <class F>
    u32 step(InputSystem& input, F&& onTick) {
        if (m_paused) {
            return 0;
        }
        input.enableTicks();
        if (!m_initialized) {
            const Timestamp base = input.frame().end != 0 ? input.frame().end : input.now();
            // 첫 틱 경계가 base - accumulator 에서 시작하도록 정렬
            m_tickTime = base > static_cast<Timestamp>(m_accumulator) ? (base - static_cast<Timestamp>(m_accumulator)) : 0;
            m_initialized = true;
        }
        u32 steps = 0;
        while (m_accumulator >= m_config.tickInterval) {
            if (m_config.maxStepsPerFrame > 0 && steps >= m_config.maxStepsPerFrame) {
                // 과도한 누적 방지를 위해 초과분을 절삭한다 (spiral-of-death 방지)
                m_accumulator = std::min(m_accumulator, m_config.tickInterval - 1);
                break;
            }
            m_tickTime += static_cast<Timestamp>(m_config.tickInterval);
            m_accumulator -= m_config.tickInterval;
            const InputSnapshot& snap = input.consumeTick(m_tickTime);
            ++m_executedTicks;
            ++steps;
            onTick(snap);
        }
        return steps;
    }

    // 보간 계수 alpha (0.0 ~ 1.0): 렌더 스레드에서 이전 틱과 현재 틱 사이를 보간할 때 사용.
    [[nodiscard]] f64 interpolationAlpha() const noexcept {
        return static_cast<f64>(m_accumulator) / static_cast<f64>(m_config.tickInterval);
    }

private:
    FixedTickConfig m_config;
    Timestamp m_tickTime = 0;
    Duration m_accumulator = 0;
    u64 m_executedTicks = 0;
    bool m_initialized = false;
    bool m_paused = false;
};

} // namespace afferoryta
