// Serivexa JSON 프로파일 통합 (Serivexa 패키지가 있을 때만 빌드)
#include <doctest/doctest.h>

#include <afferoryta/integrations/serivexa/JsonProfile.hpp>

using namespace afferoryta;

TEST_CASE("Serivexa JSON profile round trip") {
    InputProfile p;
    p.name = "플레이어";
    p.device = DeviceGroup::Gamepad;
    p.setSetting("mouse.sensitivity", "2.0");
    ProfileSection s;
    s.map = "Gameplay";
    s.actions.push_back({"Jump", {*parseBinding("Space"), *parseBinding("Pad.South")}});
    s.actions.push_back({"Unbound", {}});
    p.sections.push_back(s);

    auto json = profileToJson(p);
    REQUIRE(json);
    CHECK(json->find("\"afferoryta-profile\"") != std::string::npos);
    std::vector<std::string> warnings;
    auto back = profileFromJson(*json, &warnings);
    REQUIRE(back);
    CHECK(warnings.empty());
    CHECK(back->name == "플레이어");
    CHECK(back->device == DeviceGroup::Gamepad);
    REQUIRE(back->sections.size() == 1);
    REQUIRE(back->sections[0].actions.size() == 2);
    CHECK(back->sections[0].actions[0].bindings.size() == 2);
    CHECK(back->sections[0].actions[1].bindings.empty());

    auto bad = profileFromJson(R"({"format":"afferoryta-profile","version":1,"maps":{"G":{"A":["NotAKey","Space"]}}})", &warnings);
    REQUIRE(bad);
    CHECK(warnings.size() == 1);
    CHECK(bad->sections[0].actions[0].bindings.size() == 1);
    CHECK_FALSE(profileFromJson(R"({"format":"other","version":1})"));
    CHECK_FALSE(profileFromJson(R"({"format":"afferoryta-profile","version":99})"));
    CHECK_FALSE(profileFromJson("{not json"));
}
