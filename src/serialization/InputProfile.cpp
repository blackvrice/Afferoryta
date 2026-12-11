#include <afferoryta/serialization/InputProfile.hpp>

#include <charconv>

#include <axiontela/io/FileIo.hpp>

#include "binding/TextUtil.hpp"

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

std::string_view deviceGroupName(DeviceGroup g) noexcept {
    switch (g) {
    case DeviceGroup::None:
        return "None";
    case DeviceGroup::KeyboardMouse:
        return "KeyboardMouse";
    case DeviceGroup::Gamepad:
        return "Gamepad";
    case DeviceGroup::Mixed:
        return "Mixed";
    }
    return "None";
}

DeviceGroup parseDeviceGroup(std::string_view s) noexcept {
    if (s == "KeyboardMouse") {
        return DeviceGroup::KeyboardMouse;
    }
    if (s == "Gamepad") {
        return DeviceGroup::Gamepad;
    }
    if (s == "Mixed") {
        return DeviceGroup::Mixed;
    }
    return DeviceGroup::None;
}

const std::string* InputProfile::setting(std::string_view key) const noexcept {
    for (const auto& kv : settings) {
        if (kv.first == key) {
            return &kv.second;
        }
    }
    return nullptr;
}

void InputProfile::setSetting(std::string_view key, std::string value) {
    for (auto& kv : settings) {
        if (kv.first == key) {
            kv.second = std::move(value);
            return;
        }
    }
    settings.emplace_back(std::string(key), std::move(value));
}

std::string writeProfile(const InputProfile& p) {
    std::string out = "afferoryta-profile 1\n";
    if (!p.name.empty()) {
        out += "name = " + p.name + "\n";
    }
    if (p.device != DeviceGroup::None) {
        out += "device = ";
        out += deviceGroupName(p.device);
        out += "\n";
    }
    for (const auto& kv : p.settings) {
        out += "set " + kv.first + " = " + kv.second + "\n";
    }
    for (const ProfileSection& s : p.sections) {
        out += "\n[" + s.map + "]\n";
        for (const ProfileAction& a : s.actions) {
            out += a.action + " =";
            for (usize i = 0; i < a.bindings.size(); ++i) {
                out += i == 0 ? " " : " ; ";
                out += bindingName(a.bindings[i]);
            }
            out += "\n";
        }
    }
    return out;
}

Result<InputProfile> parseProfile(std::string_view text, std::vector<std::string>* warnings) {
    InputProfile p;
    ProfileSection* section = nullptr;
    bool header = false;
    usize lineNo = 0;
    auto warn = [&](std::string msg) {
        if (warnings) {
            warnings->push_back("line " + std::to_string(lineNo) + ": " + std::move(msg));
        }
    };
    usize pos = 0;
    if (text.starts_with("\xEF\xBB\xBF")) {
        pos = 3;
    }
    while (pos <= text.size()) {
        usize eol = text.find('\n', pos);
        if (eol == std::string_view::npos) {
            eol = text.size();
        }
        std::string_view line = detail::trim(text.substr(pos, eol - pos));
        pos = eol + 1;
        ++lineNo;
        if (line.empty() || line.front() == '#') {
            if (eol == text.size()) {
                break;
            }
            continue;
        }
        if (!header) {
            if (!line.starts_with("afferoryta-profile")) {
                return makeError(ErrorCode::ParseError, "profile: missing 'afferoryta-profile' header");
            }
            u32 version = 0;
            const std::string_view num = detail::trim(line.substr(18));
            std::from_chars(num.data(), num.data() + num.size(), version);
            if (version == 0 || version > kProfileFormat) {
                return makeError(ErrorCode::VersionMismatch, "profile: unsupported format version");
            }
            header = true;
            continue;
        }
        if (line.front() == '[') {
            if (line.back() != ']') {
                warn("bad section header");
                continue;
            }
            p.sections.push_back({std::string(detail::trim(line.substr(1, line.size() - 2))), {}});
            section = &p.sections.back();
            continue;
        }
        const usize eq = line.find('=');
        if (eq == std::string_view::npos) {
            warn("expected 'key = value'");
            continue;
        }
        std::string_view key = detail::trim(line.substr(0, eq));
        const std::string_view value = detail::trim(line.substr(eq + 1));
        if (!section) {
            if (key == "name") {
                p.name = std::string(value);
            } else if (key == "device") {
                p.device = parseDeviceGroup(value);
            } else if (key.starts_with("set ")) {
                p.setSetting(detail::trim(key.substr(4)), std::string(value));
            } else {
                warn("unknown key '" + std::string(key) + "'");
            }
            continue;
        }
        ProfileAction a;
        a.action = std::string(key);
        if (!value.empty()) {
            for (std::string_view part : detail::splitTop(value, ';')) {
                part = detail::trim(part);
                if (part.empty()) {
                    continue;
                }
                auto b = parseBinding(part);
                if (!b) {
                    warn("bad binding '" + std::string(part) + "' for " + a.action);
                    continue;
                }
                a.bindings.push_back(*b);
            }
        }
        section->actions.push_back(std::move(a));
        if (eol == text.size()) {
            break;
        }
    }
    if (!header) {
        return makeError(ErrorCode::ParseError, "profile: empty");
    }
    return p;
}

InputProfile captureProfile(std::string name, std::span<const ActionMap* const> maps, bool onlyModified) {
    InputProfile p;
    p.name = std::move(name);
    for (const ActionMap* m : maps) {
        if (!m) {
            continue;
        }
        ProfileSection s;
        s.map = m->name();
        if (onlyModified) {
            for (ActionId id : m->modifiedActions()) {
                s.actions.push_back({m->action(id).name, m->action(id).bindings});
            }
        } else {
            for (const ActionDefinition& d : m->actions()) {
                s.actions.push_back({d.name, d.bindings});
            }
        }
        if (!s.actions.empty()) {
            p.sections.push_back(std::move(s));
        }
    }
    return p;
}

ProfileApplyReport applyProfile(const InputProfile& p, std::span<ActionMap* const> maps) {
    ProfileApplyReport r;
    for (const ProfileSection& s : p.sections) {
        ActionMap* target = nullptr;
        for (ActionMap* m : maps) {
            if (m && m->name() == s.map) {
                target = m;
                break;
            }
        }
        if (!target) {
            r.warnings.push_back("unknown action map '" + s.map + "'");
            continue;
        }
        for (const ProfileAction& a : s.actions) {
            const ActionId id = target->find(a.action);
            if (!id.valid()) {
                r.warnings.push_back("unknown action '" + s.map + "." + a.action + "'");
                continue;
            }
            if (auto st = target->setBindings(id, a.bindings); !st) {
                r.warnings.push_back("cannot apply '" + a.action + "': " + std::string(st.error().message));
                continue;
            }
            ++r.applied;
        }
    }
    return r;
}

Status saveProfile(const std::filesystem::path& path, const InputProfile& p) {
    const std::string text = writeProfile(p);
    auto st = axiontela::io::writeFileAtomic(path, text);
    if (!st) {
        return std::unexpected(st.error());
    }
    return {};
}

Result<InputProfile> loadProfile(const std::filesystem::path& path, std::vector<std::string>* warnings) {
    auto data = axiontela::io::readFile(path);
    if (!data) {
        return std::unexpected(data.error());
    }
    return parseProfile(*data, warnings);
}

} // namespace afferoryta
