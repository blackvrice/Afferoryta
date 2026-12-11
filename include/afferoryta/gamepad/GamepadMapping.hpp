#pragma once
// 일반 HID 패드 매핑 · 플레이어 슬롯 (Gamepad 모듈).
//
// GamepadMapping: 원 HID 버튼 · 축 번호 → 표준 GamepadButton · GamepadAxis. 백엔드가 표준 배치를 모르는 장치
// (일반 USB · 블루투스 패드 · 조이스틱) 에 쓴다. 문자열 형식 (SDL gamecontrollerdb 와 비슷하지만 더 단순 — 호환 아님):
//   "045e:028e,Xbox 360,a:b0,b:b1,x:b2,y:b3,leftx:a0,lefty:a1~,lefttrigger:a2,dpup:h0.1"
//   b<n> = 원 버튼 n, a<n> = 원 축 n (~ = 반전), h<n>.<mask> = 해트 n 의 방향 비트 (1 위 · 2 오른쪽 · 4 아래 · 8 왼쪽)
//
// PlayerSlots: 연결 순서대로 가장 작은 빈 번호를 주고, 같은 persistentKey 의 장치가 다시 연결되면 원래 번호를 돌려준다.
// 스레드 안전: 없음 (한 스레드).

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <afferoryta/gamepad/Gamepad.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct GamepadMapping {
    struct Source {
        enum class Kind : u8 { None = 0, Button, Axis, Hat };
        Kind kind = Kind::None;
        u8 index = 0;
        u8 hatMask = 0;
        bool invert = false;
    };
    u16 vendorId = 0;
    u16 productId = 0;
    std::string name;
    std::array<Source, kGamepadButtonCount> buttons{};
    std::array<Source, kGamepadAxisCount> axes{};

    [[nodiscard]] static Result<GamepadMapping> parse(std::string_view text);
    [[nodiscard]] std::string toString() const;
};

// 원 장치 상태 (백엔드가 채운다) → 표준 상태. 축 원값은 이미 −1..1 (트리거는 0..1 로 바꾼다).
struct RawGamepadInput {
    static constexpr usize kMaxButtons = 32;
    static constexpr usize kMaxAxes = 8;
    static constexpr usize kMaxHats = 4;
    u32 buttons = 0;
    std::array<f32, kMaxAxes> axes{};
    std::array<u8, kMaxHats> hats{}; // 방향 비트
};

struct MappedGamepad {
    u32 buttons = 0;
    std::array<f32, kGamepadAxisCount> axes{};
};
[[nodiscard]] MappedGamepad applyMapping(const GamepadMapping& mapping, const RawGamepadInput& raw) noexcept;

class GamepadMappingDatabase {
public:
    // 한 줄에 매핑 하나, '#' 주석. 잘못된 줄은 건너뛰고 개수를 센다.
    usize addFromText(std::string_view text, usize* rejected = nullptr);
    void add(GamepadMapping m);
    [[nodiscard]] const GamepadMapping* find(u16 vendorId, u16 productId) const noexcept;
    [[nodiscard]] usize size() const noexcept { return m_mappings.size(); }

private:
    std::vector<GamepadMapping> m_mappings;
};

class PlayerSlots {
public:
    explicit PlayerSlots(usize maxPlayers = kMaxGamepads) noexcept;
    // 번호 배정 (1..maxPlayers). 꽉 찼으면 0.
    u8 assign(DeviceId device, std::string_view persistentKey);
    void release(DeviceId device);
    // 수동 배정 (사용자 지정 "2P 로"). 다른 장치가 쓰고 있으면 서로 바꾼다.
    Status setPlayer(DeviceId device, u8 player);
    [[nodiscard]] u8 playerOf(DeviceId device) const noexcept;
    [[nodiscard]] DeviceId deviceOf(u8 player) const noexcept;

private:
    struct Entry {
        DeviceId device;
        std::string key;
        bool active = false;
    };
    std::vector<Entry> m_entries; // 인덱스 = 플레이어 − 1
};

} // namespace afferoryta
