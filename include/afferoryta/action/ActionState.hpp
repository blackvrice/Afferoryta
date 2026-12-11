#pragma once
// 액션 평가 결과 (Action 모듈).
//
//   state.update(map, snapshot);            // 스냅샷 하나 (프레임 또는 틱) 당 한 번
//   state.down(id) · pressed(id) · released(id) · triggered(id) · value(id) · phase(id)
//
// 평가 순서 (결정적): 바인딩마다 소스 값 → 바인딩 프로세서 → 가장 큰 바인딩 선택 (여러 장치가 동시에 눌리면 크기가 큰 쪽)
// → 액션 프로세서 → 형식 (Digital = 켜짐 0/1) → 트리거.
// 한 구간 안에 눌렀다 뗀 키 (빠른 탭): 그 구간에 down · pressed, 다음 구간에 released — 입력을 잃지 않는다.
// 시간 (Hold · Tap · Repeat · Smoothing): 스냅샷의 end 시각과 길이만 쓴다 (시계를 읽지 않는다) → 고정 틱 · 재생에서 결정적.
// 할당: 맵 크기가 바뀔 때만 (revision). 평상시 update 는 할당이 없다.
// 스레드 안전: 없음.

#include <vector>

#include <afferoryta/action/Action.hpp>
#include <afferoryta/action/InputMask.hpp>
#include <afferoryta/event/InputSnapshot.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class ActionPhase : u8 { Idle = 0, Started, Ongoing, Triggered, Completed, Canceled };
[[nodiscard]] std::string_view actionPhaseName(ActionPhase p) noexcept;

struct ActionRuntime {
    Vec3 value;
    ActionPhase phase = ActionPhase::Idle;
    bool down = false;        // 켜짐 (Toggle 은 토글 상태)
    bool actuated = false;    // 입력이 켜짐 (트리거와 무관)
    bool pressed = false;     // 이 갱신에 켜짐
    bool released = false;    // 이 갱신에 꺼짐
    u16 triggerCount = 0;     // 이 갱신에 발동한 횟수 (Repeat 은 여러 번)
    bool toggled = false;
    bool holdFired = false;
    Timestamp actuatedAt = 0;
    Timestamp lastPressAt = 0;
    Timestamp nextRepeatAt = 0;
    DeviceGroup group = DeviceGroup::None; // 값을 만든 바인딩의 장치 묶음
    u32 activeBindings = 0;               // 비트 = 켜진 바인딩 (앞 32 개)
    ProcessorState processorState;
    std::array<ProcessorState, 4> bindingProcessorState{}; // 앞 4 개 바인딩의 Smoothing 상태
};

class ActionState {
public:
    void update(const ActionMap& map, const InputSnapshot& snapshot);
    // 모든 액션을 끈다 (컨텍스트 비활성 · 포커스 잃음). 켜져 있던 액션은 released · Canceled/Completed 를 한 번 보인다.
    void releaseAll(const ActionMap& map, Timestamp now);
    void reset() noexcept;
    // 액션 필터: 꺼진 액션은 평가하지 않는다 (켜져 있었으면 released 를 한 번 보인다). 소비 가리개에도 들어가지 않는다.
    void setActionEnabled(ActionId id, bool enabled);
    [[nodiscard]] bool actionEnabled(ActionId id) const noexcept { return id.value >= m_disabled.size() || m_disabled[id.value] == 0; }

    [[nodiscard]] bool down(ActionId id) const noexcept { return ok(id) && m_rt[id.value].down; }
    [[nodiscard]] bool pressed(ActionId id) const noexcept { return ok(id) && m_rt[id.value].pressed; }
    [[nodiscard]] bool released(ActionId id) const noexcept { return ok(id) && m_rt[id.value].released; }
    [[nodiscard]] bool triggered(ActionId id) const noexcept { return ok(id) && m_rt[id.value].triggerCount > 0; }
    [[nodiscard]] u16 triggerCount(ActionId id) const noexcept { return ok(id) ? m_rt[id.value].triggerCount : u16{0}; }
    [[nodiscard]] ActionPhase phase(ActionId id) const noexcept { return ok(id) ? m_rt[id.value].phase : ActionPhase::Idle; }
    [[nodiscard]] Vec3 value(ActionId id) const noexcept { return ok(id) ? m_rt[id.value].value : Vec3{}; }
    [[nodiscard]] f32 axis1D(ActionId id) const noexcept { return value(id).x; }
    [[nodiscard]] Vec2 axis2D(ActionId id) const noexcept {
        const Vec3 v = value(id);
        return {v.x, v.y};
    }
    [[nodiscard]] Duration heldTime(ActionId id) const noexcept;
    [[nodiscard]] const ActionRuntime* runtime(ActionId id) const noexcept { return ok(id) ? &m_rt[id.value] : nullptr; }
    [[nodiscard]] usize size() const noexcept { return m_rt.size(); }

    // 키보드·마우스 ↔ 게임패드 자동 전환 감지: 마지막으로 액션을 켠 장치 묶음, 이 갱신에 바뀌었나
    [[nodiscard]] DeviceGroup activeDeviceGroup() const noexcept { return m_group; }
    [[nodiscard]] bool deviceGroupChanged() const noexcept { return m_groupChanged; }

    // 켜진 액션 (consumesInput) 의 켜진 바인딩 소스를 mask 에 더한다 (Context 모듈)
    void collectConsumed(const ActionMap& map, InputMask& mask) const;

private:
    [[nodiscard]] bool ok(ActionId id) const noexcept { return id.value < m_rt.size(); }
    std::vector<ActionRuntime> m_rt;
    std::vector<u8> m_disabled;
    Timestamp m_now = 0;
    DeviceGroup m_group = DeviceGroup::None;
    bool m_groupChanged = false;
};

// 바인딩 하나의 현재 값 (진단 · 리맵 UI 미리보기). held = 지금 켜짐, pressedIn = 이 구간에 켜짐 가장자리.
struct BindingValue {
    Vec3 value;
    bool held = false;
    bool pressedIn = false;
    Timestamp pressTime = 0;
};
[[nodiscard]] BindingValue evaluateBinding(const Binding& b, const InputSnapshot& s, f32 dt, ProcessorState* state);

} // namespace afferoryta
