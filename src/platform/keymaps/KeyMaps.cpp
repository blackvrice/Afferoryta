#include <afferoryta/platform/KeyMaps.hpp>

#include <array>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr Key offset(Key base, u32 i) noexcept { return static_cast<Key>(static_cast<u16>(base) + i); }

template <usize N>
constexpr std::array<u16, kKeyCount> reverseOf(const std::array<Key, N>& t, u16 missing) {
    std::array<u16, kKeyCount> r{};
    for (auto& v : r) {
        v = missing;
    }
    for (usize i = 0; i < N; ++i) {
        const Key k = t[i];
        if (k != Key::Unknown && r[static_cast<usize>(k)] == missing) {
            r[static_cast<usize>(k)] = static_cast<u16>(i);
        }
    }
    return r;
}

// ---------------------------------------------------------------- Win32
struct Win32Tables {
    std::array<Key, 128> normal{};
    std::array<Key, 128> extended{};
};

constexpr Win32Tables makeWin32() {
    Win32Tables t;
    auto& n = t.normal;
    auto& e = t.extended;
    n[0x01] = Key::Escape;
    for (u32 i = 0; i < 9; ++i) {
        n[0x02 + i] = offset(Key::Digit1, i);
    }
    n[0x0B] = Key::Digit0;
    n[0x0C] = Key::Minus;
    n[0x0D] = Key::Equal;
    n[0x0E] = Key::Backspace;
    n[0x0F] = Key::Tab;
    constexpr Key row1[] = {Key::Q, Key::W, Key::E, Key::R, Key::T, Key::Y, Key::U, Key::I, Key::O, Key::P};
    for (u32 i = 0; i < 10; ++i) {
        n[0x10 + i] = row1[i];
    }
    n[0x1A] = Key::LeftBracket;
    n[0x1B] = Key::RightBracket;
    n[0x1C] = Key::Enter;
    n[0x1D] = Key::LeftCtrl;
    constexpr Key row2[] = {Key::A, Key::S, Key::D, Key::F, Key::G, Key::H, Key::J, Key::K, Key::L};
    for (u32 i = 0; i < 9; ++i) {
        n[0x1E + i] = row2[i];
    }
    n[0x27] = Key::Semicolon;
    n[0x28] = Key::Apostrophe;
    n[0x29] = Key::Grave;
    n[0x2A] = Key::LeftShift;
    n[0x2B] = Key::Backslash;
    constexpr Key row3[] = {Key::Z, Key::X, Key::C, Key::V, Key::B, Key::N, Key::M};
    for (u32 i = 0; i < 7; ++i) {
        n[0x2C + i] = row3[i];
    }
    n[0x33] = Key::Comma;
    n[0x34] = Key::Period;
    n[0x35] = Key::Slash;
    n[0x36] = Key::RightShift;
    n[0x37] = Key::KpMultiply;
    n[0x38] = Key::LeftAlt;
    n[0x39] = Key::Space;
    n[0x3A] = Key::CapsLock;
    for (u32 i = 0; i < 10; ++i) {
        n[0x3B + i] = offset(Key::F1, i);
    }
    n[0x45] = Key::Pause; // E1 1D 45 — Windows 는 확장 비트 없이 0x45. NumLock 은 확장 0x45
    n[0x46] = Key::ScrollLock;
    n[0x47] = Key::Kp7;
    n[0x48] = Key::Kp8;
    n[0x49] = Key::Kp9;
    n[0x4A] = Key::KpSubtract;
    n[0x4B] = Key::Kp4;
    n[0x4C] = Key::Kp5;
    n[0x4D] = Key::Kp6;
    n[0x4E] = Key::KpAdd;
    n[0x4F] = Key::Kp1;
    n[0x50] = Key::Kp2;
    n[0x51] = Key::Kp3;
    n[0x52] = Key::Kp0;
    n[0x53] = Key::KpDecimal;
    n[0x54] = Key::PrintScreen; // Alt+SysRq
    n[0x56] = Key::NonUsBackslash;
    n[0x57] = Key::F11;
    n[0x58] = Key::F12;
    n[0x59] = Key::KpEqual;
    for (u32 i = 0; i < 11; ++i) {
        n[0x64 + i] = offset(Key::F13, i); // F13..F23
    }
    n[0x70] = Key::KanaMode;   // カタカナ/ひらがな
    n[0x71] = Key::Lang2;      // 한자
    n[0x72] = Key::Lang1;      // 한/영
    n[0x73] = Key::IntlRo;     // ろ
    n[0x76] = Key::F24;
    n[0x79] = Key::Convert;    // 変換
    n[0x7B] = Key::NonConvert; // 無変換
    n[0x7D] = Key::IntlYen;    // ¥
    n[0x7E] = Key::KpComma;

    e[0x10] = Key::MediaPrevious;
    e[0x19] = Key::MediaNext;
    e[0x1C] = Key::KpEnter;
    e[0x1D] = Key::RightCtrl;
    e[0x20] = Key::VolumeMute;
    e[0x22] = Key::MediaPlayPause;
    e[0x24] = Key::MediaStop;
    e[0x2E] = Key::VolumeDown;
    e[0x30] = Key::VolumeUp;
    e[0x35] = Key::KpDivide;
    e[0x37] = Key::PrintScreen;
    e[0x38] = Key::RightAlt;
    e[0x45] = Key::NumLock;
    e[0x46] = Key::Pause; // Ctrl+Break
    e[0x47] = Key::Home;
    e[0x48] = Key::Up;
    e[0x49] = Key::PageUp;
    e[0x4B] = Key::Left;
    e[0x4D] = Key::Right;
    e[0x4F] = Key::End;
    e[0x50] = Key::Down;
    e[0x51] = Key::PageDown;
    e[0x52] = Key::Insert;
    e[0x53] = Key::Delete;
    e[0x5B] = Key::LeftSuper;
    e[0x5C] = Key::RightSuper;
    e[0x5D] = Key::Menu;
    e[0x69] = Key::BrowserForward;
    e[0x6A] = Key::BrowserBack;
    return t;
}
constexpr Win32Tables kWin32 = makeWin32();

