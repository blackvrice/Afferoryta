// 예제 13: Graphoryta 연동 어댑터 패턴 (Afferoryta 는 Graphoryta 에 직접 의존하지 않는다).
//
// 핵심 패턴:
//   - 입력 스레드에서 InputSystem::update() 가 불변 스냅샷을 게시한다.
//   - 렌더 스레드 (Graphoryta 프레임 루프) 는 readFrameSnapshotIfNewer() 로 힙 할당 없이 최신 스냅샷을 읽는다.
//   - 카메라 제어 컨텍스트 (ContextPreset::CameraControl) 와 창 리사이즈 / DPI 이벤트를 분리 처리한다.
#include <cstdio>
#include <memory>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

using namespace afferoryta;

namespace {

// Graphoryta 렌더러와 연결하는 얇은 어댑터 예시
class GraphorytaInputBridge {
public:
    explicit GraphorytaInputBridge(InputSystem& input) : m_input(input) {
        ActionMap cam("CameraControl");
        m_orbit = cam.addAction("Orbit", ActionType::Axis2D).bind(MouseAxis::RawDelta, Processor::sensitivity(0.25f));
        m_zoom = cam.addAction("Zoom", ActionType::Axis1D).bind(MouseAxis::WheelY);
        m_move = cam.addAction("Move", ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D);
        m_ctx = m_input.contexts().create(makeContextConfig(ContextPreset::CameraControl), std::move(cam));
        m_input.contexts().push(m_ctx);
    }

    // 렌더 스레드에서 호출 가능 (멀티스레드 읽기 안전)
    bool syncRenderSnapshot() noexcept {
        if (!m_input.readFrameSnapshotIfNewer(m_lastVersion, m_renderSnap)) {
            return false;
        }
        m_lastVersion = m_renderSnap.version;
        return true;
    }

    [[nodiscard]] const InputSnapshot& renderSnapshot() const noexcept { return m_renderSnap; }
    [[nodiscard]] Vec2 cameraMove() const { return m_input.contexts().state(m_ctx).axis2D(m_move); }
    [[nodiscard]] Vec2 cameraOrbit() const { return m_input.contexts().state(m_ctx).axis2D(m_orbit); }

private:
    InputSystem& m_input;
    ContextId m_ctx;
    ActionId m_orbit;
    ActionId m_zoom;
    ActionId m_move;
    u64 m_lastVersion = 0;
    InputSnapshot m_renderSnap;
};

} // namespace

int main() {
    ManualClock clock;
    InputSystem input;
    input.setClock([](void* u) noexcept { return static_cast<ManualClock*>(u)->now(); }, &clock);
    (void)input.setBackend(std::make_unique<HeadlessBackend>());

    const WindowId win = *input.registerWindow({.name = "GraphorytaViewport"});
    GraphorytaInputBridge bridge(input);

    VirtualKeyboard kb(input);
    VirtualMouse mouse(input);
    kb.setWindow(win);
    mouse.setWindow(win);

    kb.press(Key::W, clock.advance(milliseconds(1)));
    mouse.rawMotion({12.f, -4.f}, clock.advance(milliseconds(1)));
    input.update(clock.advance(milliseconds(16)));

    if (!bridge.syncRenderSnapshot()) {
        std::puts("Graphoryta bridge failed to observe new snapshot");
        return 1;
    }
    const Vec2 move = bridge.cameraMove();
    const Vec2 orbit = bridge.cameraOrbit();
    std::printf("Graphoryta bridge OK: snapVersion=%llu move=(%.1f,%.1f) orbit=(%.2f,%.2f)\n",
                static_cast<unsigned long long>(bridge.renderSnapshot().version), static_cast<double>(move.x),
                static_cast<double>(move.y), static_cast<double>(orbit.x), static_cast<double>(orbit.y));
    return (move.y > 0.5f && orbit.x > 0.f) ? 0 : 1;
}
