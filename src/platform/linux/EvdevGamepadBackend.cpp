// Linux evdev 게임패드 백엔드 (사용자 권한으로 열 수 있는 /dev/input/event* 장치만 사용 — root 권한 불필요).
// libudev 가 링크되면 실시간 핫플러그를, 없으면 주기적 /dev/input 스캔으로 핫플러그를 지원한다.
#include <afferoryta/platform/LinuxBackend.hpp>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#if defined(AFFERORYTA_HAVE_UDEV)
#include <libudev.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include <afferoryta/input/InputSystem.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

constexpr usize kBitsPerLong = sizeof(unsigned long) * 8;
constexpr bool testBit(const unsigned long* bits, usize bit) noexcept {
    return (bits[bit / kBitsPerLong] & (1UL << (bit % kBitsPerLong))) != 0;
}

GamepadButton mapEvdevButton(u16 code) noexcept {
    switch (code) {
    case BTN_SOUTH:
        return GamepadButton::South;
    case BTN_EAST:
        return GamepadButton::East;
    case BTN_WEST:
        return GamepadButton::West;
    case BTN_NORTH:
        return GamepadButton::North;
    case BTN_TL:
        return GamepadButton::LeftShoulder;
    case BTN_TR:
        return GamepadButton::RightShoulder;
    case BTN_SELECT:
        return GamepadButton::Back;
    case BTN_START:
        return GamepadButton::Start;
    case BTN_MODE:
        return GamepadButton::Guide;
    case BTN_THUMBL:
        return GamepadButton::LeftStick;
    case BTN_THUMBR:
        return GamepadButton::RightStick;
    case BTN_DPAD_UP:
        return GamepadButton::DpadUp;
    case BTN_DPAD_DOWN:
        return GamepadButton::DpadDown;
    case BTN_DPAD_LEFT:
        return GamepadButton::DpadLeft;
    case BTN_DPAD_RIGHT:
        return GamepadButton::DpadRight;
    default:
        return GamepadButton::Count;
    }
}

bool mapEvdevAxis(u16 code, GamepadAxis& outAxis, bool& outTrigger) noexcept {
    outTrigger = false;
    switch (code) {
    case ABS_X:
        outAxis = GamepadAxis::LeftX;
        return true;
    case ABS_Y:
        outAxis = GamepadAxis::LeftY;
        return true;
    case ABS_RX:
        outAxis = GamepadAxis::RightX;
        return true;
    case ABS_RY:
        outAxis = GamepadAxis::RightY;
        return true;
    case ABS_Z:
    case ABS_BRAKE:
        outAxis = GamepadAxis::LeftTrigger;
        outTrigger = true;
        return true;
    case ABS_RZ:
    case ABS_GAS:
        outAxis = GamepadAxis::RightTrigger;
        outTrigger = true;
        return true;
    default:
        return false;
    }
}

f32 normalizeAbs(i32 value, const input_absinfo& info, bool trigger) noexcept {
    const f32 lo = static_cast<f32>(info.minimum);
    const f32 hi = static_cast<f32>(info.maximum);
    if (hi <= lo) {
        return 0.f;
    }
    const f32 t = std::clamp((static_cast<f32>(value) - lo) / (hi - lo), 0.f, 1.f);
    return trigger ? t : (t * 2.f - 1.f);
}

bool isGamepadDevice(int fd) noexcept {
    unsigned long evBits[(EV_MAX / kBitsPerLong) + 1]{};
    unsigned long keyBits[(KEY_MAX / kBitsPerLong) + 1]{};
    unsigned long absBits[(ABS_MAX / kBitsPerLong) + 1]{};
    if (ioctl(fd, EVIOCGBIT(0, sizeof(evBits)), evBits) < 0) {
        return false;
    }
    if (!testBit(evBits, EV_KEY) || !testBit(evBits, EV_ABS)) {
        return false;
    }
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keyBits)), keyBits) < 0) {
        return false;
    }
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(absBits)), absBits) < 0) {
        return false;
    }
    const bool hasPadBtn = testBit(keyBits, BTN_GAMEPAD) || testBit(keyBits, BTN_SOUTH) || testBit(keyBits, BTN_JOYSTICK);
    const bool hasStick = testBit(absBits, ABS_X) && testBit(absBits, ABS_Y);
    return hasPadBtn && hasStick;
}

} // namespace

struct EvdevGamepadBackend::Impl {
    struct Pad {
        int fd = -1;
        bool writable = false;
        bool rumble = false;
        int ffEffectId = -1;
        std::string path;
        DeviceId device;
        std::array<input_absinfo, ABS_CNT> absInfo{};
        std::array<bool, ABS_CNT> hasAbs{};
        i32 hatX = 0;
        i32 hatY = 0;
    };