constexpr std::array<Key, 256> makeVk() {
    std::array<Key, 256> v{};
    v[0x08] = Key::Backspace;
    v[0x09] = Key::Tab;
    v[0x0D] = Key::Enter;
    v[0x13] = Key::Pause;
    v[0x14] = Key::CapsLock;
    v[0x15] = Key::Lang1; // VK_HANGUL
    v[0x19] = Key::Lang2; // VK_HANJA
    v[0x1B] = Key::Escape;
    v[0x1C] = Key::Convert;
    v[0x1D] = Key::NonConvert;
    v[0x20] = Key::Space;
    v[0x21] = Key::PageUp;
    v[0x22] = Key::PageDown;
    v[0x23] = Key::End;
    v[0x24] = Key::Home;
    v[0x25] = Key::Left;
    v[0x26] = Key::Up;
    v[0x27] = Key::Right;
    v[0x28] = Key::Down;
    v[0x2C] = Key::PrintScreen;
    v[0x2D] = Key::Insert;
    v[0x2E] = Key::Delete;
    v[0x30] = Key::Digit0;
    for (u32 i = 0; i < 9; ++i) {
        v[0x31 + i] = offset(Key::Digit1, i);
    }
    for (u32 i = 0; i < 26; ++i) {
        v[0x41 + i] = offset(Key::A, i);
    }
    v[0x5B] = Key::LeftSuper;
    v[0x5C] = Key::RightSuper;
    v[0x5D] = Key::Menu;
    v[0x60] = Key::Kp0;
    for (u32 i = 0; i < 9; ++i) {
        v[0x61 + i] = offset(Key::Kp1, i);
    }
    v[0x6A] = Key::KpMultiply;
    v[0x6B] = Key::KpAdd;
    v[0x6D] = Key::KpSubtract;
    v[0x6E] = Key::KpDecimal;
    v[0x6F] = Key::KpDivide;
    for (u32 i = 0; i < 24; ++i) {
        v[0x70 + i] = offset(Key::F1, i);
    }
    v[0x90] = Key::NumLock;
    v[0x91] = Key::ScrollLock;
    v[0xA0] = Key::LeftShift;
    v[0xA1] = Key::RightShift;
    v[0xA2] = Key::LeftCtrl;
    v[0xA3] = Key::RightCtrl;
    v[0xA4] = Key::LeftAlt;
    v[0xA5] = Key::RightAlt;
    v[0xA6] = Key::BrowserBack;
    v[0xA7] = Key::BrowserForward;
    v[0xAD] = Key::VolumeMute;
    v[0xAE] = Key::VolumeDown;
    v[0xAF] = Key::VolumeUp;
    v[0xB0] = Key::MediaNext;
    v[0xB1] = Key::MediaPrevious;
    v[0xB2] = Key::MediaStop;
    v[0xB3] = Key::MediaPlayPause;
    v[0xBA] = Key::Semicolon;
    v[0xBB] = Key::Equal;
    v[0xBC] = Key::Comma;
    v[0xBD] = Key::Minus;
    v[0xBE] = Key::Period;
    v[0xBF] = Key::Slash;
    v[0xC0] = Key::Grave;
    v[0xDB] = Key::LeftBracket;
    v[0xDC] = Key::Backslash;
    v[0xDD] = Key::RightBracket;
    v[0xDE] = Key::Apostrophe;
    v[0xE2] = Key::NonUsBackslash;
    // 일반 VK_SHIFT · VK_CONTROL · VK_MENU (0x10~0x12) 는 좌우를 모른다 → 왼쪽으로
    v[0x10] = Key::LeftShift;
    v[0x11] = Key::LeftCtrl;
    v[0x12] = Key::LeftAlt;
    return v;
}
constexpr std::array<Key, 256> kVk = makeVk();

