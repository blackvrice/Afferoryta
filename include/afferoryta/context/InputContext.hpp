#pragma once
// 입력 컨텍스트 (Context 모듈): 게임 · UI · 에디터 · 콘솔 · 메뉴 · 텍스트 입력 · 디버그 같은 입력 소비자들이 공존하는 방법.
//
//   ContextStack stack;
//   auto game = stack.create({.name = "Gameplay", .priority = 0}, std::move(gameplayMap));
//   auto menu = stack.create({.name = "Menu", .priority = 100, .modal = true}, std::move(menuMap));
//   stack.push(game);
//   stack.push(menu);                       // 메뉴가 열려 있는 동안 게임은 입력을 받지 못한다 (modal)
//   stack.update(snapshot);                 // 스냅샷 하나 (프레임 또는 틱) 당 한 번
//   if (stack.state(menu).pressed(confirm)) …
//
// 평가 순서 (결정적): 활성 컨텍스트를 (priority 큰 순, 같으면 나중에 push 한 순) 으로 평가한다. 컨텍스트마다:
//   1. 작업 스냅샷 (위 컨텍스트들이 가린 입력이 지워진 것) 에서 devices 필터 밖 장치를 지운 사본으로 액션을 평가한다.
//   2. 소비 (Input Consumption): 켜진 액션 (consumesInput) 의 켜진 바인딩 입력을 가린다. 아래 컨텍스트는 그 입력을 "없음" 으로 본다.
//   3. 막기: blockCategories (예: 텍스트 입력 = 키보드) 의 모든 입력, modal 이면 모든 입력을 가린다 (Input Propagation 끝).
// 가려진 입력이 이미 눌려 있었다면 아래 컨텍스트의 액션은 released 를 보게 된다 — 팝업이 열린 순간 아래 UI 에 눌린 채 남지 않는다.
// 비활성 전환 (disable · pop · 포커스 창 아님): 그 컨텍스트의 액션을 모두 뗀다 (releaseAll) — 눌린 상태로 고정되지 않는다.
// 전환 기록 (Context Transition): update 마다 활성/비활성으로 바뀐 컨텍스트 목록 (transitions()).
// 할당: create · push · 맵 변경 때만. update 는 할당이 없다 (작업 스냅샷 2 개를 내부에 둔다).
// 스레드 안전: 없음 (입력 스레드 하나).

#include <string>
#include <vector>

#include <afferoryta/action/ActionState.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct ContextId {
    u32 value = 0; // 0 = 없음
    [[nodiscard]] constexpr bool valid() const noexcept { return value != 0; }
    friend constexpr bool operator==(ContextId, ContextId) noexcept = default;
};

struct ContextConfig {
    std::string name;
    i32 priority = 0;
    bool modal = false;                                  // 아래 컨텍스트에 아무 입력도 보내지 않는다
    DeviceCategoryMask devices = kAllDeviceCategories;   // 이 컨텍스트가 보는 장치 (Device Filtering)
    DeviceCategoryMask blockCategories = 0;              // 활성일 때 아래로 보내지 않는 장치
    bool consumeBoundInput = true;                       // 켜진 액션의 입력을 소비 (액션 정의의 consumesInput 과 함께)
    WindowId window;                                     // 이 창에 포커스가 있을 때만 활성 (0 = 아무 창)
    bool textInput = false;                              // 텍스트 입력 컨텍스트: 활성이면 키보드를 막는다 (blockCategories |= Keyboard)
};

enum class ContextTransitionKind : u8 { Activated = 0, Deactivated };
struct ContextTransition {
    ContextId id;
    ContextTransitionKind kind = ContextTransitionKind::Activated;
};

class ContextStack {
public:
    ContextId create(ContextConfig config, ActionMap map = {});
    // 컨텍스트를 없앤다 (스택에서도 빠진다)
    void destroy(ContextId id);

    // 스택 (활성 후보) — push 한 순서가 같은 priority 의 순서를 정한다
    void push(ContextId id);
    void pop(ContextId id);
    [[nodiscard]] bool inStack(ContextId id) const noexcept;
    void setEnabled(ContextId id, bool enabled);
    [[nodiscard]] bool enabled(ContextId id) const noexcept;
    void setPriority(ContextId id, i32 priority);

