#include <afferoryta/keyboard/KeyboardLayout.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

char32_t UsQwertyLayout::character(Key key, Modifiers mods) const noexcept {
    const bool shift = mods.shift();
    const auto k = static_cast<u16>(key);
    if (k >= static_cast<u16>(Key::A) && k <= static_cast<u16>(Key::Z)) {
        const char32_t base = shift ? U'A' : U'a';
        return base + (k - static_cast<u16>(Key::A));
    }
    if (k >= static_cast<u16>(Key::Digit0) && k <= static_cast<u16>(Key::Digit9)) {
        const u16 d = static_cast<u16>(k - static_cast<u16>(Key::Digit0));
        constexpr char32_t kShifted[] = {U')', U'!', U'@', U'#', U'$', U'%', U'^', U'&', U'*', U'('};
        return shift ? kShifted[d] : U'0' + d;
    }
    switch (key) {
    case Key::Space:
        return U' ';
    case Key::Minus:
        return shift ? U'_' : U'-';
    case Key::Equal:
        return shift ? U'+' : U'=';
    case Key::LeftBracket:
        return shift ? U'{' : U'[';
    case Key::RightBracket:
        return shift ? U'}' : U']';
    case Key::Backslash:
        return shift ? U'|' : U'\\';
    case Key::Semicolon:
        return shift ? U':' : U';';
    case Key::Apostrophe:
        return shift ? U'"' : U'\'';
    case Key::Grave:
        return shift ? U'~' : U'`';
    case Key::Comma:
        return shift ? U'<' : U',';
    case Key::Period:
        return shift ? U'>' : U'.';
    case Key::Slash:
        return shift ? U'?' : U'/';
    case Key::KpDivide:
        return U'/';
    case Key::KpMultiply:
        return U'*';
    case Key::KpSubtract:
        return U'-';
    case Key::KpAdd:
        return U'+';
    case Key::KpDecimal:
        return U'.';
    case Key::KpEqual:
        return U'=';
    default:
        break;
    }
    if (k >= static_cast<u16>(Key::Kp1) && k <= static_cast<u16>(Key::Kp9)) {
        return U'1' + (k - static_cast<u16>(Key::Kp1));
    }
    if (key == Key::Kp0) {
        return U'0';
    }
    return 0;
}

std::string keyDisplayName(Key key, const KeyboardLayout& layout) {
    if (key == Key::Space) {
        return "Space";
    }
    char32_t c = layout.character(key, Modifiers{});
    if (c >= U'a' && c <= U'z') {
        c = c - U'a' + U'A';
    }
    if (c != 0 && c > 0x20 && c < 0x7F) {
        return std::string(1, static_cast<char>(c));
    }
    if (c >= 0x80) {
        // UTF-8 로 (비라틴 배열)
        std::string out;
        if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
        return out;
    }
    return std::string(keyName(key));
}

} // namespace afferoryta
