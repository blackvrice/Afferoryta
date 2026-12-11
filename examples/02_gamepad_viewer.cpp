// 2. Gamepad Viewer — 연결된 게임패드의 버튼 · 축 · 배터리 · Capability (Windows: XInput). 진동 테스트: South 버튼
//   afferoryta_example_gamepad [--seconds N]
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Platform.hpp>

using namespace afferoryta;

int main(int argc, char** argv) {
    double secs = 20.0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--seconds") == 0) {
            secs = std::atof(argv[i + 1]);
        }
    }
    InputSystem input;
    (void)input.setBackend(createDefaultBackend());
    std::printf("backend: %s (native: %s). Watching gamepads for %.0f s…\n", std::string(input.backend()->name()).c_str(),
                hasNativeBackend() ? "yes" : "no — headless, no physical pads", secs);
    // 포커스 없이도 보이게 (콘솔 예제는 등록 창이 없다)
    const Timestamp end = monotonicNow() + static_cast<Timestamp>(seconds(secs));
    u64 lastRevision = ~u64{0};
    while (monotonicNow() < end) {
        input.update();
        if (input.devices().revision() != lastRevision) {
            lastRevision = input.devices().revision();
            std::printf("--- devices ---\n");
            for (const DeviceInfo* d : input.devices().list(DeviceType::Gamepad)) {
                std::printf("  %s\n", d->name.c_str());
            }
        }
        const InputSnapshot& s = input.frame();
        for (u8 slot = 0; slot < kMaxGamepads; ++slot) {
            const GamepadState& g = s.gamepad(slot);
            if (!g.connected) {
                continue;
            }
            for (usize b = 0; b < kGamepadButtonCount; ++b) {
                if (g.wasPressed(static_cast<GamepadButton>(b))) {
                    std::printf("pad %u: %s\n", slot, std::string(gamepadButtonName(static_cast<GamepadButton>(b))).c_str());
                }
            }
            if (g.wasPressed(GamepadButton::South)) {
                const Status st = input.haptics().play(slot, HapticEffect::rumble(0.6f, 0.3f, milliseconds(200)), input.now());
                if (!st) {
                    std::printf("  rumble unsupported: %s\n", st.error().message.c_str());
                }
            }
            if (s.index % 30 == 0) {
                std::printf("pad %u  L(%+.2f %+.2f) R(%+.2f %+.2f) LT %.2f RT %.2f\n", slot, g.axes[0], g.axes[1], g.axes[2], g.axes[3], g.axes[4], g.axes[5]);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    return 0;
}
