#include <afferoryta/integrations/serivexa/JsonProfile.hpp>

#include <serivexa/json/JsonReader.hpp>
#include <serivexa/json/JsonWriter.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

namespace sv = serivexa;

namespace {
Error toError(const sv::SerializationError& e) { return e.toAxiontelaError(); }
} // namespace

Result<std::string> profileToJson(const InputProfile& p, bool pretty) {
    sv::Value root = sv::Value::object();
    sv::Object& o = *root.getObject();
    (void)o.insert("format", sv::Value("afferoryta-profile"));
    (void)o.insert("version", sv::Value(static_cast<i64>(kProfileFormat)));
    (void)o.insert("name", sv::Value(p.name));
    if (p.device != DeviceGroup::None) {
        (void)o.insert("device", sv::Value(deviceGroupName(p.device)));
    }
    sv::Value settings = sv::Value::object();
    for (const auto& [k, v] : p.settings) {
        (void)settings.getObject()->insert(k, sv::Value(v));
    }
    (void)o.insert("settings", std::move(settings));
    sv::Value maps = sv::Value::object();
    for (const ProfileSection& s : p.sections) {
        sv::Value actions = sv::Value::object();
        for (const ProfileAction& a : s.actions) {
            sv::Array list;
            for (const Binding& b : a.bindings) {
                list.emplace_back(bindingName(b));
            }
            (void)actions.getObject()->insert(a.action, sv::Value(std::move(list)));
        }
        (void)maps.getObject()->insert(s.map, std::move(actions));
    }
    (void)o.insert("maps", std::move(maps));

    sv::json::WriteOptions wo;
    wo.indent = pretty ? 2 : -1;
    auto text = sv::json::write(root, wo);
    if (!text) {
        return std::unexpected(toError(text.error()));
    }
    return std::move(*text);
}

Result<InputProfile> profileFromJson(std::string_view json, std::vector<std::string>* warnings) {
    auto parsed = sv::json::parse(json);
    if (!parsed) {
        return std::unexpected(toError(parsed.error()));
    }
    const sv::Value& root = *parsed;
    if (!root.isObject()) {
        return makeError(ErrorCode::ParseError, "profile json: root must be an object");
    }
    const sv::Value* fmt = root.find("format");
    if (!fmt || !fmt->getString() || *fmt->getString() != "afferoryta-profile") {
        return makeError(ErrorCode::ParseError, "profile json: \"format\" must be \"afferoryta-profile\"");
    }
    const sv::Value* ver = root.find("version");
    const auto version = ver ? ver->asInt() : sv::SerializationResult<i64>(std::unexpected(sv::SerializationError{}));
    if (!version || *version < 1 || *version > static_cast<i64>(kProfileFormat)) {
        return makeError(ErrorCode::VersionMismatch, "profile json: unsupported version");
    }
    auto warn = [&](std::string m) {
        if (warnings) {
            warnings->push_back(std::move(m));
        }
    };
    InputProfile p;
    if (const sv::Value* n = root.find("name"); n && n->getString()) {
        p.name = *n->getString();
    }
    if (const sv::Value* d = root.find("device"); d && d->getString()) {
        p.device = parseDeviceGroup(*d->getString());
    }
    if (const sv::Value* s = root.find("settings"); s && s->getObject()) {
        for (const auto& [k, v] : *s->getObject()) {
            if (v.getString()) {
                p.setSetting(k, *v.getString());
            } else {
                warn("settings." + k + ": value must be a string");
            }
        }
    }
    if (const sv::Value* maps = root.find("maps"); maps && maps->getObject()) {
        for (const auto& [mapName, actions] : *maps->getObject()) {
            if (!actions.getObject()) {
                warn("maps." + mapName + ": must be an object");
                continue;
            }
            ProfileSection sec;
            sec.map = mapName;
            for (const auto& [actionName, list] : *actions.getObject()) {
                if (!list.getArray()) {
                    warn(mapName + "." + actionName + ": bindings must be an array");
                    continue;
                }
                ProfileAction a;
                a.action = actionName;
                for (const sv::Value& b : *list.getArray()) {
                    if (!b.getString()) {
                        warn(mapName + "." + actionName + ": binding must be a string");
                        continue;
                    }
                    auto parsedBinding = parseBinding(*b.getString());
                    if (!parsedBinding) {
                        warn(mapName + "." + actionName + ": bad binding '" + *b.getString() + "'");
                        continue;
                    }
                    a.bindings.push_back(*parsedBinding);
                }
                sec.actions.push_back(std::move(a));
            }
            p.sections.push_back(std::move(sec));
        }
    }
    return p;
}

} // namespace afferoryta