// ---------------------------------------------------------------- evdev
constexpr usize kEvdevCount = 256;
constexpr std::array<Key, kEvdevCount> makeEvdev() {
    std::array<Key, kEvdevCount> t{};
    t[1] = Key::Escape;
    for (u32 i = 0; i < 9; ++i) {
        t[2 + i] = offset(Key::Digit1, i);
    }
    t[11] = Key::Digit0;
    t[12] = Key::Minus;
    t[13] = Key::Equal;
    t[14] = Key::Backspace;
    t[15] = Key::Tab;
    constexpr Key row1[] = {Key::Q, Key::W, Key::E, Key::R, Key::T, Key::Y, Key::U, Key::I, Key::O, Key::P};
    for (u32 i = 0; i < 10; ++i) {
        t[16 + i] = row1[i];
    }
    t[26] = Key::LeftBracket;
    t[27] = Key::RightBracket;
    t[28] = Key::Enter;
    t[29] = Key::LeftCtrl;
    constexpr Key row2[] = {Key::A, Key::S, Key::D, Key::F, Key::G, Key::H, Key::J, Key::K, Key::L};
    for (u32 i = 0; i < 9; ++i) {
        t[30 + i] = row2[i];
    }
    t[39] = Key::Semicolon;
    t[40] = Key::Apostrophe;
    t[41] = Key::Grave;
    t[42] = Key::LeftShift;
    t[43] = Key::Backslash;
    constexpr Key row3[] = {Key::Z, Key::X, Key::C, Key::V, Key::B, Key::N, Key::M};
    for (u32 i = 0; i < 7; ++i) {
        t[44 + i] = row3[i];
    }
    t[51] = Key::Comma;
    t[52] = Key::Period;
    t[53] = Key::Slash;
    t[54] = Key::RightShift;
    t[55] = Key::KpMultiply;
    t[56] = Key::LeftAlt;
    t[57] = Key::Space;
    t[58] = Key::CapsLock;
    for (u32 i = 0; i < 10; ++i) {
        t[59 + i] = offset(Key::F1, i);
    }
    t[69] = Key::NumLock;
    t[70] = Key::ScrollLock;
    t[71] = Key::Kp7;
    t[72] = Key::Kp8;
    t[73] = Key::Kp9;
    t[74] = Key::KpSubtract;
    t[75] = Key::Kp4;
    t[76] = Key::Kp5;
    t[77] = Key::Kp6;
    t[78] = Key::KpAdd;
    t[79] = Key::Kp1;
    t[80] = Key::Kp2;
    t[81] = Key::Kp3;
    t[82] = Key::Kp0;
    t[83] = Key::KpDecimal;
    t[85] = Key::Lang5; // KEY_ZENKAKUHANKAKU
    t[86] = Key::NonUsBackslash;
    t[87] = Key::F11;
    t[88] = Key::F12;
    t[89] = Key::IntlRo;     // KEY_RO
    t[90] = Key::Lang3;      // KEY_KATAKANA
    t[91] = Key::Lang4;      // KEY_HIRAGANA
    t[92] = Key::Convert;    // KEY_HENKAN
    t[93] = Key::KanaMode;   // KEY_KATAKANAHIRAGANA
    t[94] = Key::NonConvert; // KEY_MUHENKAN
    t[95] = Key::KpComma;    // KEY_KPJPCOMMA
    t[96] = Key::KpEnter;
    t[97] = Key::RightCtrl;
    t[98] = Key::KpDivide;
    t[99] = Key::PrintScreen;
    t[100] = Key::RightAlt;
    t[102] = Key::Home;
    t[103] = Key::Up;
    t[104] = Key::PageUp;
    t[105] = Key::Left;
    t[106] = Key::Right;
    t[107] = Key::End;
    t[108] = Key::Down;
    t[109] = Key::PageDown;
    t[110] = Key::Insert;
    t[111] = Key::Delete;
    t[113] = Key::VolumeMute;
    t[114] = Key::VolumeDown;
    t[115] = Key::VolumeUp;
    t[117] = Key::KpEqual;
    t[119] = Key::Pause;
    t[121] = Key::KpComma;
    t[122] = Key::Lang1; // KEY_HANGEUL
    t[123] = Key::Lang2; // KEY_HANJA
    t[124] = Key::IntlYen;
    t[125] = Key::LeftSuper;
    t[126] = Key::RightSuper;
    t[127] = Key::Menu;
    t[158] = Key::BrowserBack;
    t[159] = Key::BrowserForward;
    t[163] = Key::MediaNext;
    t[164] = Key::MediaPlayPause;
    t[165] = Key::MediaPrevious;
    t[166] = Key::MediaStop;
    for (u32 i = 0; i < 12; ++i) {
        t[183 + i] = offset(Key::F13, i);
    }
    return t;
}
constexpr std::array<Key, kEvdevCount> kEvdev = makeEvdev();
constexpr std::array<u16, kKeyCount> kEvdevReverse = reverseOf(kEvdev, 0);

