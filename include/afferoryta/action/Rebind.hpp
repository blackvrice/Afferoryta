#pragma once
// 런타임 키 다시 묶기 (Action 모듈).
//
//   RebindSession session(map, jump, /*bindingIndex*/ 0, {.group = DeviceGroup::KeyboardMouse});
//   // 매 프레임:
//   if (auto r = session.update(snapshot)) {      // 새로 누른 입력이 잡혔다
//       if (r->status == RebindStatus::Conflict) { /* r->conflicts 를 보여 주고 confirm(policy) */ }
//   }
// Escape 는 취소 (CaptureOptions::cancelKey). 수정자 키만 누르면 기다린다 (Ctrl 을 누르고 S 를 누르면 "Ctrl+S").
// 스레드 안전: 없음.

#include <optional>
#include <vector>

#include <afferoryta/action/Action.hpp>
#include <afferoryta/event/InputSnapshot.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct CaptureOptions {
    DeviceGroup group = DeviceGroup::Mixed; // 받을 장치 묶음
    bool allowModifiers = true;             // 키 · 마우스 버튼에 눌린 수정자를 붙인다
    bool captureAxes = true;                // 패드 축 · 스틱 (threshold 이상)
    f32 axisThreshold = 0.6f;
    Key cancelKey = Key::Escape;
};

// 이 스냅샷에서 새로 눌린 입력 하나 (없으면 nullopt). 수정자 키 자신은 잡지 않는다.
[[nodiscard]] std::optional<Binding> captureBinding(const InputSnapshot& s, const CaptureOptions& options = {});

enum class ConflictPolicy : u8 { Allow = 0, Reject, Unbind, Swap };
enum class RebindStatus : u8 { Applied = 0, Conflict, Rejected, Cancelled };

struct RebindResult {
    RebindStatus status = RebindStatus::Applied;
    Binding binding;
    std::vector<ActionId> conflicts;
};

class RebindSession {
public:
    RebindSession(ActionMap& map, ActionId action, usize bindingIndex, CaptureOptions options = {},
                  ConflictPolicy policy = ConflictPolicy::Reject);
    // 잡히면 결과 (Conflict 이면 아직 적용하지 않았다 — confirm 을 부른다)
    std::optional<RebindResult> update(const InputSnapshot& s);
    RebindResult confirm(ConflictPolicy policy);
    [[nodiscard]] bool finished() const noexcept { return m_finished; }

private:
    RebindResult apply(const Binding& b, ConflictPolicy policy);
    ActionMap* m_map;
    ActionId m_action;
    usize m_index;
    CaptureOptions m_options;
    ConflictPolicy m_policy;
    std::optional<Binding> m_pending;
    bool m_finished = false;
};

} // namespace afferoryta
