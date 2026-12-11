#include <afferoryta/gamepad/GamepadMapping.hpp>

#include <algorithm>
#include <charconv>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

// 매핑 문자열의 필드 이름 → 버튼 · 축
struct FieldName {
    std::string_view name;
    bool isAxis;
    u8 index;
};
constexpr FieldName kFields[] = {
    {"a", false, static_cast<u8>(GamepadButton::South)},
    {"b", false, static_cast<u8>(GamepadButton::East)},
    {"x", false, static_cast<u8>(GamepadButton::West)},
    {"y", false, static_cast<u8>(GamepadButton::North)},
    {"leftshoulder", false, static_cast<u8>(GamepadButton::LeftShoulder)},
    {"rightshoulder", false, static_cast<u8>(GamepadButton::RightShoulder)},
    {"back", false, static_cast<u8>(GamepadButton::Back)},
    {"start", false, static_cast<u8>(GamepadButton::Start)},
    {"guide", false, static_cast<u8>(GamepadButton::Guide)},
    {"leftstick", false, static_cast<u8>(GamepadButton::LeftStick)},
    {"rightstick", false, static_cast<u8>(GamepadButton::RightStick)},
    {"dpup", false, static_cast<u8>(GamepadButton::DpadUp)},
    {"dpdown", false, static_cast<u8>(GamepadButton::DpadDown)},
    {"dpleft", false, static_cast<u8>(GamepadButton::DpadLeft)},
    {"dpright", false, static_cast<u8>(GamepadButton::DpadRight)},
    {"misc1", false, static_cast<u8>(GamepadButton::Misc1)},
    {"paddle1", false, static_cast<u8>(GamepadButton::Paddle1)},
    {"paddle2", false, static_cast<u8>(GamepadButton::Paddle2)},
    {"paddle3", false, static_cast<u8>(GamepadButton::Paddle3)},
    {"paddle4", false, static_cast<u8>(GamepadButton::Paddle4)},
    {"touchpad", false, static_cast<u8>(GamepadButton::Touchpad)},
    {"leftx", true, static_cast<u8>(GamepadAxis::LeftX)},
    {"lefty", true, static_cast<u8>(GamepadAxis::LeftY)},
    {"rightx", true, static_cast<u8>(GamepadAxis::RightX)},
    {"righty", true, static_cast<u8>(GamepadAxis::RightY)},
    {"lefttrigger", true, static_cast<u8>(GamepadAxis::LeftTrigger)},
    {"righttrigger", true, static_cast<u8>(GamepadAxis::RightTrigger)},
};

bool parseU(std::string_view s, unsigned& out, int base = 10) {
    if (s.empty()) {
        return false;
    }
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}

std::optional<GamepadMapping::Source> parseSource(std::string_view v) {
    GamepadMapping::Source src;
    if (v.empty()) {
        return std::nullopt;
    }
    if (v.back() == '~') {
        src.invert = true;
        v.remove_suffix(1);
    }
    if (v.size() < 2) {
        return std::nullopt;
    }
    const char kind = v.front();
    v.remove_prefix(1);
    unsigned n = 0;
    if (kind == 'b') {
        if (!parseU(v, n) || n >= RawGamepadInput::kMaxButtons) {
            return std::nullopt;
        }
        src.kind = GamepadMapping::Source::Kind::Button;
    } else if (kind == 'a') {
        if (!parseU(v, n) || n >= RawGamepadInput::kMaxAxes) {
            return std::nullopt;
        }
        src.kind = GamepadMapping::Source::Kind::Axis;
    } else if (kind == 'h') {
        const auto dot = v.find('.');
        unsigned mask = 0;
        if (dot == std::string_view::npos || !parseU(v.substr(0, dot), n) || !parseU(v.substr(dot + 1), mask) ||
            n >= RawGamepadInput::kMaxHats || mask == 0 || mask > 15) {
            return std::nullopt;
        }
        src.kind = GamepadMapping::Source::Kind::Hat;
        src.hatMask = static_cast<u8>(mask);
    } else {
        return std::nullopt;
    }
    src.index = static_cast<u8>(n);
    return src;
}

std::string sourceString(const GamepadMapping::Source& s) {
    std::string out;
    switch (s.kind) {
    case GamepadMapping::Source::Kind::Button:
        out = "b" + std::to_string(s.index);
        break;
    case GamepadMapping::Source::Kind::Axis:
        out = "a" + std::to_string(s.index);
        break;
    case GamepadMapping::Source::Kind::Hat:
        out = "h" + std::to_string(s.index) + "." + std::to_string(s.hatMask);
        break;
    case GamepadMapping::Source::Kind::None:
        return {};
    }
    if (s.invert) {
        out.push_back('~');
    }
    return out;
}

