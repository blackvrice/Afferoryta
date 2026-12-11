#include <afferoryta/binding/Binding.hpp>

#include <algorithm>
#include <charconv>

#include "binding/TextUtil.hpp"

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {
namespace {

Binding makeMulti(BindingKind kind, std::initializer_list<InputSource> sources) noexcept {
    Binding b;
    b.kind = kind;
    for (InputSource s : sources) {
        if (b.count < Binding::kMaxSources) {
            b.sources[b.count++] = s;
        }
    }
    return b;
}

std::string_view kindName(BindingKind k) noexcept {
    switch (k) {
    case BindingKind::Chord:
        return "Chord";
    case BindingKind::Composite1D:
        return "Composite1D";
    case BindingKind::Composite2D:
        return "Composite2D";
    case BindingKind::Composite3D:
        return "Composite3D";
    case BindingKind::Sequence:
        return "Sequence";
    case BindingKind::Single:
        break;
    }
    return "Single";
}

} // namespace

Binding Binding::single(InputSource s, Modifiers mods) noexcept {
    Binding b;
    b.kind = BindingKind::Single;
    b.count = 1;
    b.sources[0] = s;
    b.modifiers = mods;
    b.modifierMatch = mods.none() ? ModifierMatch::Ignore : ModifierMatch::Exact;
    return b;
}
Binding Binding::chord(std::initializer_list<InputSource> sources) noexcept { return makeMulti(BindingKind::Chord, sources); }
Binding Binding::composite1D(InputSource negative, InputSource positive) noexcept {
    return makeMulti(BindingKind::Composite1D, {negative, positive});
}
Binding Binding::composite2D(InputSource up, InputSource down, InputSource left, InputSource right) noexcept {
    return makeMulti(BindingKind::Composite2D, {up, down, left, right});
}
Binding Binding::composite3D(InputSource up, InputSource down, InputSource left, InputSource right, InputSource forward,
                             InputSource backward) noexcept {
    return makeMulti(BindingKind::Composite3D, {up, down, left, right, forward, backward});
}
Binding Binding::sequence(std::initializer_list<InputSource> sources, Duration timeout) noexcept {
    Binding b = makeMulti(BindingKind::Sequence, sources);
    b.sequenceTimeout = timeout;
    return b;
}

u8 Binding::dimension() const noexcept {
    switch (kind) {
    case BindingKind::Single:
        return count > 0 ? sources[0].dimension() : 1;
    case BindingKind::Composite2D:
        return 2;
    case BindingKind::Composite3D:
        return 3;
    default:
        return 1;
    }
}

DeviceGroup Binding::group() const noexcept {
    u8 g = 0;
    for (u8 i = 0; i < count; ++i) {
        g = static_cast<u8>(g | static_cast<u8>(sources[i].group()));
    }
    return static_cast<DeviceGroup>(g);
}

bool Binding::usesSource(InputSource s) const noexcept {
    for (u8 i = 0; i < count; ++i) {
        if (sources[i] == s) {
            return true;
        }
    }
    return false;
}

bool Binding::sameInput(const Binding& o) const noexcept {
    if (kind != o.kind || count != o.count || modifiers != o.modifiers || modifierMatch != o.modifierMatch) {
        return false;
    }
    if (kind == BindingKind::Chord) { // 순서 무관
        for (u8 i = 0; i < count; ++i) {
            if (!o.usesSource(sources[i])) {
                return false;
            }
        }
        return true;
    }
    return std::equal(sources.begin(), sources.begin() + count, o.sources.begin());
}

bool operator==(const Binding& a, const Binding& b) noexcept {
    if (!a.sameInput(b) || a.sequenceTimeout != b.sequenceTimeout || a.processors.count != b.processors.count) {
        return false;
    }
    for (u8 i = 0; i < a.processors.count; ++i) {
        if (processorName(a.processors.items[i]) != processorName(b.processors.items[i])) {
            return false;
        }
    }
    return true;
}

std::string modifiersName(Modifiers m) {
    std::string out;
    const auto add = [&](const char* s) {
        if (!out.empty()) {
            out += '+';
        }
        out += s;
    };
    if (m.ctrl()) {
        add("Ctrl");
    }
    if (m.shift()) {
        add("Shift");
    }
    if (m.alt()) {
        add("Alt");
    }
    if (m.super()) {
        add("Super");
    }
    return out;
}

std::string bindingName(const Binding& b) {
    std::string out;
    if (b.kind == BindingKind::Single) {
        if (b.modifierMatch == ModifierMatch::Exact && b.modifiers.none()) {
            out = "NoMod+";
        } else if (!b.modifiers.none()) {
            out = modifiersName(b.modifiers);
            out += b.modifierMatch == ModifierMatch::AtLeast ? "+*" : "";
            out += '+';
        }
        out += sourceName(b.source(0));
    } else {
        out = std::string(kindName(b.kind));
        out += '(';
        for (u8 i = 0; i < b.count; ++i) {
            if (i > 0) {
                out += ", ";
            }
            out += sourceName(b.sources[i]);
        }
        if (b.kind == BindingKind::Sequence) {
            out += "; " + std::to_string(b.sequenceTimeout / milliseconds(1)) + "ms";
        }
        out += ')';
    }
    for (u8 i = 0; i < b.processors.count; ++i) {
        out += " | ";
        out += processorName(b.processors.items[i]);
    }
    return out;
}

Result<Binding> parseBinding(std::string_view text) {
    const auto parts = detail::splitTop(text, '|');
    std::string_view head = detail::trim(parts[0]);
    if (head.empty()) {
        return makeError(ErrorCode::ParseError, "empty binding");
    }
    Binding b;
    detail::Call call;
    const bool isCall = detail::parseCall(head, call) && call.hasArgs;
    if (isCall) {
        BindingKind kind;
        if (call.name == "Chord") {
            kind = BindingKind::Chord;
        } else if (call.name == "Composite1D") {
            kind = BindingKind::Composite1D;
        } else if (call.name == "Composite2D") {
            kind = BindingKind::Composite2D;
        } else if (call.name == "Composite3D") {
            kind = BindingKind::Composite3D;
        } else if (call.name == "Sequence") {
            kind = BindingKind::Sequence;
        } else {
            return makeError(ErrorCode::ParseError, "unknown binding kind", std::string(call.name));
        }
        b.kind = kind;
        std::string_view args = call.args;
        if (kind == BindingKind::Sequence) {
            const auto semi = args.find(';');
            if (semi != std::string_view::npos) {
                std::string_view t = detail::trim(args.substr(semi + 1));
                args = args.substr(0, semi);
                if (!t.ends_with("ms")) {
                    return makeError(ErrorCode::ParseError, "sequence timeout must be '<n>ms'", std::string(t));
                }
                t.remove_suffix(2);
                i64 ms = 0;
                const auto r = std::from_chars(t.data(), t.data() + t.size(), ms);
                if (r.ec != std::errc{} || ms <= 0) {
                    return makeError(ErrorCode::ParseError, "bad sequence timeout", std::string(t));
                }
                b.sequenceTimeout = milliseconds(ms);
            }
        }
        const auto items = detail::splitTop(args, ',');
        if (items.size() > Binding::kMaxSources) {
            return makeError(ErrorCode::ParseError, "too many sources in binding (max 6)", std::string(text));
        }
        for (std::string_view item : items) {
            auto s = parseSource(item);
            if (!s) {
                return std::unexpected(s.error());
            }
            b.sources[b.count++] = *s;
        }
        const u8 need = kind == BindingKind::Composite1D   ? 2
                        : kind == BindingKind::Composite2D ? 4
                        : kind == BindingKind::Composite3D ? 6
                                                           : 0;
        if ((need != 0 && b.count != need) || (need == 0 && b.count < 2)) {
            return makeError(ErrorCode::ParseError, "wrong number of sources for binding kind", std::string(text));
        }
    } else {
        // 수정자 + 소스: "Ctrl+Shift+S", "NoMod+Delete", "Ctrl+*+S" (AtLeast). 키 이름 "Equal" 등은 '+' 가 없다.
        b.kind = BindingKind::Single;
        std::vector<std::string_view> tokens;
        usize start = 0;
        for (usize i = 0; i <= head.size(); ++i) {
            if (i == head.size() || head[i] == '+') {
                tokens.push_back(detail::trim(head.substr(start, i - start)));
                start = i + 1;
            }
        }
        bool noMod = false;
        bool atLeast = false;
        for (usize i = 0; i + 1 < tokens.size(); ++i) {
            const std::string_view m = tokens[i];
            u8 bit = 0;
            if (m == "Ctrl") {
                bit = Modifiers::kCtrl;
            } else if (m == "Shift") {
                bit = Modifiers::kShift;
            } else if (m == "Alt") {
                bit = Modifiers::kAlt;
            } else if (m == "Super") {
                bit = Modifiers::kSuper;
            } else if (m == "NoMod") {
                noMod = true;
                continue;
            } else if (m == "*") {
                atLeast = true;
                continue;
            } else {
                return makeError(ErrorCode::ParseError, "unknown modifier (Ctrl, Shift, Alt, Super, NoMod)", std::string(m));
            }
            if ((b.modifiers.bits & bit) != 0) {
                return makeError(ErrorCode::ParseError, "duplicate modifier", std::string(m));
            }
            b.modifiers.bits = static_cast<u8>(b.modifiers.bits | bit);
        }
        auto s = parseSource(tokens.back());
        if (!s) {
            return std::unexpected(s.error());
        }
        b.count = 1;
        b.sources[0] = *s;
        if (noMod && !b.modifiers.none()) {
            return makeError(ErrorCode::ParseError, "NoMod cannot be combined with modifiers", std::string(text));
        }
        b.modifierMatch = atLeast ? ModifierMatch::AtLeast
                                  : ((noMod || !b.modifiers.none()) ? ModifierMatch::Exact : ModifierMatch::Ignore);
    }
    for (usize i = 1; i < parts.size(); ++i) {
        auto p = parseProcessor(parts[i]);
        if (!p) {
            return std::unexpected(p.error());
        }
        if (!b.processors.add(*p)) {
            return makeError(ErrorCode::ParseError, "too many processors on binding (max 6)", std::string(text));
        }
    }
    return b;
}

} // namespace afferoryta
