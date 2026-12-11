#pragma once
// Binding 모듈 내부 문자열 도우미 (공개 아님)

#include <charconv>
#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE::detail {

[[nodiscard]] inline std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

// 괄호 깊이 0 의 sep 로 나눈다
[[nodiscard]] inline std::vector<std::string_view> splitTop(std::string_view s, char sep) {
    std::vector<std::string_view> out;
    int depth = 0;
    usize start = 0;
    for (usize i = 0; i < s.size(); ++i) {
        if (s[i] == '(') {
            ++depth;
        } else if (s[i] == ')') {
            --depth;
        } else if (s[i] == sep && depth == 0) {
            out.push_back(trim(s.substr(start, i - start)));
            start = i + 1;
        }
    }
    out.push_back(trim(s.substr(start)));
    return out;
}

// "Name(args)" → name, args (괄호 없으면 args 비어 있고 hasArgs = false)
struct Call {
    std::string_view name;
    std::string_view args;
    bool hasArgs = false;
};
[[nodiscard]] inline bool parseCall(std::string_view s, Call& out) {
    s = trim(s);
    const auto open = s.find('(');
    if (open == std::string_view::npos) {
        out = {s, {}, false};
        return !s.empty();
    }
    if (s.back() != ')') {
        return false;
    }
    out = {trim(s.substr(0, open)), trim(s.substr(open + 1, s.size() - open - 2)), true};
    return true;
}

[[nodiscard]] inline bool parseFloat(std::string_view s, f32& out) {
    s = trim(s);
    if (s.empty()) {
        return false;
    }
    if (s.front() == '+') {
        s.remove_prefix(1);
    }
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out);
    return r.ec == std::errc{} && r.ptr == s.data() + s.size();
}

[[nodiscard]] inline std::string formatFloat(f32 v) {
    char buf[32];
    const auto r = std::to_chars(buf, buf + sizeof(buf), v);
    return std::string(buf, r.ptr);
}

} // namespace afferoryta::detail
