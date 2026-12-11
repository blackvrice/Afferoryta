#pragma once
// 틱 입력 프레임 (Action 모듈): 한 고정 틱의 액션 값을 작은 바이트열로 — 권위 서버 · 클라이언트 예측 · 입력 동기화가
// 보낼 "플레이어 입력" 의 표현. 네트워크 전송 · 예측 · 롤백은 Afferoryta 가 하지 않는다 (애플리케이션 몫).
//
//   std::vector<u8> bytes;
//   encodeActionFrame(map, state, tick, bytes);           // 서버로 보낼 바이트
//   auto frame = decodeActionFrame(bytes, map);           // 서버: 같은 맵 (같은 순서의 액션) 으로 푼다
//
// 형식 (format 1, 리틀 엔디안, Axiontela ByteStream — LEB128):
//   varU format(=1) · varU tick · varU actionCount · varU mapHash (액션 이름 · 형식의 FNV-1a — 맵이 다르면 거부)
//   down 비트 (ceil(n/8) 바이트) · pressed 비트 · 아날로그 액션마다 차원 수만큼 varI (값 × 32767, 반올림, −32767..32767)
// 결정적: 같은 상태 → 같은 바이트. 양자화 오차 ≤ 1/32767.
// 스레드 안전: 순수 함수.

#include <span>
#include <vector>

#include <afferoryta/action/ActionState.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct DecodedActionFrame {
    u64 tick = 0;
    std::vector<u8> down;     // 액션마다 0/1
    std::vector<u8> pressed;
    std::vector<Vec3> values; // 액션마다 (디지털은 0/1)
};

// 액션 이름 · 형식 · 순서의 해시 (서버 · 클라이언트 맵 일치 확인)
[[nodiscard]] u64 actionMapLayoutHash(const ActionMap& map) noexcept;
void encodeActionFrame(const ActionMap& map, const ActionState& state, u64 tick, std::vector<u8>& out);
[[nodiscard]] Result<DecodedActionFrame> decodeActionFrame(std::span<const u8> bytes, const ActionMap& map);
// 결정성 검사용: 액션 상태 전체의 해시 (down · pressed · 양자화 값)
[[nodiscard]] u64 actionStateHash(const ActionMap& map, const ActionState& state) noexcept;

} // namespace afferoryta
