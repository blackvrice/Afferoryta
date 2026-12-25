// Win32 입력 백엔드. 이 파일만 windows.h 를 포함한다 (공개 헤더에는 네이티브 자료형이 없다).
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <imm.h>
#include <xinput.h>

#include <afferoryta/platform/Win32Backend.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/KeyMaps.hpp>
#include <afferoryta/text_input/TextInput.hpp>
#include <axiontela/text/Utf8.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

std::string toUtf8(const wchar_t* s, usize n) {
    return text::fromUtf16(std::u16string_view(reinterpret_cast<const char16_t*>(s), n));
}

u16 parseHex4(const std::string& s, std::string_view tag) {
    const auto p = s.find(tag);
    if (p == std::string::npos || p + tag.size() + 4 > s.size()) {
        return 0;
    }
    u16 v = 0;
    for (usize i = 0; i < 4; ++i) {
        const char c = s[p + tag.size() + i];
        u16 d = 0;
        if (c >= '0' && c <= '9') {
            d = static_cast<u16>(c - '0');
        } else if (c >= 'A' && c <= 'F') {
            d = static_cast<u16>(c - 'A' + 10);
        } else if (c >= 'a' && c <= 'f') {
            d = static_cast<u16>(c - 'a' + 10);
        } else {
            return 0;
        }
        v = static_cast<u16>(v * 16 + d);
    }
    return v;
}

Modifiers currentModifiers() noexcept {
    u8 b = 0;
    if (GetKeyState(VK_SHIFT) & 0x8000) {
        b |= Modifiers::kShift;
    }
    if (GetKeyState(VK_CONTROL) & 0x8000) {
        b |= Modifiers::kCtrl;
    }
    if (GetKeyState(VK_MENU) & 0x8000) {
        b |= Modifiers::kAlt;
    }
    if ((GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000)) {
        b |= Modifiers::kSuper;
    }
    return Modifiers{b};
}

u8 currentLocks() noexcept {
    u8 b = 0;
    if (GetKeyState(VK_CAPITAL) & 1) {
        b |= LockState::kCapsLock;
    }
    if (GetKeyState(VK_NUMLOCK) & 1) {
        b |= LockState::kNumLock;
    }
    if (GetKeyState(VK_SCROLL) & 1) {
        b |= LockState::kScrollLock;
    }
    return b;
}

// 운영체제 자판 배열 (ToUnicodeEx). 0x4 플래그 = 키보드 상태 (데드 키) 를 바꾸지 않는다 (Windows 10 1607+).
class Win32KeyboardLayout final : public KeyboardLayout {
public:
    [[nodiscard]] char32_t character(Key key, Modifiers mods) const noexcept override {
        const win32::Scancode sc = win32::scancodeFromKey(key);
        if (sc.code == 0) {
            return 0;
        }
        HKL hkl = GetKeyboardLayout(0);
        const UINT vk = MapVirtualKeyExW(sc.code | (sc.extended ? 0xE000u : 0u), MAPVK_VSC_TO_VK_EX, hkl);
        if (vk == 0) {
            return 0;
        }
        BYTE state[256]{};
        if (mods.bits & Modifiers::kShift) {
            state[VK_SHIFT] = 0x80;
        }
        if ((mods.bits & Modifiers::kCtrl) && (mods.bits & Modifiers::kAlt)) { // AltGr
            state[VK_CONTROL] = 0x80;
            state[VK_MENU] = 0x80;
        }
        WCHAR buf[4]{};
        const int n = ToUnicodeEx(vk, sc.code, state, buf, 4, 0x4, hkl);
        if (n == 2 && IS_HIGH_SURROGATE(buf[0]) && IS_LOW_SURROGATE(buf[1])) {
            return 0x10000u + ((static_cast<char32_t>(buf[0]) - 0xD800u) << 10) + (static_cast<char32_t>(buf[1]) - 0xDC00u);
        }
        if (n != 0 && buf[0] >= 0x20 && buf[0] != 0x7F) {
            return buf[0]; // n < 0 = 데드 키 (그 글자)
        }
        return 0;
    }
    [[nodiscard]] std::string_view name() const noexcept override {
        WCHAR klid[KL_NAMELENGTH]{};
        if (GetKeyboardLayoutNameW(klid)) {
            m_name = "win32:" + toUtf8(klid, wcslen(klid));
        } else {
            m_name = "win32";
        }
        return m_name;
    }

private:
    mutable std::string m_name;
};

using PfnXInputGetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
using PfnXInputSetState = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);
using PfnXInputGetBattery = DWORD(WINAPI*)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION*);
using PfnXInputGetCaps = DWORD(WINAPI*)(DWORD, DWORD, XINPUT_CAPABILITIES*);

struct XInputButtonMap {
    WORD mask;
    GamepadButton button;
};

constexpr XInputButtonMap kXInputButtons[] = {
    {XINPUT_GAMEPAD_A, GamepadButton::South},
    {XINPUT_GAMEPAD_B, GamepadButton::East},
    {XINPUT_GAMEPAD_X, GamepadButton::West},
    {XINPUT_GAMEPAD_Y, GamepadButton::North},
    {XINPUT_GAMEPAD_LEFT_SHOULDER, GamepadButton::LeftShoulder},
    {XINPUT_GAMEPAD_RIGHT_SHOULDER, GamepadButton::RightShoulder},
    {XINPUT_GAMEPAD_BACK, GamepadButton::Back},
    {XINPUT_GAMEPAD_START, GamepadButton::Start},
    {XINPUT_GAMEPAD_LEFT_THUMB, GamepadButton::LeftStick},
    {XINPUT_GAMEPAD_RIGHT_THUMB, GamepadButton::RightStick},
    {XINPUT_GAMEPAD_DPAD_UP, GamepadButton::DpadUp},
    {XINPUT_GAMEPAD_DPAD_DOWN, GamepadButton::DpadDown},
    {XINPUT_GAMEPAD_DPAD_LEFT, GamepadButton::DpadLeft},
    {XINPUT_GAMEPAD_DPAD_RIGHT, GamepadButton::DpadRight},
};

f32 thumb(SHORT v) noexcept { return v < 0 ? static_cast<f32>(v) / 32768.f : static_cast<f32>(v) / 32767.f; }

LRESULT CALLBACK subclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data);

} // namespace

struct Win32Backend::Impl {
    struct Window {
        WindowId id;
        HWND hwnd = nullptr;
        CursorMode cursor = CursorMode::Normal;
        bool focused = false;
        bool inside = false;
        bool hasLast = false;
        Vec2 last;
        bool subclassed = false;
    };
    struct Pad {
        bool connected = false;
        DWORD packet = 0;
        XINPUT_GAMEPAD last{};
        DeviceId device;
        bool rumble = false;
        BatteryStatus battery;
        Timestamp nextBattery = 0;
    };

    Win32Backend* self = nullptr;
    Win32BackendOptions opt;
    InputSystem* sys = nullptr;
    DWORD thread = 0;
    std::vector<Window> windows;

    // 키보드 · 텍스트
    WCHAR highSurrogate = 0;
    bool leftShiftDown = false;
    bool rightShiftDown = false;
    bool printDown = false;
    Win32KeyboardLayout layout;
    DeviceId lastRawKeyboardDevice;

    // 마우스
    u8 captured = 0;
    ClickTracker clicks;
    HWND rawTarget = nullptr;
    std::vector<std::pair<HANDLE, DeviceId>> rawDevices;
    std::vector<std::pair<HANDLE, std::pair<LONG, LONG>>> absoluteLast;

    // IME
    bool textEnabled = false;
    WindowId textWindow;
    bool composing = false;
    bool compHasText = false;
    bool hasTextRect = false;
    Rect textRect;

    // 터치 · 펜
    std::vector<std::pair<HANDLE, DeviceId>> pointerDevices;

    // GameInput (동적 로드 탐지) 및 XInput 폴백
    HMODULE gameInputDll = nullptr;
    bool gameInputAvailable = false;
    std::string diagnostic;

    // XInput
    HMODULE xinput = nullptr;
    PfnXInputGetState xGetState = nullptr;
    PfnXInputSetState xSetState = nullptr;
    PfnXInputGetBattery xGetBattery = nullptr;
    PfnXInputGetCaps xGetCaps = nullptr;
    std::array<Pad, XUSER_MAX_COUNT> pads{};
    Timestamp nextScan = 0;

    // ------------------------------------------------------------------ 공통
    Window* find(HWND h) noexcept {
        for (Window& w : windows) {
            if (w.hwnd == h) {
                return &w;
            }
        }
        return nullptr;
    }
    Window* find(WindowId id) noexcept {
        for (Window& w : windows) {
            if (w.id == id) {
                return &w;
            }
        }
        return nullptr;
    }
    [[nodiscard]] bool onInputThread() const noexcept { return GetCurrentThreadId() == thread; }
    [[nodiscard]] f32 scaleOf(WindowId id) const noexcept {
        if (sys) {
            if (const WindowInfo* wi = sys->window(id)) {
                return wi->metrics.contentScale > 0.f ? wi->metrics.contentScale : 1.f;
            }
        }
        return 1.f;
    }
    void post(const InputEvent& e) {
        if (sys) {
            sys->post(e);
        }
    }

