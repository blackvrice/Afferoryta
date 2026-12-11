#pragma once
// 입력 장치 정보 · 레지스트리 (Device 모듈).
//
//   DeviceRegistry reg;
//   DeviceId pad = reg.connect({.type = DeviceType::Gamepad, .name = "Xbox Controller", .vendorId = 0x045E});
//   const DeviceInfo* info = reg.find(pad);   // 연결 해제 뒤에는 nullptr
//   reg.disconnect(pad);
//
// 슬롯 + 세대: 같은 슬롯을 다시 쓰면 세대가 바뀌어 옛 DeviceId 는 무효가 된다 (핸들 기반 조회, 문자열 비교 없음).
// 지속 식별자 (persistentKey) — 다시 연결된 같은 장치를 알아보는 문자열 (경로 · 시리얼). 플레이어 슬롯 복원에 쓴다.
// 스레드 안전: 없음. InputSystem 의 갱신 스레드 (보통 메인 스레드) 가 쓴다.

#include <string>
#include <vector>

#include <afferoryta/core/Capability.hpp>
#include <afferoryta/core/Ids.hpp>
#include <afferoryta/core/Time.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// ★ 기록 파일 · C ABI 값 — 끝에 추가만
enum class DeviceType : u8 {
    Unknown = 0,
    Keyboard,
    Mouse,
    Gamepad,
    Joystick,
    SteeringWheel,
    FlightStick,
    Touchscreen,
    Touchpad,
    Pen,
    Other,
    Count
};

[[nodiscard]] std::string_view deviceTypeName(DeviceType t) noexcept;

// 장치 범주 비트 (컨텍스트 장치 필터 · 소비 단위)
enum class DeviceCategory : u8 {
    Keyboard = 1u << 0,
    Mouse = 1u << 1,
    Gamepad = 1u << 2, // Gamepad · Joystick · Wheel · FlightStick
    Touch = 1u << 3,
    Pen = 1u << 4,
};
using DeviceCategoryMask = u8;
inline constexpr DeviceCategoryMask kAllDeviceCategories = 0x1F;
[[nodiscard]] constexpr DeviceCategoryMask categoryBit(DeviceCategory c) noexcept { return static_cast<u8>(c); }
[[nodiscard]] DeviceCategoryMask categoryOf(DeviceType t) noexcept;

struct DeviceInfo {
    DeviceId id;               // connect 가 채운다
    DeviceType type = DeviceType::Unknown;
    std::string name;          // 사람이 읽는 이름 (UTF-8)
    std::string persistentKey; // 재연결 식별 (백엔드 경로 · 시리얼). 비어 있으면 재연결 복원 없음
    std::string backend;       // "win32.rawinput", "xinput", "virtual" …
    u16 vendorId = 0;
    u16 productId = 0;
    bool isVirtual = false;    // VirtualDevice 모듈이 만든 장치
    CapabilitySet capabilities;
    u8 buttonCount = 0;
    u8 axisCount = 0;
    Timestamp connectedAt = 0;
};

class DeviceRegistry {
public:
    static constexpr u32 kMaxDevices = 1u << 20;

    // 장치를 등록하고 ID 를 발급한다. info.id 는 무시된다.
    DeviceId connect(DeviceInfo info, Timestamp now = 0);
    // 등록 해제. 없는 ID 면 false.
    bool disconnect(DeviceId id);

    [[nodiscard]] const DeviceInfo* find(DeviceId id) const noexcept;
    [[nodiscard]] bool connected(DeviceId id) const noexcept { return find(id) != nullptr; }
    // persistentKey 가 같은 연결된 장치 (없으면 kNoDevice)
    [[nodiscard]] DeviceId findByKey(std::string_view persistentKey) const noexcept;
    // 연결된 장치 (슬롯 순)
    [[nodiscard]] std::vector<const DeviceInfo*> list() const;
    [[nodiscard]] std::vector<const DeviceInfo*> list(DeviceType type) const;
    [[nodiscard]] usize count() const noexcept { return m_count; }
    // 연결 · 해제가 일어날 때마다 1 증가 (UI 가 목록을 다시 그릴지 싸게 판단)
    [[nodiscard]] u64 revision() const noexcept { return m_revision; }

private:
    struct Slot {
        DeviceInfo info;
        u32 generation = 0;
        bool used = false;
    };
    std::vector<Slot> m_slots;
    std::vector<u32> m_free;
    usize m_count = 0;
    u64 m_revision = 0;
};

} // namespace afferoryta
