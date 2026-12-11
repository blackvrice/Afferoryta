#pragma once
// 식별자 (Core 모듈). 정수 하나짜리 강한 형식 — 서로 섞이지 않는다. 0 = 무효.
//
//   DeviceId  장치 레지스트리가 발급. 다시 연결된 같은 장치도 새 DeviceId (세대가 다르다) — 옛 ID 로 상태를 읽으면 무효.
//   WindowId  InputSystem::registerWindow 가 발급. 네이티브 핸들은 공개 헤더에 나타나지 않는다 (void* 로만 받는다).
//
// 스레드 안전: 값 타입.

#include <compare>
#include <cstddef>
#include <functional>

#include <afferoryta/core/Types.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct DeviceId {
    u32 value = 0;
    [[nodiscard]] constexpr bool valid() const noexcept { return value != 0; }
    // 하위 20 비트 = 슬롯, 상위 12 비트 = 세대 (DeviceRegistry)
    [[nodiscard]] constexpr u32 slot() const noexcept { return value & 0xF'FFFFu; }
    [[nodiscard]] constexpr u32 generation() const noexcept { return value >> 20; }
    friend constexpr auto operator<=>(DeviceId, DeviceId) noexcept = default;
};

struct WindowId {
    u32 value = 0;
    [[nodiscard]] constexpr bool valid() const noexcept { return value != 0; }
    friend constexpr auto operator<=>(WindowId, WindowId) noexcept = default;
};

inline constexpr DeviceId kNoDevice{};
inline constexpr WindowId kNoWindow{};

} // namespace afferoryta

template <>
struct std::hash<afferoryta::DeviceId> {
    std::size_t operator()(afferoryta::DeviceId id) const noexcept { return std::hash<afferoryta::u32>{}(id.value); }
};
template <>
struct std::hash<afferoryta::WindowId> {
    std::size_t operator()(afferoryta::WindowId id) const noexcept { return std::hash<afferoryta::u32>{}(id.value); }
};
