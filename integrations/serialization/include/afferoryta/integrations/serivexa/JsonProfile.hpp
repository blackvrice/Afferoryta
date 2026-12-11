#pragma once
// Serivexa JSON 프로파일 (선택 통합 Afferoryta::SerivexaProfile). Serivexa 0.1.0 (Serivexa::Json) 가 있을 때만 빌드된다.
// 핵심 모듈 (Serialization) 은 Serivexa 없이 텍스트 형식으로 동작한다 — 이 통합은 JSON 이 필요한 애플리케이션 (설정 UI ·
// 웹 도구 · 다른 SDK 와 같은 설정 파일) 을 위한 것이다.
//
// 형식:
//   { "format": "afferoryta-profile", "version": 1, "name": "player1", "device": "Gamepad",
//     "settings": { "mouse.sensitivity": "1.5" },
//     "maps": { "Gameplay": { "Jump": ["Space", "Pad.South"], "Fire": [] } } }
// 바인딩 문자열은 bindingName / parseBinding 형식 (InputProfile 텍스트 형식과 같다).

#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/serialization/InputProfile.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

[[nodiscard]] Result<std::string> profileToJson(const InputProfile& p, bool pretty = true);
// 잘못된 바인딩 · 모르는 키는 warnings 에 남기고 건너뛴다. 형식 · 버전이 틀리면 오류.
[[nodiscard]] Result<InputProfile> profileFromJson(std::string_view json, std::vector<std::string>* warnings = nullptr);

} // namespace afferoryta
