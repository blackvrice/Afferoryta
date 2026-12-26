#pragma once
// 행동 (액션) 기반 입력 (Action 모듈): 물리 입력과 애플리케이션의 행동을 분리한다.
//
//   ActionMap actions;
//   const ActionId jump = actions.addAction("Jump", ActionType::Digital)
//       .bind(Key::Space)
//       .bind(GamepadButton::South)
//       .id();
//   const ActionId move = actions.addAction("Move", ActionType::Axis2D)
//       .bindComposite(Key::W, Key::S, Key::A, Key::D)
//       .bind(GamepadStick::Left, Processor::deadZone(0.2f))
//       .id();
//   actions.addAction("Fire", ActionType::Digital).bind(MouseButton::Left).trigger(TriggerSpec::press());
//   actions.saveAsDefaults();                 // "기본 설정 복원" 의 기준
//
//   ActionState state;                        // 평가 결과 (액션 맵과 분리 — 같은 맵을 여러 플레이어 · 컨텍스트가 쓴다)
//   state.update(actions, snapshot);          // 프레임 또는 고정 틱마다
//   if (state.pressed(jump)) { ... }  Vec2 m = state.axis2D(move);
//
// 조회: 문자열 (find("Jump") — 해시 표, 설정 때) · 정수 ActionId (핫 경로 — 배열 인덱스, 문자열 비교 없음).
// ActionId 는 맵 안에서 안정적이다 (액션을 지우지 않는다 — 바인딩만 바꾼다).
// 스레드 안전: 없음. ActionMap 을 바꾸는 동안 같은 맵으로 update 하지 않는다.

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <afferoryta/binding/Binding.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

enum class ActionType : u8 { Digital = 0, Axis1D, Axis2D, Axis3D };

[[nodiscard]] std::string_view actionTypeName(ActionType t) noexcept;
[[nodiscard]] constexpr u8 actionDimension(ActionType t) noexcept {
    return t == ActionType::Axis3D ? 3 : (t == ActionType::Axis2D ? 2 : 1);
}

struct ActionId {
    static constexpr u32 kInvalid = 0xFFFF'FFFFu;
    u32 value = kInvalid;
    [[nodiscard]] constexpr bool valid() const noexcept { return value != kInvalid; }
    friend constexpr bool operator==(ActionId, ActionId) noexcept = default;
};

// 트리거: 액션이 "발동 (triggered)" 하는 조건
//   Down           입력이 켜져 있는 동안 매 갱신 (기본)
//   Press          켜지는 순간 한 번             Release      꺼지는 순간 한 번
//   Hold(t)        t 이상 누르면 한 번 (그 전에 떼면 Canceled)
//   Tap(t)         t 이내에 눌렀다 떼면 뗄 때 한 번 (오래 누르면 Canceled)
//   DoubleTap(t)   두 번째 누름이 첫 누름 뒤 t 이내
//   Repeat(i, d)   누를 때 한 번, d 뒤부터 i 마다 (갱신 한 번에 여러 번이면 triggerCount)
//   Toggle         누를 때마다 켜짐/꺼짐이 바뀐다 (down = 토글 상태)
//   Chord(a)       다른 액션 a 가 켜져 있을 때만 Down 처럼 (a 는 이 액션보다 먼저 추가돼야 같은 갱신 값을 본다)
//   AxisThreshold  값 크기가 threshold 를 넘는 순간 한 번 (켜짐 = 넘어 있는 동안)
enum class TriggerType : u8 { Down = 0, Press, Release, Hold, Tap, DoubleTap, Repeat, Toggle, Chord, AxisThreshold };

struct TriggerSpec {
    TriggerType type = TriggerType::Down;
    Duration time = 0;   // Hold · Tap · DoubleTap 시간, Repeat 간격
    Duration time2 = 0;  // Repeat 첫 지연
    f32 threshold = 0.5f; // AxisThreshold
    ActionId chordAction{};

    [[nodiscard]] static TriggerSpec down() noexcept { return {}; }
    [[nodiscard]] static TriggerSpec press() noexcept { return {TriggerType::Press}; }
    [[nodiscard]] static TriggerSpec release() noexcept { return {TriggerType::Release}; }
    [[nodiscard]] static TriggerSpec hold(Duration t = milliseconds(500)) noexcept { return {TriggerType::Hold, t}; }
    [[nodiscard]] static TriggerSpec tap(Duration maxTime = milliseconds(250)) noexcept { return {TriggerType::Tap, maxTime}; }
    [[nodiscard]] static TriggerSpec doubleTap(Duration interval = milliseconds(300)) noexcept {
        return {TriggerType::DoubleTap, interval};
    }
    [[nodiscard]] static TriggerSpec repeat(Duration interval = milliseconds(100), Duration initialDelay = milliseconds(400)) noexcept {
        return {TriggerType::Repeat, interval, initialDelay};
    }
    [[nodiscard]] static TriggerSpec toggle() noexcept { return {TriggerType::Toggle}; }
    [[nodiscard]] static TriggerSpec chord(ActionId other) noexcept { return {TriggerType::Chord, 0, 0, 0.5f, other}; }
    [[nodiscard]] static TriggerSpec axisThreshold(f32 t) noexcept { return {TriggerType::AxisThreshold, 0, 0, t}; }
};

