// 4. Runtime Key Remapping — 다음 누름으로 바인딩을 바꾸고, 충돌 처리 · 기본값 복원 · 프로파일 저장
#include <cstdio>

#include <afferoryta/action/Rebind.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/serialization/InputProfile.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

int main() {
    InputSystem input;
    ManualClock clock;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    ActionMap map("Gameplay");
    const ActionId jump = map.addAction("Jump", ActionType::Digital).bind(Key::Space);
    map.addAction("Crouch", ActionType::Digital).bind(Key::C);
    map.saveAsDefaults();
    const ContextId ctx = input.contexts().create({.name = "Gameplay"}, std::move(map));
    input.contexts().push(ctx);
    ActionMap& m = input.contexts().map(ctx);

    VirtualKeyboard kb(input);
    auto rebindWith = [&](Key k, ConflictPolicy policy) {
        RebindSession session(m, jump, 0, {}, policy);
        kb.press(k);
        clock.advance(milliseconds(16));
        input.update(clock.now());
        kb.release(k);
        auto r = session.update(input.frame());
        const char* status[] = {"Applied", "Conflict", "Rejected", "Cancelled"};
        std::printf("press %-6s policy=%d → %s; Jump = %s\n", std::string(keyName(k)).c_str(), static_cast<int>(policy),
                    r ? status[static_cast<int>(r->status)] : "(waiting)", bindingName(m.action(jump).bindings[0]).c_str());
        clock.advance(milliseconds(16));
        input.update(clock.now());
    };
    rebindWith(Key::J, ConflictPolicy::Reject);
    rebindWith(Key::C, ConflictPolicy::Reject); // Crouch 와 충돌 → 거부
    rebindWith(Key::C, ConflictPolicy::Swap);   // 맞바꿈
    std::printf("Crouch = %s\n", bindingName(m.action(m.find("Crouch")).bindings[0]).c_str());
    std::printf("profile (modified only):\n%s", writeProfile(captureProfile("player1", {&m}, true)).c_str());
    m.resetToDefaults();
    std::printf("after reset: Jump = %s\n", bindingName(m.action(jump).bindings[0]).c_str());
    return 0;
}
