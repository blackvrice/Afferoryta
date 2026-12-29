#pragma once
// 액션 입력 버퍼 및 콤보 시퀀스 감지기 (Action 모듈, v0.3.0).
// 선입력(Input Buffering)과 제한 시간 내 다단계 액션 콤보 인식을 지원한다.

#include <algorithm>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/action/Action.hpp>
#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

/// 버퍼에 기록된 단일 액션 입력 항목.
struct BufferedAction {
    ActionId action{};
    f64 timestampSeconds = 0.0;
};

/// 시간 윈도우 기반 선입력 버퍼.
/// 최근 windowSeconds 이내에 발생한 액션 입력을 보관하고, 소비(consume) 시 제거한다.
class InputBuffer {
public:
    explicit InputBuffer(f64 windowSeconds = 0.15) noexcept
        : m_windowSeconds(windowSeconds > 0.0 ? windowSeconds : 0.0) {}

    /// 새 액션 입력을 타임스탬프와 함께 기록한다.
    void push(ActionId action, f64 nowSeconds) {
        if (!action.valid()) return;
        prune(nowSeconds);
        m_entries.push_back({action, nowSeconds});
    }

    /// 만료된 입력을 제거한다.
    void prune(f64 nowSeconds) {
        while (!m_entries.empty() && (nowSeconds - m_entries.front().timestampSeconds) > m_windowSeconds) {
            m_entries.pop_front();
        }
    }

    /// 지정 액션이 유효 윈도우 내에 버퍼링되어 있는지 확인한다 (소비하지 않음).
    [[nodiscard]] bool has(ActionId action, f64 nowSeconds) {
        prune(nowSeconds);
        return std::any_of(m_entries.begin(), m_entries.end(),
                           [&](const BufferedAction& e) { return e.action == action; });
    }

    /// 지정 액션이 유효 윈도우 내에 있으면 가장 오래된 일치 항목을 소비하고 true를 반환한다.
    [[nodiscard]] bool consume(ActionId action, f64 nowSeconds) {
        prune(nowSeconds);
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
            if (it->action == action) {
                m_entries.erase(it);
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] usize size() const noexcept { return m_entries.size(); }
    void clear() noexcept { m_entries.clear(); }

private:
    f64 m_windowSeconds = 0.15;
    std::deque<BufferedAction> m_entries;
};

/// 다단계 액션 콤보 정의.
struct ComboSequence {
    std::string name;
    std::vector<ActionId> steps;
    f64 maxStepIntervalSeconds = 0.35;
};

/// 액션 시퀀스 콤보 감지기.
class ComboDetector {
public:
    void registerCombo(ComboSequence combo) {
        if (!combo.steps.empty()) {
            m_combos.push_back(std::move(combo));
        }
    }

    /// 액션을 입력하고, 방금 완성된 콤보 이름 목록을 반환한다.
    [[nodiscard]] std::vector<std::string> feed(ActionId action, f64 nowSeconds) {
        std::vector<std::string> triggered;
        if (!action.valid()) return triggered;

        m_history.push_back({action, nowSeconds});
        if (m_history.size() > kMaxHistory) {
            m_history.pop_front();
        }

        for (const auto& combo : m_combos) {
            const usize len = combo.steps.size();
            if (m_history.size() < len) continue;

            bool matched = true;
            const usize startIdx = m_history.size() - len;
            for (usize i = 0; i < len; ++i) {
                if (m_history[startIdx + i].action != combo.steps[i]) {
                    matched = false;
                    break;
                }
                if (i > 0) {
                    const f64 dt = m_history[startIdx + i].timestampSeconds
                                 - m_history[startIdx + i - 1].timestampSeconds;
                    if (dt < 0.0 || dt > combo.maxStepIntervalSeconds) {
                        matched = false;
                        break;
                    }
                }
            }
            if (matched) {
                triggered.push_back(combo.name);
            }
        }
        return triggered;
    }

    void reset() noexcept { m_history.clear(); }

private:
    static constexpr usize kMaxHistory = 32;
    std::vector<ComboSequence> m_combos;
    std::deque<BufferedAction> m_history;
};

} // namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE
