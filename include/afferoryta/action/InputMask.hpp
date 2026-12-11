#pragma once
// 입력 가리개 (Action 모듈): 컨텍스트가 소비한 입력의 집합. 낮은 우선순위 컨텍스트의 스냅샷에서 이 입력을 지운다.
//
// 키 · 마우스 버튼 · 마우스 이동 · 휠 · 패드 버튼 · 패드 축 · 터치 · 펜 단위. "아무 패드" 소스는 모든 슬롯을 가린다.
// 가린 입력은 "입력 없음" 이 된다 (down · pressed 꺼짐). 이미 눌려 있던 키가 가려지면 낮은 컨텍스트의 액션은 released 를
// 보게 된다 — 눌린 채 고정되지 않는다.
// 스레드 안전: 값 타입.

#include <array>

#include <afferoryta/binding/Binding.hpp>
#include <afferoryta/device/Device.hpp>
#include <afferoryta/event/InputSnapshot.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct InputMask {
    KeySet keys;
    u8 mouseButtons = 0;
    bool mouseMotion = false;
    bool mouseWheel = false;
    bool touch = false;
    bool pen = false;
    std::array<u32, kMaxGamepads> padButtons{};
    std::array<u8, kMaxGamepads> padAxes{}; // 비트 = GamepadAxis

    void add(InputSource s) noexcept;
    void add(const Binding& b) noexcept;
    void addCategories(DeviceCategoryMask categories) noexcept;
    void merge(const InputMask& o) noexcept;
    void clear() noexcept { *this = InputMask{}; }
    [[nodiscard]] bool empty() const noexcept;
    [[nodiscard]] bool covers(InputSource s) const noexcept;
    // 스냅샷에서 가린 입력을 지운다
    void applyTo(InputSnapshot& s) const noexcept;
};

} // namespace afferoryta