[[nodiscard]] std::string triggerName(const TriggerSpec& t, const class ActionMap* map = nullptr);

struct ActionDefinition {
    std::string name;
    u64 nameHash = 0;
    ActionType type = ActionType::Digital;
    std::vector<Binding> bindings;
    std::vector<Binding> defaults;     // saveAsDefaults 가 저장, resetToDefaults 가 되돌린다
    ProcessorStack processors;         // 액션 프로세서 (바인딩 프로세서 뒤)
    TriggerSpec trigger;
    f32 actuation = 0.5f;              // 아날로그 입력을 디지털 "켜짐" 으로 볼 크기
    bool consumesInput = true;         // 켜지면 이 액션의 입력을 낮은 컨텍스트에서 가린다 (Context 모듈)
    std::string category;              // UI 묶음 ("Movement", "Combat" …)
};

class ActionMap;

class ActionBuilder {
public:
    ActionBuilder(ActionMap& map, ActionId id) noexcept : m_map(&map), m_id(id) {}

    ActionBuilder& bind(Key key, Modifiers mods = {});
    ActionBuilder& bind(MouseButton button, Modifiers mods = {});
    ActionBuilder& bind(MouseAxis axis, const Processor& p0 = Processor::scale(1.f));
    ActionBuilder& bind(GamepadButton button, u8 slot = kAnySlot);
    ActionBuilder& bind(GamepadAxis axis, const Processor& p0 = Processor::scale(1.f), u8 slot = kAnySlot);
    ActionBuilder& bind(GamepadStick stick, const Processor& p0 = Processor::scale(1.f), u8 slot = kAnySlot);
    ActionBuilder& bind(const Binding& binding);
    // 2D (WASD): up, down, left, right
    ActionBuilder& bindComposite(Key up, Key down, Key left, Key right);
    // 1D: negative, positive
    ActionBuilder& bindComposite(Key negative, Key positive);
    ActionBuilder& bindChord(std::initializer_list<Key> keys);
    ActionBuilder& bindSequence(std::initializer_list<InputSource> sources, Duration timeout = milliseconds(500));
    ActionBuilder& processor(const Processor& p);
    ActionBuilder& trigger(const TriggerSpec& t);
    ActionBuilder& actuation(f32 threshold);
    ActionBuilder& consumes(bool consume);
    ActionBuilder& category(std::string_view c);
    [[nodiscard]] ActionId id() const noexcept { return m_id; }
    operator ActionId() const noexcept { return m_id; } // NOLINT(google-explicit-constructor)

private:
    ActionDefinition& def();
    ActionMap* m_map;
    ActionId m_id;
};

class ActionMap {
public:
    ActionMap() = default;
    explicit ActionMap(std::string name) : m_name(std::move(name)) {}

    // 같은 이름이 있으면 그 액션의 빌더 (형식이 다르면 형식을 바꾼다)
    ActionBuilder addAction(std::string_view name, ActionType type);
    [[nodiscard]] ActionId find(std::string_view name) const noexcept;
    [[nodiscard]] usize size() const noexcept { return m_actions.size(); }
    [[nodiscard]] const ActionDefinition& action(ActionId id) const { return m_actions.at(id.value); }
    [[nodiscard]] ActionDefinition& mutableAction(ActionId id) {
        ++m_revision;
        return m_actions.at(id.value);
    }
    [[nodiscard]] const std::vector<ActionDefinition>& actions() const noexcept { return m_actions; }
    [[nodiscard]] const std::string& name() const noexcept { return m_name; }
    void setName(std::string n) { m_name = std::move(n); }

    // --- 리매핑 (런타임) ---
    Status setBindings(ActionId id, std::vector<Binding> bindings);
    Status addBinding(ActionId id, const Binding& b);
    Status replaceBinding(ActionId id, usize index, const Binding& b);
    Status removeBinding(ActionId id, usize index);
    // 지금 바인딩을 기본값으로 저장 / 기본값으로 되돌림
    void saveAsDefaults();
    void resetToDefaults();
    Status resetToDefaults(ActionId id);
    // 기본값과 다른 액션 이름 (사용자 설정 저장 대상)
    [[nodiscard]] std::vector<ActionId> modifiedActions() const;

    // 같은 입력을 쓰는 서로 다른 액션 쌍 (이름 순)
    [[nodiscard]] std::vector<BindingConflict> conflicts() const;
    // b 를 이미 쓰는 액션들 (except 제외)
    [[nodiscard]] std::vector<ActionId> actionsUsing(const Binding& b, ActionId except = {}) const;

    // 바인딩 · 정의가 바뀔 때마다 증가 (ActionState 가 크기를 맞춘다)
    [[nodiscard]] u64 revision() const noexcept { return m_revision; }

private:
    friend class ActionBuilder;
    std::string m_name;
    std::vector<ActionDefinition> m_actions;
    std::unordered_map<u64, u32> m_byHash;
    u64 m_revision = 0;
};

} // namespace afferoryta
