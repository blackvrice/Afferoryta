#pragma once
// 입력 프로파일 저장 · 불러오기 (Serialization 모듈) — 외부 라이브러리 없이 동작하는 기본 텍스트 형식.
// JSON 이 필요하면 선택적 통합 integrations/serialization (Serivexa) 을 쓴다. 이 모듈은 Serivexa 없이 빌드된다.
//
//   InputProfile p = captureProfile("player1", {&gameplay, &menu}, /*onlyModified*/ true);   // 사용자 리맵만
//   saveProfile(configDir / "input.afprofile", p);
//   auto loaded = loadProfile(path);
//   ProfileApplyReport report = applyProfile(*loaded, {&gameplay, &menu});
//
// 형식 (UTF-8 텍스트, 줄 단위, '#' 주석):
//   afferoryta-profile 1
//   name = player1
//   device = KeyboardMouse                  (선택: 장치별 프로파일 표시)
//   set mouse.sensitivity = 1.5             (애플리케이션 설정 — 키 · 값 문자열 그대로)
//   [Gameplay]                              (ActionMap 이름)
//   Jump = Space ; Pad.South                (바인딩은 ';' 로 구분, 각 바인딩은 bindingName 형식 — 괄호 안 ';' 는 구분자가 아니다)
//   Move = Composite2D(W, S, A, D) ; Pad.LeftStick | DeadZone(0.2)
//   Fire =                                  (빈 값 = 바인딩 없음 — 사용자가 지운 것)
// 불러오기: 모르는 맵 · 액션 · 잘못된 바인딩은 경고 (report) 로 남기고 건너뛴다 — 오래된 설정 파일이 게임을 막지 않는다.
// 스레드 안전: 순수 함수 (ActionMap 은 호출자가 지킨다).

#include <filesystem>
#include <initializer_list>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <afferoryta/action/Action.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

inline constexpr u32 kProfileFormat = 1;

struct ProfileAction {
    std::string action;
    std::vector<Binding> bindings;
};

struct ProfileSection {
    std::string map;
    std::vector<ProfileAction> actions;
};

struct InputProfile {
    std::string name;
    DeviceGroup device = DeviceGroup::None;
    std::vector<std::pair<std::string, std::string>> settings;
    std::vector<ProfileSection> sections;

    [[nodiscard]] const std::string* setting(std::string_view key) const noexcept;
    void setSetting(std::string_view key, std::string value);
};

struct ProfileApplyReport {
    usize applied = 0;
    std::vector<std::string> warnings; // 모르는 맵 · 액션, 형식이 맞지 않는 바인딩
};

[[nodiscard]] std::string writeProfile(const InputProfile& p);
// warnings: 건너뛴 줄 (잘못된 바인딩 등). 머리줄이 없거나 형식 번호가 크면 오류.
[[nodiscard]] Result<InputProfile> parseProfile(std::string_view text, std::vector<std::string>* warnings = nullptr);

[[nodiscard]] InputProfile captureProfile(std::string name, std::span<const ActionMap* const> maps, bool onlyModified);
[[nodiscard]] inline InputProfile captureProfile(std::string name, std::initializer_list<const ActionMap*> maps, bool onlyModified) {
    return captureProfile(std::move(name), std::span<const ActionMap* const>(maps.begin(), maps.size()), onlyModified);
}
ProfileApplyReport applyProfile(const InputProfile& p, std::span<ActionMap* const> maps);
inline ProfileApplyReport applyProfile(const InputProfile& p, std::initializer_list<ActionMap*> maps) {
    return applyProfile(p, std::span<ActionMap* const>(maps.begin(), maps.size()));
}

[[nodiscard]] Status saveProfile(const std::filesystem::path& path, const InputProfile& p);
[[nodiscard]] Result<InputProfile> loadProfile(const std::filesystem::path& path, std::vector<std::string>* warnings = nullptr);

[[nodiscard]] std::string_view deviceGroupName(DeviceGroup g) noexcept;
[[nodiscard]] DeviceGroup parseDeviceGroup(std::string_view s) noexcept;

} // namespace afferoryta
