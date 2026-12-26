// 10. Input Diagnostics — 이벤트 · 스냅샷 · 장치 설명, 처리 지연 히스토그램, 큐 통계 (실제 백엔드가 있으면 실제 입력)
#include <cstdio>
#include <thread>

#include <afferoryta/diagnostics/Diagnostics.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/Platform.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

int main() {
    InputSystem input;
    (void)input.setBackend(createDefaultBackend());
    VirtualMouse mouse(input);
    VirtualKeyboard kb(input);
    InputDiagnostics diag;
    LatencyHistogram latency;
    for (int f = 0; f < 120; ++f) {
        for (int i = 0; i < 16; ++i) {
            mouse.rawMotion({1.f, 0.f}); // 1 kHz 마우스 흉내
        }
        if (f % 20 == 0) {
            kb.tap(Key::Space);
        }
        const Timestamp t0 = monotonicNow();
        input.update();
        latency.record(static_cast<Duration>(monotonicNow() - t0));
        diag.sample(input, input.now());
        if (f == 0 && !input.frameEvents().empty()) {
            std::printf("%s\n", describeEvent(input.frameEvents().front()).c_str());
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    for (const DeviceInfo* d : input.devices().list()) {
        std::printf("%s\n", describeDevice(*d).c_str());
    }
    std::printf("%s\n", describeSnapshot(input.frame()).c_str());
    std::printf("update(): P50 %.1f µs, P99 %.1f µs\n", static_cast<f64>(latency.percentile(50)) / 1e3,
                static_cast<f64>(latency.percentile(99)) / 1e3);
    std::printf("%s\n", diag.report(&input).c_str());
    return 0;
}