// ---------------------------------------------------------------- macOS
constexpr std::array<Key, 128> makeMac() {
    std::array<Key, 128> t{};
    constexpr Key a[] = {Key::A, Key::S, Key::D, Key::F, Key::H, Key::G, Key::Z, Key::X, Key::C, Key::V, Key::NonUsBackslash,
                         Key::B, Key::Q, Key::W, Key::E, Key::R, Key::Y, Key::T, Key::Digit1, Key::Digit2, Key::Digit3,
                         Key::Digit4, Key::Digit6, Key::Digit5, Key::Equal, Key::Digit9, Key::Digit7, Key::Minus, Key::Digit8,
                         Key::Digit0, Key::RightBracket, Key::O, Key::U, Key::LeftBracket, Key::I, Key::P, Key::Enter, Key::L,
                         Key::J, Key::Apostrophe, Key::K, Key::Semicolon, Key::Backslash, Key::Comma, Key::Slash, Key::N,
                         Key::M, Key::Period, Key::Tab, Key::Space, Key::Grave, Key::Backspace};
    for (u32 i = 0; i < sizeof(a) / sizeof(a[0]); ++i) {
        t[i] = a[i]; // 0x00 .. 0x33
    }
    t[0x35] = Key::Escape;
    t[0x36] = Key::RightSuper;
    t[0x37] = Key::LeftSuper;
    t[0x38] = Key::LeftShift;
    t[0x39] = Key::CapsLock;
    t[0x3A] = Key::LeftAlt;
    t[0x3B] = Key::LeftCtrl;
    t[0x3C] = Key::RightShift;
    t[0x3D] = Key::RightAlt;
    t[0x3E] = Key::RightCtrl;
    t[0x40] = Key::F17;
    t[0x41] = Key::KpDecimal;
    t[0x43] = Key::KpMultiply;
    t[0x45] = Key::KpAdd;
    t[0x47] = Key::NumLock; // kVK_ANSI_KeypadClear
    t[0x48] = Key::VolumeUp;
    t[0x49] = Key::VolumeDown;
    t[0x4A] = Key::VolumeMute;
    t[0x4B] = Key::KpDivide;
    t[0x4C] = Key::KpEnter;
    t[0x4E] = Key::KpSubtract;
    t[0x4F] = Key::F18;
    t[0x50] = Key::F19;
    t[0x51] = Key::KpEqual;
    t[0x52] = Key::Kp0;
    for (u32 i = 0; i < 7; ++i) {
        t[0x53 + i] = offset(Key::Kp1, i); // Kp1..Kp7
    }
    t[0x5A] = Key::F20;
    t[0x5B] = Key::Kp8;
    t[0x5C] = Key::Kp9;
    t[0x5D] = Key::IntlYen;  // kVK_JIS_Yen
    t[0x5E] = Key::IntlRo;   // kVK_JIS_Underscore
    t[0x5F] = Key::KpComma;  // kVK_JIS_KeypadComma
    t[0x60] = Key::F5;
    t[0x61] = Key::F6;
    t[0x62] = Key::F7;
    t[0x63] = Key::F3;
    t[0x64] = Key::F8;
    t[0x65] = Key::F9;
    t[0x66] = Key::Lang2; // kVK_JIS_Eisu
    t[0x67] = Key::F11;
    t[0x68] = Key::Lang1; // kVK_JIS_Kana
    t[0x69] = Key::F13;
    t[0x6A] = Key::F16;
    t[0x6B] = Key::F14;
    t[0x6D] = Key::F10;
    t[0x6E] = Key::Menu;
    t[0x6F] = Key::F12;
    t[0x71] = Key::F15;
    t[0x72] = Key::Insert; // kVK_Help
    t[0x73] = Key::Home;
    t[0x74] = Key::PageUp;
    t[0x75] = Key::Delete;
    t[0x76] = Key::F4;
    t[0x77] = Key::End;
    t[0x78] = Key::F2;
    t[0x79] = Key::PageDown;
    t[0x7A] = Key::F1;
    t[0x7B] = Key::Left;
    t[0x7C] = Key::Right;
    t[0x7D] = Key::Down;
    t[0x7E] = Key::Up;
    return t;
}
constexpr std::array<Key, 128> kMac = makeMac();
constexpr std::array<u16, kKeyCount> kMacReverse = reverseOf(kMac, 0xFFFF);

