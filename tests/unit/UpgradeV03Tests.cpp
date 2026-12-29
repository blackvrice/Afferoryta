// Afferoryta v0.3.0 단위 테스트: InputBuffer 선입력 소비 및 ComboDetector 콤보 인식
#include <doctest/doctest.h>

#include <afferoryta/action/InputBuffer.hpp>
#include <afferoryta/core/Version.hpp>

TEST_CASE("Afferoryta v0.3.0: version check") {
    CHECK(AFFERORYTA_VERSION_MAJOR == 0);
    CHECK(AFFERORYTA_VERSION_MINOR == 3);
    CHECK(AFFERORYTA_VERSION_PATCH == 0);
}

TEST_CASE("Afferoryta v0.3.0: InputBuffer window and consume") {
    afferoryta::InputBuffer buffer(0.20);
    const afferoryta::ActionId jump{1};
    const afferoryta::ActionId dash{2};

    buffer.push(jump, 1.00);
    CHECK(buffer.has(jump, 1.10));
    CHECK_FALSE(buffer.has(dash, 1.10));

    // 소비하면 즉시 사라진다
    CHECK(buffer.consume(jump, 1.15));
    CHECK_FALSE(buffer.consume(jump, 1.16));

    // 윈도우 만료 테스트
    buffer.push(dash, 2.00);
    CHECK_FALSE(buffer.has(dash, 2.25));
}

TEST_CASE("Afferoryta v0.3.0: ComboDetector multi-step sequence with interval timeout") {
    afferoryta::ComboDetector detector;
    const afferoryta::ActionId light{10};
    const afferoryta::ActionId heavy{11};

    detector.registerCombo({"TripleStrike", {light, light, heavy}, 0.30});

    CHECK(detector.feed(light, 0.00).empty());
    CHECK(detector.feed(light, 0.20).empty());
    auto hits = detector.feed(heavy, 0.45);
    REQUIRE(hits.size() == 1);
    CHECK(hits[0] == "TripleStrike");

    // 간격 초과 시 발동하지 않아야 한다
    CHECK(detector.feed(light, 1.00).empty());
    CHECK(detector.feed(light, 1.20).empty());
    CHECK(detector.feed(heavy, 1.80).empty());
}