    EvdevGamepadOptions opt;
    InputSystem* sys = nullptr;
    std::vector<Pad> pads;
    Timestamp nextScan = 0;
    BackendPermissionState permState = BackendPermissionState::NotRequired;
    std::string diagnostic = "evdev: ready (non-root user-accessible /dev/input/event* only)";
#if defined(AFFERORYTA_HAVE_UDEV)
    struct udev* udevCtx = nullptr;
    struct udev_monitor* udevMon = nullptr;
    int udevFd = -1;
#endif

    bool isOpened(std::string_view path) const noexcept {
        for (const Pad& p : pads) {
            if (p.path == path) {
                return true;
            }
        }
        return false;
    }

    void closePad(Pad& p) {
        if (p.fd >= 0) {
            if (p.ffEffectId >= 0) {
                ioctl(p.fd, EVIOCRMFF, p.ffEffectId);
                p.ffEffectId = -1;
            }
            close(p.fd);
            p.fd = -1;
        }
        if (sys && p.device.valid()) {
            sys->disconnectDevice(p.device);
            p.device = {};
        }
    }

    void tryOpen(const std::string& path, Timestamp now) {
        if (!sys || isOpened(path)) {
            return;
        }
        bool writable = false;
        int fd = -1;
        if (opt.enableRumble) {
            fd = open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0) {
                writable = true;
            }
        }
        if (fd < 0) {
            fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) {
                if (errno == EACCES || errno == EPERM) {
                    permState = BackendPermissionState::Restricted;
                }
                return;
            }
        }
        if (!isGamepadDevice(fd)) {
            close(fd);
            return;
        }

        Pad pad;
        pad.fd = fd;
        pad.writable = writable;
        pad.path = path;

        char nameBuf[256] = "Linux Gamepad";
        if (ioctl(fd, EVIOCGNAME(sizeof(nameBuf) - 1), nameBuf) < 0) {
            std::strncpy(nameBuf, "Linux Gamepad", sizeof(nameBuf) - 1);
        }
        nameBuf[sizeof(nameBuf) - 1] = '\0';

        input_id id{};
        ioctl(fd, EVIOCGID, &id);

        char uniqBuf[128]{};
        std::string persistent = path;
        if (ioctl(fd, EVIOCGUNIQ(sizeof(uniqBuf) - 1), uniqBuf) > 0 && uniqBuf[0] != '\0') {
            persistent = std::string("evdev:") + uniqBuf;
        } else {
            char keyBuf[96];
            std::snprintf(keyBuf, sizeof(keyBuf), "evdev:%04x:%04x:%s", id.vendor, id.product, path.c_str());
            persistent = keyBuf;
        }

        unsigned long ffBits[(FF_MAX / kBitsPerLong) + 1]{};
        if (writable && ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ffBits)), ffBits) >= 0) {
            pad.rumble = testBit(ffBits, FF_RUMBLE);
        }

        for (u16 code : {static_cast<u16>(ABS_X), static_cast<u16>(ABS_Y), static_cast<u16>(ABS_RX),
                         static_cast<u16>(ABS_RY), static_cast<u16>(ABS_Z), static_cast<u16>(ABS_RZ),
                         static_cast<u16>(ABS_BRAKE), static_cast<u16>(ABS_GAS), static_cast<u16>(ABS_HAT0X),
                         static_cast<u16>(ABS_HAT0Y)}) {
            if (ioctl(fd, EVIOCGABS(code), &pad.absInfo[code]) >= 0) {
                pad.hasAbs[code] = true;
            }
        }

        DeviceInfo info;
        info.type = DeviceType::Gamepad;
        info.name = nameBuf;
        info.persistentKey = persistent;
        info.backend = "linux.evdev";
        info.vendorId = id.vendor;
        info.productId = id.product;
        info.capabilities = CapabilitySet{Capability::Gamepad, Capability::GamepadHotPlug, Capability::DeviceEnumeration};
        if (pad.rumble) {
            info.capabilities.set(Capability::GamepadRumble);
        }
        pad.device = sys->connectDevice(std::move(info), now);
        pads.push_back(std::move(pad));
    }

    void scanDirectory(Timestamp now) {
        DIR* dir = opendir("/dev/input");
        if (!dir) {
            return;
        }
        while (dirent* ent = readdir(dir)) {
            if (std::strncmp(ent->d_name, "event", 5) == 0) {
                tryOpen(std::string("/dev/input/") + ent->d_name, now);
            }
        }
        closedir(dir);
    }

    void initUdev() {
#if defined(AFFERORYTA_HAVE_UDEV)
        if (!opt.enableHotplug) {
            return;
        }
        udevCtx = udev_new();
        if (!udevCtx) {
            return;
        }
        udevMon = udev_monitor_new_from_netlink(udevCtx, "udev");
        if (!udevMon) {
            return;
        }
        udev_monitor_filter_add_match_subsystem_devtype(udevMon, "input", nullptr);
        udev_monitor_enable_receiving(udevMon);
        udevFd = udev_monitor_get_fd(udevMon);
        if (udevFd >= 0) {
            const int flags = fcntl(udevFd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(udevFd, F_SETFL, flags | O_NONBLOCK);
            }
            diagnostic = "evdev: active with libudev hotplug (user permissions)";
        }
#endif
    }

    void shutdownUdev() {
#if defined(AFFERORYTA_HAVE_UDEV)
        if (udevMon) {
            udev_monitor_unref(udevMon);
            udevMon = nullptr;
        }
        if (udevCtx) {
            udev_unref(udevCtx);
            udevCtx = nullptr;
        }
        udevFd = -1;
#endif
    }

    void pollUdev(Timestamp now) {
#if defined(AFFERORYTA_HAVE_UDEV)
        if (!udevMon) {
            return;
        }
        while (struct udev_device* dev = udev_monitor_receive_device(udevMon)) {
            const char* action = udev_device_get_action(dev);
            const char* node = udev_device_get_devnode(dev);
            if (action && node && std::strstr(node, "/dev/input/event") != nullptr) {
                if (std::strcmp(action, "add") == 0) {
                    tryOpen(node, now);
                } else if (std::strcmp(action, "remove") == 0) {
                    for (auto it = pads.begin(); it != pads.end(); ++it) {
                        if (it->path == node) {
                            closePad(*it);
                            pads.erase(it);
                            break;
                        }
                    }
                }
            }
            udev_device_unref(dev);
        }
#else
        (void)now;
#endif
    }

    void pollPads(Timestamp now) {
        if (!sys) {
            return;
        }
        for (usize i = 0; i < pads.size();) {
            Pad& pad = pads[i];
            const u8 slot = sys->gamepadSlotOf(pad.device);
            bool disconnected = false;
            input_event ev{};
            while (true) {
                const ssize_t n = read(pad.fd, &ev, sizeof(ev));
                if (n == static_cast<ssize_t>(sizeof(ev))) {
                    if (slot == 0xFF) {
                        continue;
                    }
                    if (ev.type == EV_KEY) {
                        const GamepadButton btn = mapEvdevButton(ev.code);
                        if (btn != GamepadButton::Count && (ev.value == 0 || ev.value == 1)) {
                            sys->post(makeGamepadButton(ev.value != 0, slot, btn, now, pad.device));
                        }
                    } else if (ev.type == EV_ABS) {
                        if (ev.code == ABS_HAT0X) {
                            if (pad.hatX != ev.value) {
                                if (pad.hatX < 0) sys->post(makeGamepadButton(false, slot, GamepadButton::DpadLeft, now, pad.device));
                                if (pad.hatX > 0) sys->post(makeGamepadButton(false, slot, GamepadButton::DpadRight, now, pad.device));
                                if (ev.value < 0) sys->post(makeGamepadButton(true, slot, GamepadButton::DpadLeft, now, pad.device));
                                if (ev.value > 0) sys->post(makeGamepadButton(true, slot, GamepadButton::DpadRight, now, pad.device));
                                pad.hatX = ev.value;
                            }
                        } else if (ev.code == ABS_HAT0Y) {
                            if (pad.hatY != ev.value) {
                                if (pad.hatY < 0) sys->post(makeGamepadButton(false, slot, GamepadButton::DpadUp, now, pad.device));
                                if (pad.hatY > 0) sys->post(makeGamepadButton(false, slot, GamepadButton::DpadDown, now, pad.device));
                                if (ev.value < 0) sys->post(makeGamepadButton(true, slot, GamepadButton::DpadUp, now, pad.device));
                                if (ev.value > 0) sys->post(makeGamepadButton(true, slot, GamepadButton::DpadDown, now, pad.device));
                                pad.hatY = ev.value;
                            }
                        } else {
                            GamepadAxis axis{};
                            bool trig = false;
                            if (mapEvdevAxis(ev.code, axis, trig) && ev.code < ABS_CNT && pad.hasAbs[ev.code]) {
                                const f32 norm = normalizeAbs(ev.value, pad.absInfo[ev.code], trig);
                                sys->post(makeGamepadAxis(slot, axis, norm, now, pad.device));
                            }
                        }
                    }
                } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    break;
                } else {
                    disconnected = true;
                    break;
                }
            }
            if (disconnected) {
                closePad(pad);
                pads.erase(pads.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
    }
};

EvdevGamepadBackend::EvdevGamepadBackend(EvdevGamepadOptions options) : m_impl(std::make_unique<Impl>()) {
    m_impl->opt = options;
}

EvdevGamepadBackend::~EvdevGamepadBackend() {
    if (m_impl && m_impl->sys) {
        detach();
    }
}

CapabilitySet EvdevGamepadBackend::capabilities() const noexcept {
    CapabilitySet c{Capability::Gamepad, Capability::GamepadHotPlug, Capability::DeviceEnumeration};
    if (m_impl->opt.enableRumble) {
        c.set(Capability::GamepadRumble);
    }
    return c;
}

bool EvdevGamepadBackend::isNativeBackend() const noexcept { return true; }
BackendPermissionState EvdevGamepadBackend::permissionState() const noexcept { return m_impl->permState; }
std::string_view EvdevGamepadBackend::diagnosticMessage() const noexcept { return m_impl->diagnostic; }

Status EvdevGamepadBackend::attach(InputSystem& system) {
    (void)InputBackend::attach(system);
    m_impl->sys = &system;
    m_impl->initUdev();
    const Timestamp t = system.now();
    m_impl->scanDirectory(t);
    m_impl->nextScan = t + static_cast<Timestamp>(milliseconds(m_impl->opt.rescanIntervalMs));
    return {};
}

void EvdevGamepadBackend::detach() {
    for (Impl::Pad& p : m_impl->pads) {
        m_impl->closePad(p);
    }
    m_impl->pads.clear();
    m_impl->shutdownUdev();
    m_impl->sys = nullptr;
    InputBackend::detach();
}

void EvdevGamepadBackend::poll(Timestamp now) {
    if (!m_impl->sys) {
        return;
    }
    m_impl->pollUdev(now);
#if !defined(AFFERORYTA_HAVE_UDEV)
    if (m_impl->opt.enableHotplug && now >= m_impl->nextScan) {
        m_impl->scanDirectory(now);
        m_impl->nextScan = now + static_cast<Timestamp>(milliseconds(m_impl->opt.rescanIntervalMs));
    }
#endif
    m_impl->pollPads(now);
}

CapabilitySet EvdevGamepadBackend::hapticCapabilities(u8 slot) const noexcept {
    if (!m_impl->sys) {
        return {};
    }
    for (const Impl::Pad& p : m_impl->pads) {
        if (p.rumble && m_impl->sys->gamepadSlotOf(p.device) == slot) {
            return CapabilitySet{Capability::GamepadRumble};
        }
    }
    return {};
}

Status EvdevGamepadBackend::setMotors(u8 slot, const HapticEffect& effect) {
    if (!m_impl->sys) {
        return makeError(ErrorCode::Unsupported, "evdev: backend not attached");
    }
    for (Impl::Pad& p : m_impl->pads) {
        if (m_impl->sys->gamepadSlotOf(p.device) == slot) {
            if (!p.rumble || !p.writable) {
                return makeError(ErrorCode::Unsupported, "evdev: device does not support rumble or lacks write permission");
            }
            ff_effect ff{};
            ff.type = FF_RUMBLE;
            ff.id = static_cast<__s16>(p.ffEffectId);
            ff.u.rumble.strong_magnitude = static_cast<__u16>(std::clamp(effect.lowFrequency, 0.f, 1.f) * 65535.f);
            ff.u.rumble.weak_magnitude = static_cast<__u16>(std::clamp(effect.highFrequency, 0.f, 1.f) * 65535.f);
            ff.replay.length = static_cast<__u16>(std::clamp<i64>(effect.duration / 1'000'000, 0, 65535));
            ff.replay.delay = 0;
            if (ioctl(p.fd, EVIOCSFF, &ff) < 0) {
                return makeError(ErrorCode::IoError, "evdev: EVIOCSFF failed");
            }
            p.ffEffectId = ff.id;
            input_event play{};
            play.type = EV_FF;
            play.code = static_cast<__u16>(ff.id);
            play.value = (ff.u.rumble.strong_magnitude > 0 || ff.u.rumble.weak_magnitude > 0) ? 1 : 0;
            if (write(p.fd, &play, sizeof(play)) != static_cast<ssize_t>(sizeof(play))) {
                return makeError(ErrorCode::IoError, "evdev: write FF_RUMBLE failed");
            }
            return {};
        }
    }
    return makeError(ErrorCode::NotFound, "evdev: no gamepad in slot");
}

} // namespace afferoryta
