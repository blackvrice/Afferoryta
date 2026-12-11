#include <afferoryta/recording/Recording.hpp>

#include <algorithm>
#include <bit>
#include <cstring>

#include <axiontela/io/FileIo.hpp>
#include <axiontela/serialization/ByteStream.hpp>
#include <axiontela/utility/Fnv1a.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

static_assert(std::endian::native == std::endian::little, "recording format stores payload bytes; little-endian only");

namespace {
constexpr char kMagic[4] = {'A', 'F', 'R', 'C'};
constexpr usize kPayloadBytes = sizeof(InputEvent::payload);
} // namespace

usize Recording::tickCount() const noexcept {
    return static_cast<usize>(
        std::count_if(events.begin(), events.end(), [](const InputEvent& e) { return e.type == EventType::TickBoundary; }));
}

void encodeRecording(const Recording& r, std::vector<u8>& out) {
    out.clear();
    out.reserve(64 + r.events.size() * 24);
    axiontela::ByteWriter w(out);
    w.bytes(kMagic, 4);
    w.varU(kRecordingVersion);
    w.varU(0);
    w.string(r.header.application);
    w.string(r.header.profile);
    w.varU(r.header.startTime);
    w.varU(static_cast<u64>(std::max<Duration>(r.header.tickPeriod, 0)));
    w.varU(r.header.devices.size());
    for (const DeviceInfo& d : r.header.devices) {
        w.varU(d.id.value);
        w.u8v(static_cast<u8>(d.type));
        w.string(d.name);
        w.string(d.persistentKey);
        w.string(d.backend);
        w.varU(d.vendorId);
        w.varU(d.productId);
        w.u8v(d.isVirtual ? 1 : 0);
        w.varU(d.capabilities.bits());
        w.u8v(d.buttonCount);
        w.u8v(d.axisCount);
    }
    w.varU(r.events.size());
    Timestamp prev = r.header.startTime;
    for (const InputEvent& e : r.events) {
        const Timestamp t = std::max(e.timestamp, prev);
        w.varU(t - prev);
        prev = t;
        w.u8v(static_cast<u8>(e.type));
        w.u8v(e.flags);
        w.varU(e.aux);
        w.varU(e.window.value);
        w.varU(e.device.value);
        u8 payload[kPayloadBytes];
        std::memcpy(payload, &e.payload, kPayloadBytes);
        w.bytes(std::span<const u8>(payload, kPayloadBytes));
    }
    w.fixed64(axiontela::fnv1a64(std::span<const u8>(out.data(), out.size())));
}

Result<Recording> decodeRecording(std::span<const u8> bytes) {
    if (bytes.size() < 4 + 8 || std::memcmp(bytes.data(), kMagic, 4) != 0) {
        return makeError(ErrorCode::ParseError, "recording: bad magic");
    }
    const usize body = bytes.size() - 8;
    {
        axiontela::ByteReader tail(bytes.subspan(body));
        const u64 stored = tail.fixed64();
        if (stored != axiontela::fnv1a64(bytes.first(body))) {
            return makeError(ErrorCode::ValidationFailed, "recording: checksum mismatch (corrupted file)");
        }
    }
    axiontela::ByteReader r(bytes.first(body));
    (void)r.take(4);
    Recording rec;
    const u64 version = r.varU();
    if (r.error() || version == 0 || version > kRecordingVersion) {
        return makeError(ErrorCode::VersionMismatch, "recording: unsupported version");
    }
    rec.header.version = static_cast<u32>(version);
    (void)r.varU(); // flags
    rec.header.application = std::string(r.string());
    rec.header.profile = std::string(r.string(usize{64} << 20));
    rec.header.startTime = r.varU();
    rec.header.tickPeriod = static_cast<Duration>(r.varU());
    const u64 deviceCount = r.varU();
    if (r.error() || deviceCount > 4096) {
        return makeError(ErrorCode::ParseError, "recording: bad device table");
    }
    rec.header.devices.reserve(static_cast<usize>(deviceCount));
    for (u64 i = 0; i < deviceCount; ++i) {
        DeviceInfo d;
        d.id = DeviceId{static_cast<u32>(r.varU())};
        d.type = static_cast<DeviceType>(r.u8v());
        d.name = std::string(r.string());
        d.persistentKey = std::string(r.string());
        d.backend = std::string(r.string());
        d.vendorId = static_cast<u16>(r.varU());
        d.productId = static_cast<u16>(r.varU());
        d.isVirtual = r.u8v() != 0;
        d.capabilities = CapabilitySet::fromBits(r.varU());
        d.buttonCount = r.u8v();
        d.axisCount = r.u8v();
        rec.header.devices.push_back(std::move(d));
    }
    const u64 eventCount = r.varU();
    // 이벤트 하나는 최소 1+1+1+1+1+1+32 바이트
    if (r.error() || eventCount > r.remaining() / (6 + kPayloadBytes)) {
        return makeError(ErrorCode::ParseError, "recording: bad event count");
    }
    rec.events.resize(static_cast<usize>(eventCount));
    Timestamp t = rec.header.startTime;
    for (InputEvent& e : rec.events) {
        t += r.varU();
        e.timestamp = t;
        const u8 type = r.u8v();
        if (type >= static_cast<u8>(EventType::Count)) {
            return makeError(ErrorCode::ParseError, "recording: unknown event type");
        }
        e.type = static_cast<EventType>(type);
        e.flags = r.u8v();
        e.aux = static_cast<u16>(r.varU());
        e.window = WindowId{static_cast<u32>(r.varU())};
        e.device = DeviceId{static_cast<u32>(r.varU())};
        const u8* p = r.take(kPayloadBytes);
        if (!p) {
            return makeError(ErrorCode::ParseError, "recording: truncated event");
        }
        std::memcpy(&e.payload, p, kPayloadBytes);
    }
    if (r.error() || !r.atEnd()) {
        return makeError(ErrorCode::ParseError, "recording: truncated or trailing bytes");
    }
    return rec;
}