    // ------------------------------------------------------------------ 장치
    DeviceId rawDevice(HANDLE h) const noexcept {
        for (const auto& [handle, id] : rawDevices) {
            if (handle == h) {
                return id;
            }
        }
        return {};
    }
    DeviceId registerRaw(HANDLE h, DWORD type) {
        if (!sys || !onInputThread() || h == nullptr) {
            return {};
        }
        if (const DeviceId existing = rawDevice(h); existing.valid()) {
            return existing;
        }
        UINT size = 0;
        GetRawInputDeviceInfoW(h, RIDI_DEVICENAME, nullptr, &size);
        std::wstring path(size, L'\0');
        if (size > 0 && GetRawInputDeviceInfoW(h, RIDI_DEVICENAME, path.data(), &size) != static_cast<UINT>(-1)) {
            path.resize(wcslen(path.c_str()));
        } else {
            path.clear();
        }
        DeviceInfo info;
        info.persistentKey = toUtf8(path.data(), path.size());
        info.vendorId = parseHex4(info.persistentKey, "VID_");
        if (info.vendorId == 0) {
            info.vendorId = parseHex4(info.persistentKey, "vid_");
        }
        info.productId = parseHex4(info.persistentKey, "PID_");
        if (info.productId == 0) {
            info.productId = parseHex4(info.persistentKey, "pid_");
        }
        info.backend = "win32.rawinput";
        if (type == RIM_TYPEMOUSE) {
            info.type = DeviceType::Mouse;
            info.name = "Mouse";
            info.capabilities = CapabilitySet{Capability::MouseAbsolute, Capability::MouseRaw, Capability::MouseHighResWheel,
                                              Capability::MouseHorizontalWheel, Capability::CursorHide, Capability::CursorConfine,
                                              Capability::CursorLock, Capability::MultiMouse};
        } else if (type == RIM_TYPEKEYBOARD) {
            info.type = DeviceType::Keyboard;
            info.name = "Keyboard";
            info.capabilities = CapabilitySet{Capability::Keyboard, Capability::KeyboardLayout, Capability::TextInput,
                                              Capability::ImeComposition, Capability::ImeCandidateWindow};
        } else {
            return {};
        }
        if (info.vendorId != 0) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), " (%04X:%04X)", info.vendorId, info.productId);
            info.name += buf;
        }
        const DeviceId id = sys->connectDevice(std::move(info));
        if (id.valid()) {
            rawDevices.emplace_back(h, id);
        }
        return id;
    }
    void unregisterRaw(HANDLE h) {
        for (auto it = rawDevices.begin(); it != rawDevices.end(); ++it) {
            if (it->first == h) {
                if (sys && onInputThread()) {
                    sys->disconnectDevice(it->second);
                }
                rawDevices.erase(it);
                break;
            }
        }
        std::erase_if(absoluteLast, [&](const auto& p) { return p.first == h; });
    }
    void enumerateRaw() {
        UINT count = 0;
        if (GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST)) != 0 || count == 0) {
            return;
        }
        std::vector<RAWINPUTDEVICELIST> list(count);
        const UINT got = GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST));
        if (got == static_cast<UINT>(-1)) {
            return;
        }
        for (UINT i = 0; i < got; ++i) {
            if (list[i].dwType == RIM_TYPEMOUSE || list[i].dwType == RIM_TYPEKEYBOARD) {
                registerRaw(list[i].hDevice, list[i].dwType);
            }
        }
    }
    void registerRawInput(HWND target) {
        if (!(opt.rawMouse || opt.deviceNotifications || opt.rawKeyboardDeviceId)) {
            return;
        }
        RAWINPUTDEVICE rid[2]{};
        UINT n = 0;
        const DWORD notify = opt.deviceNotifications ? RIDEV_DEVNOTIFY : 0;
        if (opt.rawMouse || opt.deviceNotifications) {
            rid[n++] = {0x01, 0x02, notify, target}; // 마우스 (포커스가 있을 때만 — RIDEV_INPUTSINK 없음)
        }
        if (opt.deviceNotifications || opt.rawKeyboardDeviceId) {
            rid[n++] = {0x01, 0x06, notify, target}; // 키보드: 연결 감지 및 다중 키보드 DeviceId 식별 (키 이벤트는 WM_KEYDOWN 단일 경로)
        }
        if (n > 0 && RegisterRawInputDevices(rid, n, sizeof(RAWINPUTDEVICE))) {
            rawTarget = target;
        }
    }
    void unregisterRawInput() {
        if (!rawTarget) {
            return;
        }
        RAWINPUTDEVICE rid[2]{};
        UINT n = 0;
        if (opt.rawMouse || opt.deviceNotifications) {
            rid[n++] = {0x01, 0x02, RIDEV_REMOVE, nullptr};
        }
        if (opt.deviceNotifications || opt.rawKeyboardDeviceId) {
            rid[n++] = {0x01, 0x06, RIDEV_REMOVE, nullptr};
        }
        if (n > 0) {
            RegisterRawInputDevices(rid, n, sizeof(RAWINPUTDEVICE));
        }
        rawTarget = nullptr;
    }

    // ------------------------------------------------------------------ 커서
    void applyCursor(Window& w) {
        const bool active = w.focused && GetForegroundWindow() == GetAncestor(w.hwnd, GA_ROOT);
        if (!active || w.cursor == CursorMode::Normal || w.cursor == CursorMode::Hidden) {
            ClipCursor(nullptr);
            return;
        }
        RECT r{};
        GetClientRect(w.hwnd, &r);
        MapWindowPoints(w.hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        if (w.cursor == CursorMode::Locked) {
            const LONG cx = (r.left + r.right) / 2;
            const LONG cy = (r.top + r.bottom) / 2;
            r = RECT{cx, cy, cx + 1, cy + 1};
            SetCursorPos(cx, cy);
        }
        ClipCursor(&r);
    }

    // ------------------------------------------------------------------ IME
    void completeComposition(HWND h) {
        if (HIMC imc = ImmGetContext(h)) {
            ImmNotifyIME(imc, NI_COMPOSITIONSTR, CPS_COMPLETE, 0); // 결과 문자열을 먼저 보낸다 → 조합 중 글자를 잃지 않는다
            ImmReleaseContext(h, imc);
        }
    }
    void applyImePosition(Window& w) {
        if (!hasTextRect) {
            return;
        }
        HIMC imc = ImmGetContext(w.hwnd);
        if (!imc) {
            return;
        }
        const f32 s = scaleOf(w.id);
        const LONG x = static_cast<LONG>(textRect.x * s);
        const LONG y = static_cast<LONG>(textRect.y * s);
        const LONG wd = static_cast<LONG>(textRect.width * s);
        const LONG ht = static_cast<LONG>(textRect.height * s);
        COMPOSITIONFORM cf{};
        cf.dwStyle = CFS_POINT;
        cf.ptCurrentPos = {x, y};
        ImmSetCompositionWindow(imc, &cf);
        CANDIDATEFORM cand{};
        cand.dwIndex = 0;
        cand.dwStyle = CFS_EXCLUDE;
        cand.ptCurrentPos = {x, y + ht};
        cand.rcArea = RECT{x, y, x + wd, y + ht};
        ImmSetCandidateWindow(imc, &cand);
        ImmReleaseContext(w.hwnd, imc);
    }
    void setImeEnabled(HWND h, bool on) {
        if (on) {
            ImmAssociateContextEx(h, nullptr, IACE_DEFAULT);
        } else {
            completeComposition(h);
            ImmAssociateContextEx(h, nullptr, 0); // 게임 입력 중에는 IME 를 끈다 (키가 VK_PROCESSKEY 로 먹히지 않게)
        }
    }
    void postComposition(Window& w, HIMC imc, LPARAM flags) {
        if (flags & GCS_RESULTSTR) {
            const LONG bytes = ImmGetCompositionStringW(imc, GCS_RESULTSTR, nullptr, 0);
            std::wstring s(static_cast<usize>(std::max<LONG>(bytes, 0)) / sizeof(wchar_t), L'\0');
            if (bytes > 0) {
                ImmGetCompositionStringW(imc, GCS_RESULTSTR, s.data(), static_cast<DWORD>(bytes));
            }
            const std::string u = toUtf8(s.data(), s.size());
            if (composing) {
                sys->postText(EventType::CompositionCommit, u, w.id);
                composing = false;
                compHasText = false;
            } else if (!u.empty()) {
                sys->postText(EventType::TextInput, u, w.id);
            }
        }
        if (flags & GCS_COMPSTR) {
            const LONG bytes = ImmGetCompositionStringW(imc, GCS_COMPSTR, nullptr, 0);
            std::wstring s(static_cast<usize>(std::max<LONG>(bytes, 0)) / sizeof(wchar_t), L'\0');
            if (bytes > 0) {
                ImmGetCompositionStringW(imc, GCS_COMPSTR, s.data(), static_cast<DWORD>(bytes));
            }
            const std::u16string_view s16(reinterpret_cast<const char16_t*>(s.data()), s.size());
            i16 cursor = -1;
            if (flags & GCS_CURSORPOS) {
                const LONG c = ImmGetCompositionStringW(imc, GCS_CURSORPOS, nullptr, 0);
                if (c >= 0) {
                    cursor = static_cast<i16>(std::min<usize>(text::codepointIndexFromUtf16(s16, static_cast<usize>(c)), 0x7FFF));
                }
            }
            u16 tStart = 0;
            u16 tLen = 0;
            if (flags & GCS_COMPATTR) {
                const LONG n = ImmGetCompositionStringW(imc, GCS_COMPATTR, nullptr, 0);
                if (n > 0) {
                    std::vector<BYTE> attr(static_cast<usize>(n));
                    ImmGetCompositionStringW(imc, GCS_COMPATTR, attr.data(), static_cast<DWORD>(n));
                    usize a = attr.size();
                    usize b = attr.size();
                    for (usize i = 0; i < attr.size(); ++i) {
                        const bool target = attr[i] == ATTR_TARGET_CONVERTED || attr[i] == ATTR_TARGET_NOTCONVERTED;
                        if (target && a == attr.size()) {
                            a = i;
                        }
                        if (!target && a != attr.size() && b == attr.size()) {
                            b = i;
                        }
                    }
                    if (a != attr.size()) {
                        const usize ca = text::codepointIndexFromUtf16(s16, a);
                        const usize cb = text::codepointIndexFromUtf16(s16, std::min(b, s16.size()));
                        tStart = static_cast<u16>(std::min<usize>(ca, 0xFFFF));
                        tLen = static_cast<u16>(std::min<usize>(cb - ca, 0xFFFF));
                    }
                }
            }
            if (!composing) {
                InputEvent st{};
                st.type = EventType::CompositionStart;
                st.window = w.id;
                st.payload.text.cursor = -1;
                post(st);
                composing = true;
            }
            compHasText = !s.empty();
            sys->postText(EventType::CompositionUpdate, toUtf8(s.data(), s.size()), w.id, 0, cursor, tStart, tLen);
        }
    }

    // ------------------------------------------------------------------ 키보드
    void postKey(Window& w, bool down, Key key, u32 scancode, bool extended, u32 vk, bool repeat, bool imeProcessed) {
        InputEvent e = makeKeyEvent(down, key, 0, currentModifiers(), repeat, w.id, lastRawKeyboardDevice);
        e.payload.key.locks = currentLocks();
        e.payload.key.scancode = scancode | (extended ? 0xE000u : 0u);
        e.payload.key.nativeKey = vk;
        e.payload.key.logical = down ? layout.character(key, Modifiers{}) : 0;
        if (imeProcessed) {
            e.flags = static_cast<u8>(e.flags | kFlagImeProcessed);
        }
        post(e);
        if (key == Key::LeftShift) {
            leftShiftDown = down;
        } else if (key == Key::RightShift) {
            rightShiftDown = down;
        }
    }
    void fixShift(Window& w) {
        // 양쪽 Shift 를 함께 누르고 하나를 떼면 Windows 가 KEYUP 을 보내지 않는다 → 실제 상태로 맞춘다
        if (leftShiftDown && !(GetKeyState(VK_LSHIFT) & 0x8000)) {
            postKey(w, false, Key::LeftShift, 0x2A, false, VK_LSHIFT, false, false);
        }
        if (rightShiftDown && !(GetKeyState(VK_RSHIFT) & 0x8000)) {
            postKey(w, false, Key::RightShift, 0x36, false, VK_RSHIFT, false, false);
        }
    }
    bool isFakeCtrl(const Win32Message& m, bool down) {
        // AltGr = 가짜 LeftCtrl + RightAlt (같은 시각). 다음 메시지가 확장 Alt 면 가짜 Ctrl 은 버린다.
        MSG next{};
        if (!PeekMessageW(&next, nullptr, 0, 0, PM_NOREMOVE)) {
            return false;
        }
        const UINT want1 = down ? WM_KEYDOWN : WM_KEYUP;
        const UINT want2 = down ? WM_SYSKEYDOWN : WM_SYSKEYUP;
        return (next.message == want1 || next.message == want2) && next.wParam == VK_MENU && (next.lParam & (1 << 24)) &&
               next.time == static_cast<DWORD>(GetMessageTime()) && next.hwnd == static_cast<HWND>(m.hwnd);
    }
    Win32MessageResult onKey(Window& w, const Win32Message& m, bool down) {
        const u32 scancode = static_cast<u32>((m.lParam >> 16) & 0xFF);
        const bool extended = (m.lParam & (1 << 24)) != 0;
        u32 vk = static_cast<u32>(m.wParam);
        bool imeProcessed = false;
        if (vk == win32::kVkProcessKey) {
            imeProcessed = true;
            vk = ImmGetVirtualKey(static_cast<HWND>(m.hwnd));
        }
        const Key key = win32::keyFromScancode(scancode, extended, vk);
        if (key == Key::LeftCtrl && !extended && isFakeCtrl(m, down)) {
            return {};
        }
        if (key == Key::PrintScreen) {
            // PrintScreen 은 KEYUP 만 온다 (KEYDOWN 은 시스템 단축키) → 뗄 때 누름 · 뗌을 함께 보낸다
            if (down) {
                printDown = true;
            } else if (!printDown) {
                postKey(w, true, key, scancode, extended, vk, false, false);
            }
            if (!down) {
                printDown = false;
            }
        }
        if (key != Key::Unknown) {
            const bool repeat = down && (m.lParam & (1 << 30)) != 0;
            postKey(w, down, key, scancode, extended, vk, repeat, imeProcessed);
        }
        if (!down && (key == Key::LeftShift || key == Key::RightShift)) {
            fixShift(w);
        }
        return {}; // DefWindowProc 이 처리하게 둔다 (Alt+F4 · 시스템 메뉴)
    }
    Win32MessageResult onChar(Window& w, const Win32Message& m) {
        if (!textEnabled) {
            return {true, 0};
        }
        const WCHAR c = static_cast<WCHAR>(m.wParam);
        if (IS_HIGH_SURROGATE(c)) {
            highSurrogate = c;
            return {true, 0};
        }
        WCHAR buf[2];
        usize n = 0;
        if (IS_LOW_SURROGATE(c)) {
            if (highSurrogate == 0) {
                return {true, 0};
            }
            buf[n++] = highSurrogate;
            buf[n++] = c;
        } else {
            buf[n++] = c;
        }
        highSurrogate = 0;
        if (n == 1 && (c < 0x20 || c == 0x7F)) {
            return {true, 0}; // 제어 문자 (Backspace · Enter · Tab) 는 키 이벤트로 처리한다
        }
        sys->postText(EventType::TextInput, toUtf8(buf, n), w.id);
        return {true, 0};
    }

    // ------------------------------------------------------------------ 마우스
    Vec2 clientToLogical(Window& w, LONG x, LONG y) const noexcept {
        const f32 s = scaleOf(w.id);
        return {static_cast<f32>(x) / s, static_cast<f32>(y) / s};
    }
    void onMouseMove(Window& w, const Win32Message& m) {
        const Vec2 p = clientToLogical(w, GET_X_LPARAM(m.lParam), GET_Y_LPARAM(m.lParam));
        if (!w.inside) {
            w.inside = true;
            TRACKMOUSEEVENT t{sizeof(TRACKMOUSEEVENT), TME_LEAVE, static_cast<HWND>(m.hwnd), 0};
            TrackMouseEvent(&t);
            InputEvent e{};
            e.type = EventType::MouseEnter;
            e.window = w.id;
            e.payload.mouseMove.position = p;
            post(e);
        }
        const Vec2 d = w.hasLast ? p - w.last : Vec2{};
        if (w.hasLast && d.x == 0.f && d.y == 0.f) {
            return;
        }
        w.last = p;
        w.hasLast = true;
        post(makeMouseMove(p, d, 0, w.id));
    }
    void onButton(Window& w, const Win32Message& m, MouseButton b, bool down) {
        const Vec2 p = clientToLogical(w, GET_X_LPARAM(m.lParam), GET_Y_LPARAM(m.lParam));
        const u8 bit = static_cast<u8>(1u << static_cast<u32>(b));
        u8 count = 1;
        if (down) {
            if (opt.enableCursorCapture && captured == 0) {
                SetCapture(static_cast<HWND>(m.hwnd)); // 창 밖에서 떼도 Up 을 받는다
            }
            captured = static_cast<u8>(captured | bit);
            count = clicks.onPress(b, p, sys ? sys->now() : monotonicNow());
        } else {
            captured = static_cast<u8>(captured & ~bit);
            if (opt.enableCursorCapture && captured == 0 && GetCapture() == static_cast<HWND>(m.hwnd)) {
                ReleaseCapture();
            }
        }
        post(makeMouseButton(down, b, p, 0, count, w.id));
    }
    void releaseCapturedButtons(Window& w) {
        for (u32 i = 0; i < kMouseButtonCount; ++i) {
            if (captured & (1u << i)) {
                post(makeMouseButton(false, static_cast<MouseButton>(i), w.last, 0, 1, w.id));
            }
        }
        captured = 0;
    }
    void onWheel(Window& w, const Win32Message& m, bool horizontal) {
        POINT pt{GET_X_LPARAM(m.lParam), GET_Y_LPARAM(m.lParam)};
        ScreenToClient(static_cast<HWND>(m.hwnd), &pt);
        const f32 v = static_cast<f32>(GET_WHEEL_DELTA_WPARAM(m.wParam)) / static_cast<f32>(WHEEL_DELTA);
        const Vec2 d = horizontal ? Vec2{v, 0.f} : Vec2{0.f, v};
        post(makeWheel(d, clientToLogical(w, pt.x, pt.y), 0, w.id));
    }
    void onRawInput(const Win32Message& m) {
        alignas(8) BYTE buf[sizeof(RAWINPUT) + 16];
        UINT size = sizeof(buf);
        if (GetRawInputData(reinterpret_cast<HRAWINPUT>(m.lParam), RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) ==
            static_cast<UINT>(-1)) {
            return;
        }
        const RAWINPUT* ri = reinterpret_cast<const RAWINPUT*>(buf);
        if (ri->header.dwType == RIM_TYPEKEYBOARD && opt.rawKeyboardDeviceId) {
            // 다중 키보드 장치 ID 만 갱신한다 (키 이벤트는 WM_KEYDOWN/UP 단일 경로 → 중복 입력 없음)
            DeviceId dev = rawDevice(ri->header.hDevice);
            if (!dev.valid()) {
                dev = registerRaw(ri->header.hDevice, RIM_TYPEKEYBOARD);
            }
            lastRawKeyboardDevice = dev;
            return;
        }
        if (ri->header.dwType != RIM_TYPEMOUSE || !opt.rawMouse) {
            return;
        }
        const RAWMOUSE& rm = ri->data.mouse;
        LONG dx = rm.lLastX;
        LONG dy = rm.lLastY;
        if (rm.usFlags & MOUSE_MOVE_ABSOLUTE) {
            // 태블릿 · 원격 데스크톱: 절대 좌표 → 앞 값과의 차
            auto it = std::find_if(absoluteLast.begin(), absoluteLast.end(), [&](const auto& p) { return p.first == ri->header.hDevice; });
            if (it == absoluteLast.end()) {
                absoluteLast.push_back({ri->header.hDevice, {rm.lLastX, rm.lLastY}});
                return;
            }
            dx = rm.lLastX - it->second.first;
            dy = rm.lLastY - it->second.second;
            it->second = {rm.lLastX, rm.lLastY};
        }
        if (dx == 0 && dy == 0) {
            return;
        }
        DeviceId dev = rawDevice(ri->header.hDevice);
        if (!dev.valid()) {
            dev = registerRaw(ri->header.hDevice, RIM_TYPEMOUSE);
        }
        post(makeMouseRaw({static_cast<f32>(dx), static_cast<f32>(dy)}, 0, dev));
    }

    // ------------------------------------------------------------------ 터치 · 펜
    DeviceId pointerDevice(HANDLE h, bool pen) {
        for (const auto& [handle, id] : pointerDevices) {
            if (handle == h) {
                return id;
            }
        }
        if (!sys || !onInputThread()) {
            return {};
        }
        DeviceInfo info;
        info.backend = "win32.pointer";
        if (pen) {
            info.type = DeviceType::Pen;
            info.name = "Pen";
            info.capabilities = CapabilitySet{Capability::Pen, Capability::PenPressure, Capability::PenTilt, Capability::PenRotation,
                                              Capability::PenEraser, Capability::PenHover};
        } else {
            info.type = DeviceType::Touchscreen;
            info.name = "Touchscreen";
            info.capabilities = CapabilitySet{Capability::Touch, Capability::TouchPressure};
        }
        const DeviceId id = sys->connectDevice(std::move(info));
        pointerDevices.emplace_back(h, id);
        return id;
    }
    Win32MessageResult onPointer(Window& w, const Win32Message& m) {
        const UINT32 pid = GET_POINTERID_WPARAM(m.wParam);
        POINTER_INPUT_TYPE type = PT_POINTER;
        if (!GetPointerType(pid, &type)) {
            return {};
        }
        const HWND h = static_cast<HWND>(m.hwnd);
        const f32 s = scaleOf(w.id);
        auto toLogical = [&](POINT p) {
            ScreenToClient(h, &p);
            return Vec2{static_cast<f32>(p.x) / s, static_cast<f32>(p.y) / s};
        };
        if (type == PT_TOUCH) {
            POINTER_TOUCH_INFO ti{};
            if (!GetPointerTouchInfo(pid, &ti)) {
                return {};
            }
            EventType phase = EventType::TouchMove;
            if (m.message == WM_POINTERDOWN) {
                phase = EventType::TouchBegin;
            } else if (m.message == WM_POINTERUP) {
                phase = EventType::TouchEnd;
            } else if (m.message == WM_POINTERCAPTURECHANGED || (ti.pointerInfo.pointerFlags & POINTER_FLAG_CANCELED)) {
                phase = EventType::TouchCancel;
            } else if (m.message != WM_POINTERUPDATE || !(ti.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT)) {
                return {true, 0};
            }
            const f32 pressure = (ti.touchMask & TOUCH_MASK_PRESSURE) ? static_cast<f32>(ti.pressure) / 1024.f : 1.f;
            InputEvent e = makeTouch(phase, pid, toLogical(ti.pointerInfo.ptPixelLocation), 0, pressure, w.id,
                                     pointerDevice(ti.pointerInfo.sourceDevice, false));
            if (ti.touchMask & TOUCH_MASK_CONTACTAREA) {
                e.payload.touch.contactSize = {static_cast<f32>(ti.rcContact.right - ti.rcContact.left) / s,
                                               static_cast<f32>(ti.rcContact.bottom - ti.rcContact.top) / s};
            }
            post(e);
            return {true, 0};
        }
        if (type == PT_PEN) {
            POINTER_PEN_INFO pi{};
            if (!GetPointerPenInfo(pid, &pi)) {
                return {};
            }
            PenSample smp;
            smp.position = toLogical(pi.pointerInfo.ptPixelLocation);
            smp.pressure = (pi.penMask & PEN_MASK_PRESSURE) ? static_cast<f32>(pi.pressure) / 1024.f : 0.f;
            smp.tiltX = (pi.penMask & PEN_MASK_TILT_X) ? static_cast<f32>(pi.tiltX) : 0.f;
            smp.tiltY = (pi.penMask & PEN_MASK_TILT_Y) ? static_cast<f32>(pi.tiltY) : 0.f;
            smp.rotation = (pi.penMask & PEN_MASK_ROTATION) ? static_cast<f32>(pi.rotation) : 0.f;
            smp.eraser = (pi.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0;
            smp.buttons = (pi.penFlags & PEN_FLAG_BARREL) ? u8{1} : u8{0};
            EventType t = EventType::PenMove;
            switch (m.message) {
            case WM_POINTERENTER:
                t = EventType::PenEnter;
                break;
            case WM_POINTERLEAVE:
                t = EventType::PenLeave;
                break;
            case WM_POINTERDOWN:
                t = EventType::PenDown;
                break;
            case WM_POINTERUP:
                t = EventType::PenUp;
                break;
            case WM_POINTERCAPTURECHANGED:
                t = EventType::PenUp;
                break;
            default:
                break;
            }
            post(makePen(t, smp, 0, w.id, pointerDevice(pi.pointerInfo.sourceDevice, true)));
            return {true, 0};
        }
        return {}; // 마우스 · 터치패드 포인터는 일반 마우스 메시지로
    }

    // ------------------------------------------------------------------ GameInput 동적 탐지 · XInput 폴백
    void probeGameInput() {
        gameInputAvailable = false;
        if (!opt.enableGameInput) {
            return;
        }
        if (!gameInputDll) {
            gameInputDll = LoadLibraryExW(L"GameInput.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        if (gameInputDll) {
            if (GetProcAddress(gameInputDll, "GameInputCreate") != nullptr) {
                gameInputAvailable = true;
            } else {
                FreeLibrary(gameInputDll);
                gameInputDll = nullptr;
            }
        }
    }
    void unloadGameInput() {
        if (gameInputDll) {
            FreeLibrary(gameInputDll);
            gameInputDll = nullptr;
        }
        gameInputAvailable = false;
    }
    void updateDiagnostic() {
        diagnostic = "win32: raw_input=";
        diagnostic += opt.rawMouse ? "on" : "off";
        diagnostic += ", xinput=";
        diagnostic += xGetState ? "loaded" : "unavailable";
        diagnostic += ", gameinput=";
        if (!opt.enableGameInput) {
            diagnostic += "disabled";
        } else if (gameInputAvailable) {
            diagnostic += "dll_detected(xinput_active_for_dedup)";
        } else {
            diagnostic += "unavailable(fallback=xinput)";
        }
    }

    // ------------------------------------------------------------------ XInput
    void loadXInput() {
        if (!opt.xinput || xinput) {
            return;
        }
        for (const wchar_t* dll : {L"xinput1_4.dll", L"xinput9_1_0.dll"}) {
            xinput = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (xinput) {
                break;
            }
        }
        if (!xinput) {
            return;
        }
        xGetState = reinterpret_cast<PfnXInputGetState>(reinterpret_cast<void*>(GetProcAddress(xinput, "XInputGetState")));
        xSetState = reinterpret_cast<PfnXInputSetState>(reinterpret_cast<void*>(GetProcAddress(xinput, "XInputSetState")));
        xGetBattery = reinterpret_cast<PfnXInputGetBattery>(reinterpret_cast<void*>(GetProcAddress(xinput, "XInputGetBatteryInformation")));
        xGetCaps = reinterpret_cast<PfnXInputGetCaps>(reinterpret_cast<void*>(GetProcAddress(xinput, "XInputGetCapabilities")));
        if (!xGetState) {
            FreeLibrary(xinput);
            xinput = nullptr;
        }
    }
    void unloadXInput() {
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
            if (pads[i].connected && xSetState) {
                XINPUT_VIBRATION v{};
                xSetState(i, &v);
            }
        }
        if (xinput) {
            FreeLibrary(xinput);
        }
        xinput = nullptr;
        xGetState = nullptr;
        xSetState = nullptr;
        xGetBattery = nullptr;
        xGetCaps = nullptr;
    }
    void connectPad(DWORD i, Timestamp now) {
        Pad& p = pads[i];
        DeviceInfo info;
        info.type = DeviceType::Gamepad;
        info.name = "XInput Controller " + std::to_string(i + 1);
        info.persistentKey = "xinput:" + std::to_string(i);
        info.backend = "xinput";
        info.vendorId = 0x045E; // XInput 은 실제 VID 를 알려 주지 않는다 — Xbox 배치로 표시
        info.buttonCount = 14;
        info.axisCount = 6;
        p.rumble = false;
        if (xGetCaps) {
            XINPUT_CAPABILITIES caps{};
            if (xGetCaps(i, XINPUT_FLAG_GAMEPAD, &caps) == ERROR_SUCCESS) {
                p.rumble = caps.Vibration.wLeftMotorSpeed != 0 || caps.Vibration.wRightMotorSpeed != 0;
            }
        }
        info.capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug};
        if (p.rumble && xSetState) {
            info.capabilities.set(Capability::GamepadRumble);
        }
        if (xGetBattery) {
            info.capabilities.set(Capability::GamepadBattery);
        }
        p.device = sys->connectDevice(std::move(info), now);
        p.connected = true;
        p.packet = 0;
        p.last = {};
        p.nextBattery = 0;
        p.battery = {};
    }
    void disconnectPad(DWORD i, Timestamp now) {
        Pad& p = pads[i];
        if (p.device.valid()) {
            sys->disconnectDevice(p.device, now);
        }
        p = Pad{};
    }
    void pollPad(DWORD i, const XINPUT_STATE& st, Timestamp now) {
        Pad& p = pads[i];
        const u8 slot = sys->gamepadSlotOf(p.device);
        if (slot == 0xFF) {
            return; // 슬롯이 꽉 참 (8 개 넘음)
        }
        if (st.dwPacketNumber != p.packet || p.packet == 0) {
            const XINPUT_GAMEPAD& g = st.Gamepad;
            const WORD changed = static_cast<WORD>(g.wButtons ^ p.last.wButtons);
            for (const auto& [bit, button] : kXInputButtons) {
                if (changed & bit) {
                    post(makeGamepadButton((g.wButtons & bit) != 0, slot, button, now, p.device));
                }
            }
            auto axis = [&](GamepadAxis a, f32 nowV, f32 oldV) {
                if (nowV != oldV) {
                    post(makeGamepadAxis(slot, a, nowV, now, p.device));
                }
            };
            axis(GamepadAxis::LeftX, thumb(g.sThumbLX), thumb(p.last.sThumbLX));
            axis(GamepadAxis::LeftY, thumb(g.sThumbLY), thumb(p.last.sThumbLY));
            axis(GamepadAxis::RightX, thumb(g.sThumbRX), thumb(p.last.sThumbRX));
            axis(GamepadAxis::RightY, thumb(g.sThumbRY), thumb(p.last.sThumbRY));
            axis(GamepadAxis::LeftTrigger, static_cast<f32>(g.bLeftTrigger) / 255.f, static_cast<f32>(p.last.bLeftTrigger) / 255.f);
            axis(GamepadAxis::RightTrigger, static_cast<f32>(g.bRightTrigger) / 255.f, static_cast<f32>(p.last.bRightTrigger) / 255.f);
            p.last = g;
            p.packet = st.dwPacketNumber == 0 ? 1 : st.dwPacketNumber;
        }
        if (xGetBattery && now >= p.nextBattery) {
            p.nextBattery = now + static_cast<Timestamp>(seconds(5));
            XINPUT_BATTERY_INFORMATION bi{};
            if (xGetBattery(i, BATTERY_DEVTYPE_GAMEPAD, &bi) == ERROR_SUCCESS) {
                BatteryStatus b;
                if (bi.BatteryType == BATTERY_TYPE_WIRED) {
                    b.level = BatteryLevel::Wired;
                } else if (bi.BatteryType == BATTERY_TYPE_DISCONNECTED || bi.BatteryType == BATTERY_TYPE_UNKNOWN) {
                    b.level = BatteryLevel::Unknown;
                } else {
                    switch (bi.BatteryLevel) {
                    case BATTERY_LEVEL_EMPTY:
                        b.level = BatteryLevel::Empty;
                        break;
                    case BATTERY_LEVEL_LOW:
                        b.level = BatteryLevel::Low;
                        break;
                    case BATTERY_LEVEL_MEDIUM:
                        b.level = BatteryLevel::Medium;
                        break;
                    default:
                        b.level = BatteryLevel::Full;
                        break;
                    }
                }
                if (!(b == p.battery)) {
                    p.battery = b;
                    InputEvent e{};
                    e.type = EventType::GamepadBattery;
                    e.timestamp = now;
                    e.device = p.device;
                    e.payload.gamepadBattery.slot = slot;
                    e.payload.gamepadBattery.level = b.level;
                    e.payload.gamepadBattery.charging = b.charging;
                    post(e);
                }
            }
        }
    }
    void pollXInput(Timestamp now) {
        if (!xGetState || !sys) {
            return;
        }
        const bool scan = now >= nextScan;
        if (scan) {
            nextScan = now + static_cast<Timestamp>(milliseconds(opt.xinputScanIntervalMs));
        }
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
            if (!pads[i].connected && !scan) {
                continue;
            }
            XINPUT_STATE st{};
            if (xGetState(i, &st) != ERROR_SUCCESS) {
                if (pads[i].connected) {
                    disconnectPad(i, now);
                }
                continue;
            }
            if (!pads[i].connected) {
                connectPad(i, now);
            }
            pollPad(i, st, now);
        }
    }

    // ------------------------------------------------------------------ 메시지
    Win32MessageResult handle(const Win32Message& m) {
        Window* wp = find(static_cast<HWND>(m.hwnd));
        if (!wp || !sys) {
            return {};
        }
        Window& w = *wp;
        const HWND h = static_cast<HWND>(m.hwnd);
        switch (m.message) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            return onKey(w, m, true);
        case WM_KEYUP:
        case WM_SYSKEYUP:
            return onKey(w, m, false);
        case WM_CHAR:
            return onChar(w, m);
        case WM_UNICHAR:
            if (m.wParam == UNICODE_NOCHAR) {
                return {true, TRUE};
            }
            if (textEnabled && m.wParam >= 0x20 && m.wParam != 0x7F) {
                std::string u;
                axiontela::utf8::append(u, static_cast<char32_t>(m.wParam));
                sys->postText(EventType::TextInput, u, w.id);
            }
            return {true, 0};
        case WM_IME_SETCONTEXT:
            if (opt.imeInlineComposition && m.wParam) {
                const LPARAM lp = m.lParam & ~static_cast<LPARAM>(ISC_SHOWUICOMPOSITIONWINDOW);
                return {true, DefWindowProcW(h, m.message, m.wParam, lp)};
            }
            return {};
        case WM_IME_STARTCOMPOSITION:
            applyImePosition(w);
            if (!composing) {
                InputEvent e{};
                e.type = EventType::CompositionStart;
                e.window = w.id;
                e.payload.text.cursor = -1;
                post(e);
                composing = true;
                compHasText = false;
            }
            return opt.imeInlineComposition ? Win32MessageResult{true, 0} : Win32MessageResult{};
        case WM_IME_COMPOSITION: {
            if (HIMC imc = ImmGetContext(h)) {
                postComposition(w, imc, m.lParam);
                ImmReleaseContext(h, imc);
            }
            // 처리했으면 DefWindowProc 을 부르지 않는다 → WM_IME_CHAR · WM_CHAR 로 같은 글자가 한 번 더 오지 않는다
            return opt.imeInlineComposition ? Win32MessageResult{true, 0} : Win32MessageResult{};
        }
        case WM_IME_ENDCOMPOSITION:
            if (composing) {
                // 확정 없이 끝남 (Esc · 조합 글자를 모두 지움) = 취소
                InputEvent e{};
                e.type = EventType::CompositionCancel;
                e.window = w.id;
                e.payload.text.cursor = -1;
                post(e);
                composing = false;
                compHasText = false;
            }
            return opt.imeInlineComposition ? Win32MessageResult{true, 0} : Win32MessageResult{};
        case WM_IME_NOTIFY:
            if (m.wParam == IMN_OPENCANDIDATE || m.wParam == IMN_CHANGECANDIDATE) {
                applyImePosition(w);
            }
            return {};
        case WM_IME_CHAR:
            return {true, 0};
        case WM_MOUSEMOVE:
            onMouseMove(w, m);
            return {};
        case WM_MOUSELEAVE: {
            w.inside = false;
            w.hasLast = false;
            InputEvent e{};
            e.type = EventType::MouseLeave;
            e.window = w.id;
            e.payload.mouseMove.position = w.last;
            post(e);
            return {};
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            onButton(w, m, MouseButton::Left, true);
            return {};
        case WM_LBUTTONUP:
            onButton(w, m, MouseButton::Left, false);
            return {};
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            onButton(w, m, MouseButton::Right, true);
            return {};
        case WM_RBUTTONUP:
            onButton(w, m, MouseButton::Right, false);
            return {};
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
            onButton(w, m, MouseButton::Middle, true);
            return {};
        case WM_MBUTTONUP:
            onButton(w, m, MouseButton::Middle, false);
            return {};
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
            onButton(w, m, GET_XBUTTON_WPARAM(m.wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2, true);
            return {true, TRUE};
        case WM_XBUTTONUP:
            onButton(w, m, GET_XBUTTON_WPARAM(m.wParam) == XBUTTON1 ? MouseButton::X1 : MouseButton::X2, false);
            return {true, TRUE};
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(m.lParam) != h && captured != 0) {
                releaseCapturedButtons(w); // 다른 창이 캡처를 가져감 — 눌린 채 고정되지 않게
            }
            return {};
        case WM_MOUSEWHEEL:
            onWheel(w, m, false);
            return {true, 0};
        case WM_MOUSEHWHEEL:
            onWheel(w, m, true);
            return {true, 0};
        case WM_INPUT:
            onRawInput(m);
            return {}; // DefWindowProc 이 정리하게 둔다
        case WM_INPUT_DEVICE_CHANGE:
            if (m.wParam == GIDC_ARRIVAL) {
                RID_DEVICE_INFO info{};
                info.cbSize = sizeof(info);
                UINT sz = sizeof(info);
                if (GetRawInputDeviceInfoW(reinterpret_cast<HANDLE>(m.lParam), RIDI_DEVICEINFO, &info, &sz) != static_cast<UINT>(-1)) {
                    registerRaw(reinterpret_cast<HANDLE>(m.lParam), info.dwType);
                }
            } else if (m.wParam == GIDC_REMOVAL) {
                unregisterRaw(reinterpret_cast<HANDLE>(m.lParam));
            }
            return {};
        case WM_SETCURSOR:
            if (LOWORD(m.lParam) == HTCLIENT && (w.cursor == CursorMode::Hidden || w.cursor == CursorMode::Locked)) {
                SetCursor(nullptr);
                return {true, TRUE};
            }
            return {};
        case WM_SETFOCUS:
            w.focused = true;
            post(makeFocus(true, w.id, 0));
            if (textEnabled && (!textWindow.valid() || textWindow == w.id)) {
                applyImePosition(w);
            }
            applyCursor(w);
            return {};
        case WM_KILLFOCUS:
            if (composing) {
                completeComposition(h); // 조합 중 글자를 먼저 확정한다 (포커스 잃음으로 글자를 잃지 않게)
            }
            w.focused = false;
            ClipCursor(nullptr);
            if (captured != 0) {
                releaseCapturedButtons(w);
                ReleaseCapture();
            }
            post(makeFocus(false, w.id, 0));
            return {};
        case WM_ACTIVATE:
            if (LOWORD(m.wParam) == WA_INACTIVE) {
                ClipCursor(nullptr);
            } else {
                applyCursor(w);
            }
            return {};
        case WM_SIZE:
        case WM_MOVE:
        case WM_DPICHANGED: {
            RECT r{};
            GetClientRect(h, &r);
            POINT origin{0, 0};
            ClientToScreen(h, &origin);
            InputEvent e{};
            e.type = EventType::WindowResized;
            e.window = w.id;
            e.payload.resize.physicalSize = {static_cast<f32>(r.right - r.left), static_cast<f32>(r.bottom - r.top)};
            e.payload.resize.contentScale = static_cast<f32>(GetDpiForWindow(h)) / 96.f;
            e.payload.resize.screenOrigin = {static_cast<f32>(origin.x), static_cast<f32>(origin.y)};
            post(e);
            if (w.focused) {
                applyCursor(w);
            }
            return {};
        }
        case WM_POINTERDOWN:
        case WM_POINTERUP:
        case WM_POINTERUPDATE:
        case WM_POINTERENTER:
        case WM_POINTERLEAVE:
        case WM_POINTERCAPTURECHANGED:
            return opt.pointerInput ? onPointer(w, m) : Win32MessageResult{};
        default:
            return {};
        }
    }
};