// ---------------------------------------------------------------- USB HID (SDL3 scancode)
constexpr std::array<Key, 256> makeHid() {
    std::array<Key, 256> t{};
    for (u32 i = 0; i < 26; ++i) {
        t[0x04 + i] = offset(Key::A, i);
    }
    for (u32 i = 0; i < 9; ++i) {
        t[0x1E + i] = offset(Key::Digit1, i);
    }
    t[0x27] = Key::Digit0;
    t[0x28] = Key::Enter;
    t[0x29] = Key::Escape;
    t[0x2A] = Key::Backspace;
    t[0x2B] = Key::Tab;
    t[0x2C] = Key::Space;
    t[0x2D] = Key::Minus;
    t[0x2E] = Key::Equal;
    t[0x2F] = Key::LeftBracket;
    t[0x30] = Key::RightBracket;
    t[0x31] = Key::Backslash;
    t[0x32] = Key::Backslash; // Non-US # — ISO 배열에서 같은 자리
    t[0x33] = Key::Semicolon;
    t[0x34] = Key::Apostrophe;
    t[0x35] = Key::Grave;
    t[0x36] = Key::Comma;
    t[0x37] = Key::Period;
    t[0x38] = Key::Slash;
    t[0x39] = Key::CapsLock;
    for (u32 i = 0; i < 12; ++i) {
        t[0x3A + i] = offset(Key::F1, i);
    }
    t[0x46] = Key::PrintScreen;
    t[0x47] = Key::ScrollLock;
    t[0x48] = Key::Pause;
    t[0x49] = Key::Insert;
    t[0x4A] = Key::Home;
    t[0x4B] = Key::PageUp;
    t[0x4C] = Key::Delete;
    t[0x4D] = Key::End;
    t[0x4E] = Key::PageDown;
    t[0x4F] = Key::Right;
    t[0x50] = Key::Left;
    t[0x51] = Key::Down;
    t[0x52] = Key::Up;
    t[0x53] = Key::NumLock;
    t[0x54] = Key::KpDivide;
    t[0x55] = Key::KpMultiply;
    t[0x56] = Key::KpSubtract;
    t[0x57] = Key::KpAdd;
    t[0x58] = Key::KpEnter;
    for (u32 i = 0; i < 9; ++i) {
        t[0x59 + i] = offset(Key::Kp1, i);
    }
    t[0x62] = Key::Kp0;
    t[0x63] = Key::KpDecimal;
    t[0x64] = Key::NonUsBackslash;
    t[0x65] = Key::Menu;
    t[0x67] = Key::KpEqual;
    for (u32 i = 0; i < 12; ++i) {
        t[0x68 + i] = offset(Key::F13, i);
    }
    t[0x7F] = Key::VolumeMute;
    t[0x80] = Key::VolumeUp;
    t[0x81] = Key::VolumeDown;
    t[0x85] = Key::KpComma;
    t[0x87] = Key::IntlRo;
    t[0x88] = Key::KanaMode;
    t[0x89] = Key::IntlYen;
    t[0x8A] = Key::Convert;
    t[0x8B] = Key::NonConvert;
    t[0x90] = Key::Lang1;
    t[0x91] = Key::Lang2;
    t[0x92] = Key::Lang3;
    t[0x93] = Key::Lang4;
    t[0x94] = Key::Lang5;
    t[0xE0] = Key::LeftCtrl;
    t[0xE1] = Key::LeftShift;
    t[0xE2] = Key::LeftAlt;
    t[0xE3] = Key::LeftSuper;
    t[0xE4] = Key::RightCtrl;
    t[0xE5] = Key::RightShift;
    t[0xE6] = Key::RightAlt;
    t[0xE7] = Key::RightSuper;
    return t;
}
constexpr std::array<Key, 256> kHid = makeHid();
constexpr std::array<u16, kKeyCount> kHidReverse = reverseOf(kHid, 0);

} // namespace

