// 9. Fixed Tick Input — 렌더링 FPS 와 무관한 60 Hz 시뮬레이션 틱. 프레임이 느려도 (20 FPS) 입력이 틱마다 한 번씩 소비된다
#include <cstdio>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

int main() {
    InputSystemConfig cfg;
    cfg.actionUpdate = ActionUpdateMode::Tick; // 액션은 틱 스냅샷으로
    InputSystem input(cfg);
    ManualClock clock;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    ActionMap m("Sim");
    const ActionId fire = m.addAction("Attack", ActionType::Digital).bind(Key::F).trigger(TriggerSpec::press());
    const ContextId c = input.contexts().create({.name = "Sim"}, std::move(m));
    input.contexts().push(c);
    VirtualKeyboard kb(input);

    const Duration tick = seconds(1.0 / 60.0);
    const Duration frame = milliseconds(50); // 20 FPS 렌더링
    Timestamp nextTick = clock.now() + static_cast<Timestamp>(tick);
    int attacks = 0;
    for (int f = 0; f < 6; ++f) {
        // 한 프레임 사이에 F 를 세 번 탭 (빠른 연타)
        for (int i = 0; i < 3; ++i) { // 프레임 = 틱 3 개 (50 ms)
            clock.advance(milliseconds(2));
            kb.tap(Key::F, clock.now(), milliseconds(2));
            clock.advance(tick - milliseconds(2));
        }
        (void)frame;
        input.update(clock.now()); // 렌더링 프레임 (UI 는 frame() 을 본다)
        int ticks = 0;
        while (nextTick <= clock.now()) {
            const InputSnapshot& s = input.consumeTick(nextTick);
            attacks += input.contexts().state(c).triggerCount(fire);
            (void)s;
            nextTick += static_cast<Timestamp>(tick);
            ++ticks;
        }
        std::printf("frame %d: %d ticks, attacks so far %d (frame snapshot saw F pressed: %d)\n", f, ticks, attacks, input.frame().keyboard.pressed(Key::F));
    }
    std::printf("taps 18 → attacks %d (no loss, no duplicates)\n", attacks);
    return attacks == 18 ? 0 : 1;
}