namespace {
LRESULT CALLBACK subclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    (void)id;
    auto* impl = reinterpret_cast<Win32Backend::Impl*>(data);
    if (impl) {
        const Win32MessageResult r = impl->handle({hwnd, msg, wp, lp});
        if (r.handled) {
            return r.result;
        }
    }
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, subclassProc, id);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}
} // namespace

// ---------------------------------------------------------------------- Win32Backend

Win32Backend::Win32Backend(Win32BackendOptions options) : m_impl(std::make_unique<Impl>()) {
    m_impl->self = this;
    m_impl->opt = options;
    ClickTracker::Config cc;
    cc.maxInterval = milliseconds(static_cast<i64>(GetDoubleClickTime()));
    m_impl->clicks.setConfig(cc);
}

Win32Backend::~Win32Backend() {
    if (m_impl->sys) {
        Win32Backend::detach();
    }
}

CapabilitySet Win32Backend::capabilities() const noexcept {
    CapabilitySet c{Capability::Keyboard,      Capability::KeyboardLayout,     Capability::TextInput,
                    Capability::ImeComposition, Capability::ImeCandidateWindow, Capability::MouseAbsolute,
                    Capability::MouseHighResWheel, Capability::MouseHorizontalWheel, Capability::CursorHide,
                    Capability::CursorConfine, Capability::DeviceEnumeration};
    if (m_impl->opt.rawMouse) {
        c.set(Capability::MouseRaw).set(Capability::MultiMouse).set(Capability::CursorLock);
    }
    if (m_impl->opt.pointerInput) {
        c.set(Capability::Touch).set(Capability::TouchPressure).set(Capability::Pen).set(Capability::PenPressure);
        c.set(Capability::PenTilt).set(Capability::PenRotation).set(Capability::PenEraser).set(Capability::PenHover);
    }
    if (m_impl->xGetState) {
        c.set(Capability::Gamepad).set(Capability::GamepadHotPlug).set(Capability::GamepadRumble);
        if (m_impl->xGetBattery) {
            c.set(Capability::GamepadBattery);
        }
    }
    return c;
}

