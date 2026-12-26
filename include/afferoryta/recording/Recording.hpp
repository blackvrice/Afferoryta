#pragma once
// 입력 기록 · 재생 (Recording 모듈).
//
// 범위: 애플리케이션이 넘겨준 이벤트만 기록한다 (InputSystem::frameEvents 등). 운영체제 전역 입력을 모으는 기능은 없다 —
// 다른 앱의 입력 · 포커스 밖 입력은 백엔드가 애초에 받지 않는다. 기록을 켜는 것은 애플리케이션 (사용자 동의) 의 몫.
//
//   Recorder rec;
//   rec.begin({.application = "MyGame", .profile = profileText});
//   rec.addDevice(info);                                 // 장치 정보 (재생 시 가상 장치로 다시 만든다)
//   for (const InputEvent& e : input.frameEvents()) rec.record(e);   // 매 프레임
//   rec.markTick(tickIndex, tickEnd);                    // 고정 틱 경계 (틱 기반 재생용)
//   saveRecording("bug-1234.afrec", rec.finish());
//
//   Replayer rp(loadRecording("bug-1234.afrec").value());
//   rp.setSpeed(2.0);  rp.pause();  rp.resume();
//   rp.advance(frameDelta, [&](const InputEvent& e) { input.post(e); });  // 시각 기반
//   rp.advanceTicks(1, sink);                                             // 틱 기반 (결정적)
//
// 파일 형식 (version 1, 리틀 엔디안):
//   "AFRC" · varU version · varU flags(0) · string application · string profile · varU startTime · varU tickPeriod
//   varU deviceCount · 장치마다 (varU id · u8 type · string name · string key · string backend · varU vendor · varU product
//                                · u8 virtual · varU capabilities · u8 buttons · u8 axes)
//   varU eventCount · 이벤트마다 (varU Δtimestamp (앞 이벤트와의 차, 첫 이벤트는 startTime 과의 차, 음수 불가 → 정렬 필요)
//                                · u8 type · u8 flags · varU aux · varU window · varU device · payload 32 바이트 그대로)
//   fixed64 FNV-1a (앞의 모든 바이트) — 손상 검출
// payload 를 바이트 그대로 쓰므로 리틀 엔디안 플랫폼 (x64 · ARM64 — 지원 대상 전부) 전용이다 (static_assert).
// 버전: 읽는 쪽은 version ≤ 지원 버전만 받는다 (VersionMismatch). 새 필드는 version 을 올리고 끝에 붙인다.
// 스레드 안전: Recorder · Replayer 는 한 스레드.

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <afferoryta/device/Device.hpp>
#include <afferoryta/event/InputEvent.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

inline constexpr u32 kRecordingVersion = 1;

struct RecordingHeader {
    u32 version = kRecordingVersion;
    std::string application{};
    std::string profile{};        // 입력 프로파일 (Serialization 모듈의 텍스트 형식 등 — 애플리케이션이 정한다)
    Timestamp startTime = 0;      // 첫 기준 시각 (보통 첫 이벤트 이전)
    Duration tickPeriod = 0;      // 고정 틱 길이 (ns, 0 = 틱 없음)
    std::vector<DeviceInfo> devices{};
};

struct Recording {
    RecordingHeader header;
    std::vector<InputEvent> events; // timestamp 오름차순
    [[nodiscard]] Duration duration() const noexcept {
        return events.empty() ? 0 : elapsed(header.startTime, events.back().timestamp);
    }
    [[nodiscard]] usize tickCount() const noexcept;
};

void encodeRecording(const Recording& r, std::vector<u8>& out);
[[nodiscard]] Result<Recording> decodeRecording(std::span<const u8> bytes);
[[nodiscard]] Status saveRecording(const std::filesystem::path& path, const Recording& r);
[[nodiscard]] Result<Recording> loadRecording(const std::filesystem::path& path);

struct RecorderConfig {
    usize maxEvents = usize{1} << 24; // 넘으면 기록을 멈춘다 (truncated)
    bool skipLossyWhenFull = true;
};

class Recorder {
public:
    explicit Recorder(RecorderConfig config = {}) : m_config(config) {}

