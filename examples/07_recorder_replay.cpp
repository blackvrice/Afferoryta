// 7. Input Recorder and Replay — 입력을 파일로 기록하고 다시 재생해 같은 액션 결과가 나오는지 확인 (결정적 재생)
//   afferoryta_example_replay [path]
#include <cstdio>
#include <filesystem>
#include <vector>

#include <afferoryta/action/ActionFrame.hpp>
#include <afferoryta/recording/Recording.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

namespace {
ActionMap makeMap() {
    ActionMap m("Gameplay");
    m.addAction("Jump", ActionType::Digital).bind(Key::Space);
    m.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D);
    return m;
}
struct Session {
    ManualClock clock;
    InputSystem input;
    ContextId ctx;
    Session() {
        input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
        input.setActionUpdateMode(ActionUpdateMode::Tick);
        ctx = input.contexts().create({.name = "g"}, makeMap());
        input.contexts().push(ctx);
    }
    u64 hash() const { return actionStateHash(input.contexts().map(ctx), input.contexts().state(ctx)); }
};
} // namespace

int main(int argc, char** argv) {
    const std::filesystem::path path = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::temp_directory_path() / "afferoryta-example.afrc";
    const Duration tick = milliseconds(16);
    std::vector<u64> live;
    {
        Session s;
        Recorder rec;
        rec.begin({.application = "example", .startTime = s.clock.now(), .tickPeriod = tick});
        VirtualKeyboard kb(s.input);
        for (int t = 0; t < 30; ++t) {
            if (t == 2) kb.press(Key::W);
            if (t == 5) kb.press(Key::Space);
            if (t == 6) kb.release(Key::Space);
            if (t == 20) kb.release(Key::W);
            s.clock.advance(tick);
            s.input.update(s.clock.now());
            rec.record(std::span<const InputEvent>(s.input.frameEvents()));
            s.input.consumeTick(s.clock.now());
            rec.markTick(s.input.tickIndex(), s.clock.now());
            live.push_back(s.hash());
        }
        if (auto st = saveRecording(path, rec.finish()); !st) {
            std::printf("save failed: %s\n", st.error().message.c_str());
            return 1;
        }
    }
    auto loaded = loadRecording(path);
    if (!loaded) {
        std::printf("load failed: %s\n", loaded.error().message.c_str());
        return 1;
    }
    std::printf("recorded %zu events, %zu ticks → %s\n", loaded->events.size(), loaded->tickCount(), path.string().c_str());

    Session s;
    std::vector<u64> replayed;
    Replayer rp(std::move(*loaded), ReplayTiming::Preserve);
    rp.start();
    while (!rp.done()) {
        Timestamp tickEnd = 0;
        rp.advanceTicks(1, [&](const InputEvent& e) {
            if (e.type == EventType::TickBoundary) {
                tickEnd = e.payload.tick.tickEnd;
            } else {
                s.input.post(e);
            }
        });
        if (tickEnd == 0) {
            break;
        }
        s.clock.set(tickEnd);
        s.input.update(tickEnd);
        s.input.consumeTick(tickEnd);
        replayed.push_back(s.hash());
    }
    const bool same = replayed == live;
    std::printf("replay %s (%zu ticks compared)\n", same ? "IDENTICAL" : "DIFFERENT", replayed.size());
    return same ? 0 : 2;
}