Status Win32Backend::attach(InputSystem& system) {
    (void)InputBackend::attach(system);
    m_impl->sys = &system;
    m_impl->thread = GetCurrentThreadId();
    m_impl->probeGameInput();
    m_impl->loadXInput();
    m_impl->updateDiagnostic();
    if (m_impl->opt.deviceNotifications || m_impl->opt.rawMouse || m_impl->opt.rawKeyboardDeviceId) {
        m_impl->enumerateRaw();
    }
    return {};
}

std::string_view Win32Backend::diagnosticMessage() const noexcept { return m_impl->diagnostic; }

bool Win32Backend::isGameInputAvailable() const noexcept { return m_impl->gameInputAvailable; }

void Win32Backend::detach() {
    Impl& d = *m_impl;
    for (Impl::Window& w : d.windows) {
        if (w.subclassed) {
            RemoveWindowSubclass(w.hwnd, subclassProc, reinterpret_cast<UINT_PTR>(this));
        }
    }
    ClipCursor(nullptr);
    d.unregisterRawInput();
    if (d.sys) {
        for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
            if (d.pads[i].connected) {
                d.disconnectPad(i, 0);
            }
        }
        for (const auto& [h, id] : d.rawDevices) {
            (void)h;
            d.sys->disconnectDevice(id);
        }
        for (const auto& [h, id] : d.pointerDevices) {
            (void)h;
            d.sys->disconnectDevice(id);
        }
    }
    d.rawDevices.clear();
    d.pointerDevices.clear();
    d.unloadXInput();
    d.unloadGameInput();
    d.lastRawKeyboardDevice = {};
    d.windows.clear();
    d.sys = nullptr;
    InputBackend::detach();
}