f32 readSource(const GamepadMapping::Source& s, const RawGamepadInput& raw, bool asAxis) noexcept {
    f32 v = 0.f;
    switch (s.kind) {
    case GamepadMapping::Source::Kind::None:
        return 0.f;
    case GamepadMapping::Source::Kind::Button:
        v = ((raw.buttons >> s.index) & 1u) ? 1.f : 0.f;
        break;
    case GamepadMapping::Source::Kind::Axis:
        v = raw.axes[s.index];
        if (!asAxis) {
            v = v > 0.5f ? 1.f : 0.f; // 축 → 버튼: 절반 이상
        }
        break;
    case GamepadMapping::Source::Kind::Hat:
        v = (raw.hats[s.index] & s.hatMask) == s.hatMask ? 1.f : 0.f;
        break;
    }
    return s.invert ? -v : v;
}

} // namespace

Result<GamepadMapping> GamepadMapping::parse(std::string_view text) {
    GamepadMapping m;
    std::vector<std::string_view> parts;
    usize start = 0;
    while (start <= text.size()) {
        const usize comma = text.find(',', start);
        const usize end = comma == std::string_view::npos ? text.size() : comma;
        parts.push_back(text.substr(start, end - start));
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }
    if (parts.size() < 2) {
        return makeError(ErrorCode::ParseError, "gamepad mapping needs '<vid>:<pid>,<name>,...'");
    }
    const std::string_view id = parts[0];
    const auto colon = id.find(':');
    unsigned vid = 0;
    unsigned pid = 0;
    if (colon == std::string_view::npos || !parseU(id.substr(0, colon), vid, 16) ||
        !parseU(id.substr(colon + 1), pid, 16) || vid > 0xFFFF || pid > 0xFFFF) {
        return makeError(ErrorCode::ParseError, "gamepad mapping: bad '<vid>:<pid>' (hex)", std::string(id));
    }
    m.vendorId = static_cast<u16>(vid);
    m.productId = static_cast<u16>(pid);
    m.name = std::string(parts[1]);
    for (usize i = 2; i < parts.size(); ++i) {
        const std::string_view field = parts[i];
        if (field.empty()) {
            continue;
        }
        const auto sep = field.find(':');
        if (sep == std::string_view::npos) {
            return makeError(ErrorCode::ParseError, "gamepad mapping: field without ':'", std::string(field));
        }
        const std::string_view key = field.substr(0, sep);
        const auto* f = std::find_if(std::begin(kFields), std::end(kFields),
                                     [&](const FieldName& fn) { return fn.name == key; });
        if (f == std::end(kFields)) {
            return makeError(ErrorCode::ParseError, "gamepad mapping: unknown field", std::string(key));
        }
        auto src = parseSource(field.substr(sep + 1));
        if (!src) {
            return makeError(ErrorCode::ParseError, "gamepad mapping: bad source", std::string(field));
        }
        if (f->isAxis) {
            m.axes[f->index] = *src;
        } else {
            m.buttons[f->index] = *src;
        }
    }
    return m;
}

std::string GamepadMapping::toString() const {
    char id[16];
    const auto hex4 = [](char* p, unsigned v) {
        constexpr char kHex[] = "0123456789abcdef";
        for (int i = 3; i >= 0; --i) {
            p[i] = kHex[v & 0xF];
            v >>= 4;
        }
    };
    hex4(id, vendorId);
    id[4] = ':';
    hex4(id + 5, productId);
    std::string out(id, 9);
    out += ",";
    out += name;
    for (const FieldName& f : kFields) {
        const Source& s = f.isAxis ? axes[f.index] : buttons[f.index];
        if (s.kind == Source::Kind::None) {
            continue;
        }
        out += ",";
        out += f.name;
        out += ":";
        out += sourceString(s);
    }
    return out;
}