Status saveRecording(const std::filesystem::path& path, const Recording& r) {
    std::vector<u8> bytes;
    encodeRecording(r, bytes);
    auto st = axiontela::io::writeFileAtomic(path, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    if (!st) {
        return std::unexpected(st.error());
    }
    return {};
}

Result<Recording> loadRecording(const std::filesystem::path& path) {
    auto data = axiontela::io::readFile(path);
    if (!data) {
        return std::unexpected(data.error());
    }
    return decodeRecording(std::span<const u8>(reinterpret_cast<const u8*>(data->data()), data->size()));
}

// --- Recorder ---

void Recorder::begin(RecordingHeader header, usize reserveEvents) {
    m_rec = Recording{};
    m_rec.header = std::move(header);
    m_rec.header.version = kRecordingVersion;
    m_rec.events.reserve(reserveEvents);
    m_active = true;
    m_paused = false;
    m_truncated = false;
}

void Recorder::addDevice(const DeviceInfo& info) {
    for (DeviceInfo& d : m_rec.header.devices) {
        if (d.id == info.id) {
            d = info;
            return;
        }
    }
    m_rec.header.devices.push_back(info);
}

void Recorder::record(const InputEvent& in) {
    if (!recording()) {
        return;
    }
    if (m_rec.events.size() >= m_config.maxEvents) {
        m_truncated = true;
        return;
    }
    InputEvent e = in;
    e.sequence = 0; // 재생 때 다시 붙는다
    if (m_rec.header.startTime == 0 && m_rec.events.empty()) {
        m_rec.header.startTime = e.timestamp;
    }
    const Timestamp floor = m_rec.events.empty() ? m_rec.header.startTime : m_rec.events.back().timestamp;
    if (e.timestamp < floor) {
        e.timestamp = floor;
    }
    m_rec.events.push_back(e);
}

void Recorder::markTick(u64 tickIndex, Timestamp tickEnd) {
    InputEvent e;
    e.type = EventType::TickBoundary;
    e.timestamp = tickEnd;
    e.payload.tick.tickIndex = tickIndex;
    e.payload.tick.tickEnd = tickEnd;
    record(e);
}

Recording Recorder::finish() {
    m_active = false;
    return std::move(m_rec);
}

// --- Replayer ---

Replayer::Replayer(Recording recording, ReplayTiming timing) : m_rec(std::move(recording)), m_timing(timing) {
    m_base = m_rec.header.startTime;
}

void Replayer::start(Timestamp now) {
    m_base = (m_timing == ReplayTiming::Rebase && now != 0) ? now : m_rec.header.startTime;
    restart();
}

void Replayer::restart() noexcept {
    m_cursor = 0;
    m_position = 0;
}

void Replayer::seek(Duration position) noexcept {
    m_position = std::max<Duration>(position, 0);
    const Timestamp t = m_rec.header.startTime + static_cast<Timestamp>(m_position);
    m_cursor = static_cast<usize>(std::lower_bound(m_rec.events.begin(), m_rec.events.end(), t,
                                                   [](const InputEvent& e, Timestamp v) { return e.timestamp < v; }) -
                                  m_rec.events.begin());
}

InputEvent Replayer::transformed(const InputEvent& in) const noexcept {
    InputEvent e = in;
    e.sequence = 0;
    e.flags = static_cast<u8>((e.flags | kFlagReplayed) & ~kFlagConsumed);
    if (m_timing == ReplayTiming::Rebase) {
        e.timestamp = m_base + (in.timestamp - m_rec.header.startTime);
        if (e.type == EventType::TickBoundary) {
            e.payload.tick.tickEnd = e.timestamp;
        }
    }
    return e;
}

} // namespace afferoryta