void Win32Backend::poll(Timestamp now) { m_impl->pollXInput(now); }

Status Win32Backend::registerWindow(WindowId id, const NativeWindow& native) {
    Impl& d = *m_impl;
    if (native.kind != NativeWindowKind::Win32 || native.handle == nullptr || !IsWindow(static_cast<HWND>(native.handle))) {
        return makeError(ErrorCode::InvalidArgument, "win32: NativeWindow must be a valid HWND (kind Win32)");
    }
    Impl::Window w;
    w.id = id;
    w.hwnd = static_cast<HWND>(native.handle);
    w.focused = GetFocus() == w.hwnd;
    if (d.opt.subclassWindows) {
        if (!SetWindowSubclass(w.hwnd, subclassProc, reinterpret_cast<UINT_PTR>(this), reinterpret_cast<DWORD_PTR>(m_impl.get()))) {
            return makeError(ErrorCode::SystemError, "win32: SetWindowSubclass failed");
        }
        w.subclassed = true;
    }
    d.windows.push_back(w);
    if (!d.rawTarget) {
        d.registerRawInput(w.hwnd);
    }
    if (!d.textEnabled) {
        d.setImeEnabled(w.hwnd, false);
    }
    // 창 크기 · 배율을 InputSystem 에 알린다
    RECT r{};
    GetClientRect(w.hwnd, &r);
    POINT origin{0, 0};
    ClientToScreen(w.hwnd, &origin);
    InputEvent e{};
    e.type = EventType::WindowResized;
    e.window = id;
    e.payload.resize.physicalSize = {static_cast<f32>(r.right - r.left), static_cast<f32>(r.bottom - r.top)};
    e.payload.resize.contentScale = static_cast<f32>(GetDpiForWindow(w.hwnd)) / 96.f;
    e.payload.resize.screenOrigin = {static_cast<f32>(origin.x), static_cast<f32>(origin.y)};
    d.post(e);
    if (w.focused) {
        d.post(makeFocus(true, id, 0));
    }
    return {};
}