    void begin(RecordingHeader header, usize reserveEvents = 4096);
    void addDevice(const DeviceInfo& info);
    // 기록 중이 아니면 무시. 시각이 앞 이벤트보다 이르면 앞 시각으로 맞춘다 (형식은 단조 증가).
    void record(const InputEvent& e);
    void record(std::span<const InputEvent> events) {
        for (const InputEvent& e : events) {
            record(e);
        }
    }
    void markTick(u64 tickIndex, Timestamp tickEnd);
    Recording finish();
    void pause() noexcept { m_paused = true; }
    void resume() noexcept { m_paused = false; }

    [[nodiscard]] bool recording() const noexcept { return m_active && !m_paused; }
    [[nodiscard]] bool truncated() const noexcept { return m_truncated; }
    [[nodiscard]] usize size() const noexcept { return m_rec.events.size(); }

private:
    RecorderConfig m_config;
    Recording m_rec;
    bool m_active = false;
    bool m_paused = false;
    bool m_truncated = false;
};

enum class ReplayTiming : u8 {
    Preserve = 0, // 기록된 timestamp 그대로 (ManualClock · 결정적 테스트)
    Rebase,       // start(now) 기준으로 옮긴다 (실시간 재생 — 지금 시계에 맞춰 InputSystem 에 post)
};

class Replayer {
public:
    explicit Replayer(Recording recording, ReplayTiming timing = ReplayTiming::Preserve);

    void start(Timestamp now = 0); // Rebase 의 기준 시각
    void pause() noexcept { m_paused = true; }
    void resume() noexcept { m_paused = false; }
    void setSpeed(f64 speed) noexcept { m_speed = speed > 0.0 ? speed : 1.0; }
    void restart() noexcept;
    // 기록 시간축 위치를 옮긴다 (그 앞 이벤트는 보내지 않는다 — 상태가 필요하면 restart 후 빠르게 advance)
    void seek(Duration position) noexcept;

    // 실제 경과 시간 × 속도만큼 재생 위치를 옮기고 그 사이 이벤트를 sink 로 (kFlagReplayed 를 붙여서). 반환: 보낸 수
    template <class Sink>
    usize advance(Duration realDelta, Sink&& sink) {
        if (m_paused || done()) {
            return 0;
        }
        m_position += static_cast<Duration>(static_cast<f64>(realDelta) * m_speed);
        return emitUntil(m_rec.header.startTime + static_cast<Timestamp>(m_position), sink);
    }
    // 틱 경계 (TickBoundary 이벤트) n 개를 지날 때까지 보낸다 — 경계 이벤트도 보낸다
    template <class Sink>
    usize advanceTicks(usize n, Sink&& sink) {
        usize sent = 0;
        while (n > 0 && !done()) {
            InputEvent e = transformed(m_rec.events[m_cursor++]);
            m_position = static_cast<Duration>(elapsed(m_rec.header.startTime, m_rec.events[m_cursor - 1].timestamp));
            sink(static_cast<const InputEvent&>(e));
            ++sent;
            if (e.type == EventType::TickBoundary) {
                --n;
            }
        }
        return sent;
    }
    // 남은 이벤트 전부
    template <class Sink>
    usize drainAll(Sink&& sink) {
        usize sent = 0;
        while (!done()) {
            sink(static_cast<const InputEvent&>(transformed(m_rec.events[m_cursor++])));
            ++sent;
        }
        return sent;
    }

    [[nodiscard]] bool done() const noexcept { return m_cursor >= m_rec.events.size(); }
    [[nodiscard]] bool paused() const noexcept { return m_paused; }
    [[nodiscard]] f64 speed() const noexcept { return m_speed; }
    [[nodiscard]] Duration position() const noexcept { return m_position; }
    [[nodiscard]] usize cursor() const noexcept { return m_cursor; }
    [[nodiscard]] const Recording& recording() const noexcept { return m_rec; }

private:
    template <class Sink>
    usize emitUntil(Timestamp recordedTime, Sink& sink) {
        usize sent = 0;
        while (!done() && m_rec.events[m_cursor].timestamp <= recordedTime) {
            sink(static_cast<const InputEvent&>(transformed(m_rec.events[m_cursor++])));
            ++sent;
        }
        return sent;
    }
    [[nodiscard]] InputEvent transformed(const InputEvent& e) const noexcept;

    Recording m_rec;
    ReplayTiming m_timing;
    Timestamp m_base = 0;
    usize m_cursor = 0;
    Duration m_position = 0;
    f64 m_speed = 1.0;
    bool m_paused = false;
};

} // namespace afferoryta