namespace win32 {

Key keyFromScancode(u32 scancode, bool extended, u32 vk) noexcept {
    // 스캔 코드만으로 구분되지 않거나 드라이버마다 다른 키는 가상 키가 이긴다 (한국어 배열의 한/영 · 한자 자리).
    switch (vk) {
    case 0x15:
        return Key::Lang1;
    case 0x19:
        return Key::Lang2;
    case 0x13:
        return Key::Pause;
    case 0x90:
        return Key::NumLock;
    default:
        break;
    }
    if (scancode == 0) {
        return vk != 0 && vk != kVkProcessKey ? keyFromVirtualKey(vk) : Key::Unknown;
    }
    if (scancode >= 128) {
        return Key::Unknown;
    }
    const Key k = extended ? kWin32.extended[scancode] : kWin32.normal[scancode];
    if (k == Key::Unknown && vk != 0 && vk != kVkProcessKey) {
        return keyFromVirtualKey(vk);
    }
    return k;
}

Key keyFromVirtualKey(u32 vk) noexcept { return vk < kVk.size() ? kVk[vk] : Key::Unknown; }

Scancode scancodeFromKey(Key key) noexcept {
    if (key == Key::Unknown) {
        return {};
    }
    for (u32 i = 0; i < 128; ++i) {
        if (kWin32.normal[i] == key) {
            return {i, false};
        }
    }
    for (u32 i = 0; i < 128; ++i) {
        if (kWin32.extended[i] == key) {
            return {i, true};
        }
    }
    return {};
}

} // namespace win32

namespace evdev {
Key keyFromCode(u32 code) noexcept { return code < kEvdevCount ? kEvdev[code] : Key::Unknown; }
u32 codeFromKey(Key key) noexcept {
    const auto i = static_cast<usize>(key);
    return key == Key::Unknown || i >= kKeyCount ? 0u : kEvdevReverse[i];
}
} // namespace evdev

namespace macos {
Key keyFromKeyCode(u32 keyCode) noexcept { return keyCode < kMac.size() ? kMac[keyCode] : Key::Unknown; }
u32 keyCodeFromKey(Key key) noexcept {
    const auto i = static_cast<usize>(key);
    return key == Key::Unknown || i >= kKeyCount ? 0xFFFFu : kMacReverse[i];
}
} // namespace macos

namespace hid {
Key keyFromUsage(u32 usage) noexcept { return usage < kHid.size() ? kHid[usage] : Key::Unknown; }
u32 usageFromKey(Key key) noexcept {
    const auto i = static_cast<usize>(key);
    return key == Key::Unknown || i >= kKeyCount ? 0u : kHidReverse[i];
}
} // namespace hid

} // namespace afferoryta