void Win32Backend::unregisterWindow(WindowId id) {
    Impl& d = *m_impl;
    auto it = std::find_if(d.windows.begin(), d.windows.end(), [&](const Impl::Window& w) { return w.id == id; });
    if (it == d.windows.end()) {
        return;
    }
    if (it->subclassed && IsWindow(it->hwnd)) {
        RemoveWindowSubclass(it->hwnd, subclassProc, reinterpret_cast<UINT_PTR>(this));
    }
    if (it->focused) {
        ClipCursor(nullptr);
    }
    const HWND h = it->hwnd;
    d.windows.erase(it);
    if (d.rawTarget == h) {
        d.unregisterRawInput();
        if (!d.windows.empty()) {
            d.registerRawInput(d.windows.front().hwnd);
        }
    }
}

Status Win32Backend::setCursorMode(WindowId window, CursorMode mode) {
    Impl& d = *m_impl;
    Impl::Window* w = d.find(window);
    if (!w) {
        return makeError(ErrorCode::NotFound, "win32: window not registered");
    }
    if (mode == CursorMode::Locked && !d.opt.rawMouse) {
        return makeError(ErrorCode::Unsupported, "win32: Locked cursor needs Raw Input (rawMouse)");
    }
    w->cursor = mode;
    d.applyCursor(*w);
    if (w->inside) {
        POINT p{};
        GetCursorPos(&p);
        SetCursorPos(p.x, p.y); // WM_SETCURSOR 를 다시 받아 숨김/보임을 바로 반영
    }
    return {};
}