MappedGamepad applyMapping(const GamepadMapping& mapping, const RawGamepadInput& raw) noexcept {
    MappedGamepad out;
    for (usize i = 0; i < kGamepadButtonCount; ++i) {
        if (readSource(mapping.buttons[i], raw, false) > 0.5f) {
            out.buttons |= 1u << i;
        }
    }
    for (usize i = 0; i < kGamepadAxisCount; ++i) {
        f32 v = readSource(mapping.axes[i], raw, true);
        const bool trigger = i == static_cast<usize>(GamepadAxis::LeftTrigger) ||
                             i == static_cast<usize>(GamepadAxis::RightTrigger);
        if (trigger && mapping.axes[i].kind == GamepadMapping::Source::Kind::Axis) {
            v = (v + 1.f) * 0.5f; // −1..1 축 → 0..1 트리거
        }
        out.axes[i] = std::clamp(v, trigger ? 0.f : -1.f, 1.f);
    }
    return out;
}

usize GamepadMappingDatabase::addFromText(std::string_view text, usize* rejected) {
    usize added = 0;
    usize bad = 0;
    usize pos = 0;
    while (pos < text.size()) {
        usize end = text.find('\n', pos);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        std::string_view line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
            line.remove_suffix(1);
        }
        while (!line.empty() && line.front() == ' ') {
            line.remove_prefix(1);
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        auto m = GamepadMapping::parse(line);
        if (m) {
            add(std::move(*m));
            ++added;
        } else {
            ++bad;
        }
    }
    if (rejected != nullptr) {
        *rejected = bad;
    }
    return added;
}

void GamepadMappingDatabase::add(GamepadMapping m) {
    for (GamepadMapping& existing : m_mappings) {
        if (existing.vendorId == m.vendorId && existing.productId == m.productId) {
            existing = std::move(m); // 나중 것이 이긴다 (사용자 매핑이 기본값을 덮는다)
            return;
        }
    }
    m_mappings.push_back(std::move(m));
}

const GamepadMapping* GamepadMappingDatabase::find(u16 vendorId, u16 productId) const noexcept {
    for (const GamepadMapping& m : m_mappings) {
        if (m.vendorId == vendorId && m.productId == productId) {
            return &m;
        }
    }
    return nullptr;
}

PlayerSlots::PlayerSlots(usize maxPlayers) noexcept : m_entries(std::clamp<usize>(maxPlayers, 1, 255)) {}

u8 PlayerSlots::assign(DeviceId device, std::string_view persistentKey) {
    if (const u8 existing = playerOf(device); existing != 0) {
        return existing;
    }
    // 1) 같은 장치가 다시 연결됨 → 원래 번호
    if (!persistentKey.empty()) {
        for (usize i = 0; i < m_entries.size(); ++i) {
            Entry& e = m_entries[i];
            if (!e.active && e.key == persistentKey) {
                e.device = device;
                e.active = true;
                return static_cast<u8>(i + 1);
            }
        }
    }
    // 2) 한 번도 쓰지 않은 가장 작은 번호, 3) 비어 있는 가장 작은 번호 (다른 장치의 기억을 덮는다)
    for (int pass = 0; pass < 2; ++pass) {
        for (usize i = 0; i < m_entries.size(); ++i) {
            Entry& e = m_entries[i];
            if (!e.active && (pass == 1 || e.key.empty())) {
                e.device = device;
                e.key = std::string(persistentKey);
                e.active = true;
                return static_cast<u8>(i + 1);
            }
        }
    }
    return 0;
}

void PlayerSlots::release(DeviceId device) {
    for (Entry& e : m_entries) {
        if (e.active && e.device == device) {
            e.active = false;
            e.device = kNoDevice; // key 는 남긴다 — 재연결 복원
        }
    }
}

Status PlayerSlots::setPlayer(DeviceId device, u8 player) {
    if (player == 0 || player > m_entries.size()) {
        return makeError(ErrorCode::OutOfRange, "player number out of range");
    }
    const u8 current = playerOf(device);
    if (current == 0) {
        return makeError(ErrorCode::NotFound, "device has no player slot");
    }
    if (current != player) {
        std::swap(m_entries[current - 1], m_entries[player - 1]);
    }
    return {};
}

u8 PlayerSlots::playerOf(DeviceId device) const noexcept {
    for (usize i = 0; i < m_entries.size(); ++i) {
        if (m_entries[i].active && m_entries[i].device == device) {
            return static_cast<u8>(i + 1);
        }
    }
    return 0;
}

DeviceId PlayerSlots::deviceOf(u8 player) const noexcept {
    if (player == 0 || player > m_entries.size() || !m_entries[player - 1].active) {
        return kNoDevice;
    }
    return m_entries[player - 1].device;
}

} // namespace afferoryta