    // 포커스 창 (Focus Management): window 가 정해진 컨텍스트는 그 창에 포커스가 있을 때만 활성
    void setFocusWindow(WindowId w) noexcept { m_focus = w; }
    [[nodiscard]] WindowId focusWindow() const noexcept { return m_focus; }

    // 지금 실제로 입력을 받은 컨텍스트 (마지막 update 기준)
    [[nodiscard]] bool active(ContextId id) const noexcept;

    void update(const InputSnapshot& snapshot);
    // 모든 컨텍스트의 액션을 뗀다 (포커스 잃음 · 큐 넘침)
    void releaseAll(Timestamp now);

    [[nodiscard]] ActionMap& map(ContextId id);
    [[nodiscard]] const ActionMap& map(ContextId id) const;
    [[nodiscard]] ActionState& state(ContextId id);
    [[nodiscard]] const ActionState& state(ContextId id) const;
    [[nodiscard]] const ContextConfig& config(ContextId id) const;
    [[nodiscard]] ContextId find(std::string_view name) const noexcept;
    // 마지막 update 에서 각 컨텍스트가 본 (가려진 뒤의) 입력 대신, 이 컨텍스트 아래로 내려간 가리개
    [[nodiscard]] const InputMask& maskBelow(ContextId id) const;
    [[nodiscard]] const std::vector<ContextTransition>& transitions() const noexcept { return m_transitions; }
    // 평가 순서 (마지막 update)
    [[nodiscard]] const std::vector<ContextId>& order() const noexcept { return m_order; }

private:
    struct Entry {
        bool alive = false;
        ContextConfig config;
        ActionMap map;
        ActionState state;
        bool enabled = true;
        bool wasActive = false;
        u64 pushSerial = 0; // 0 = 스택에 없음
        InputMask maskBelow;
    };
    Entry& entry(ContextId id);
    const Entry& entry(ContextId id) const;
    [[nodiscard]] bool eligible(const Entry& e) const noexcept;
    void rebuildOrder();

    std::vector<Entry> m_entries; // 인덱스 + 1 = ContextId
    std::vector<ContextId> m_order;
    std::vector<ContextTransition> m_transitions;
    u64 m_serial = 0;
    bool m_orderDirty = true;
    WindowId m_focus;
    InputSnapshot m_work;
    InputSnapshot m_filtered;
};

// 표준 입력 컨텍스트 프리셋 (게임 · 에디터 · UI · 모달 · 콘솔 · 텍스트 편집 · 디버그 · 카메라)
enum class ContextPreset : u8 {
    Gameplay = 0,
    CameraControl,
    Editor,
    Ui,
    TextEditing,
    Console,
    ModalDialog,
    Debugging,
};

[[nodiscard]] inline ContextConfig makeContextConfig(ContextPreset preset, WindowId window = {}) {
    ContextConfig cfg;
    cfg.window = window;
    switch (preset) {
    case ContextPreset::Gameplay:
        cfg.name = "Gameplay";
        cfg.priority = 0;
        break;
    case ContextPreset::CameraControl:
        cfg.name = "CameraControl";
        cfg.priority = 10;
        break;
    case ContextPreset::Editor:
        cfg.name = "Editor";
        cfg.priority = 20;
        break;
    case ContextPreset::Ui:
        cfg.name = "UI";
        cfg.priority = 50;
        break;
    case ContextPreset::TextEditing:
        cfg.name = "TextEditing";
        cfg.priority = 70;
        cfg.textInput = true;
        cfg.blockCategories = categoryBit(DeviceCategory::Keyboard);
        break;
    case ContextPreset::Console:
        cfg.name = "Console";
        cfg.priority = 80;
        cfg.textInput = true;
        cfg.blockCategories = categoryBit(DeviceCategory::Keyboard);
        break;
    case ContextPreset::ModalDialog:
        cfg.name = "ModalDialog";
        cfg.priority = 100;
        cfg.modal = true;
        break;
    case ContextPreset::Debugging:
        cfg.name = "Debugging";
        cfg.priority = 120;
        break;
    }
    return cfg;
}

// 장치 묶음 밖 입력을 지운다 (Device Filtering 도우미)
void filterDevices(InputSnapshot& s, DeviceCategoryMask keep) noexcept;

} // namespace afferoryta