Status Win32Backend::setTextInputEnabled(WindowId window, bool enabled) {
    Impl& d = *m_impl;
    d.textEnabled = enabled;
    d.textWindow = window;
    for (Impl::Window& w : d.windows) {
        if (!window.valid() || w.id == window) {
            d.setImeEnabled(w.hwnd, enabled);
        } else if (enabled) {
            d.setImeEnabled(w.hwnd, false);
        }
    }
    if (!enabled) {
        d.composing = false;
        d.compHasText = false;
        d.hasTextRect = false;
    }
    return {};
}

Status Win32Backend::setTextInputRect(WindowId window, Rect rect) {
    Impl& d = *m_impl;
    d.textRect = rect;
    d.hasTextRect = true;
    if (Impl::Window* w = d.find(window)) {
        d.applyImePosition(*w);
    }
    return {};
}

const KeyboardLayout* Win32Backend::keyboardLayout() const noexcept { return &m_impl->layout; }

CapabilitySet Win32Backend::hapticCapabilities(u8 slot) const noexcept {
    const Impl& d = *m_impl;
    if (!d.sys || !d.xSetState) {
        return {};
    }
    for (const Impl::Pad& p : d.pads) {
        if (p.connected && p.rumble && d.sys->gamepadSlotOf(p.device) == slot) {
            return CapabilitySet{Capability::GamepadRumble};
        }
    }
    return {};
}

Status Win32Backend::setMotors(u8 slot, const HapticEffect& effect) {
    Impl& d = *m_impl;
    if (!d.sys || !d.xSetState) {
        return makeError(ErrorCode::Unsupported, "win32: XInput not available");
    }
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        const Impl::Pad& p = d.pads[i];
        if (p.connected && d.sys->gamepadSlotOf(p.device) == slot) {
            if (!p.rumble) {
                return makeError(ErrorCode::Unsupported, "win32: controller has no rumble motors");
            }
            XINPUT_VIBRATION v{};
            v.wLeftMotorSpeed = static_cast<WORD>(std::clamp(effect.lowFrequency, 0.f, 1.f) * 65535.f);
            v.wRightMotorSpeed = static_cast<WORD>(std::clamp(effect.highFrequency, 0.f, 1.f) * 65535.f);
            if (d.xSetState(i, &v) != ERROR_SUCCESS) {
                return makeError(ErrorCode::IoError, "win32: XInputSetState failed");
            }
            return {};
        }
    }
    return makeError(ErrorCode::NotFound, "win32: no XInput controller in this slot");
}

Win32MessageResult Win32Backend::handleMessage(const Win32Message& m) { return m_impl->handle(m); }

} // namespace afferoryta
