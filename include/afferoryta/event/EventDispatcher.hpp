#pragma once
// 이벤트 구독 · 필터 · 소비 (Event 모듈).
//
//   EventDispatcher d;
//   Subscription s = d.subscribe(EventFilter::types({EventType::KeyDown}), [](const InputEvent& e) {
//       return EventReply::consumed();   // 낮은 우선순위 구독자와 게임 상태에 전달되지 않는다
//   }, /*priority*/ 100);
//   // s 가 소멸하면 구독이 풀린다 (RAII). 디스패처보다 먼저 소멸해도, 나중에 소멸해도 안전하다.
//
// 순서: priority 가 큰 것부터, 같으면 구독한 순서. 처리기 안에서 구독 · 해지해도 된다 (다음 이벤트부터 반영).
// 소비 규칙 (InputSystem): 소비된 누름 · 이동 · 텍스트는 스냅샷 · 액션에 반영되지 않는다. **뗌 (KeyUp · ButtonUp ·
// TouchEnd · 포커스 · 장치) 은 소비돼도 상태에 반영한다** — 키가 눌린 채 고정되는 것을 막는다.
// 스레드 안전: 없음 (갱신 스레드에서만 subscribe · dispatch).

#include <functional>
#include <initializer_list>
#include <memory>
#include <vector>

#include <afferoryta/event/InputEvent.hpp>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

struct EventReply {
    bool consume = false;
    [[nodiscard]] static constexpr EventReply consumed() noexcept { return {true}; }
    [[nodiscard]] static constexpr EventReply passed() noexcept { return {false}; }
};

struct EventFilter {
    u64 typeMask = ~u64{0};                      // eventTypeBit 들
    WindowId window;                             // 0 = 모든 창
    DeviceCategoryMask categories = 0;           // 0 = 범주 검사 안 함
    u8 requiredFlags = 0;
    u8 excludedFlags = 0;

    [[nodiscard]] static EventFilter all() noexcept { return {}; }
    [[nodiscard]] static EventFilter types(std::initializer_list<EventType> ts) noexcept;
    [[nodiscard]] static EventFilter category(DeviceCategoryMask mask) noexcept;
    [[nodiscard]] bool matches(const InputEvent& e) const noexcept;
};

using EventHandler = std::function<EventReply(const InputEvent&)>;

class EventDispatcher;

class Subscription {
public:
    Subscription() noexcept = default;
    Subscription(Subscription&& o) noexcept;
    Subscription& operator=(Subscription&& o) noexcept;
    Subscription(const Subscription&) = delete;
    Subscription& operator=(const Subscription&) = delete;
    ~Subscription();
    void reset() noexcept;
    [[nodiscard]] bool active() const noexcept;
    [[nodiscard]] u64 id() const noexcept { return m_id; }

private:
    friend class EventDispatcher;
    struct Shared;
    Subscription(std::weak_ptr<Shared> owner, u64 id) noexcept : m_owner(std::move(owner)), m_id(id) {}
    std::weak_ptr<Shared> m_owner;
    u64 m_id = 0;
};

class EventDispatcher {
public:
    EventDispatcher();
    ~EventDispatcher();
    EventDispatcher(const EventDispatcher&) = delete;
    EventDispatcher& operator=(const EventDispatcher&) = delete;

    [[nodiscard]] Subscription subscribe(EventFilter filter, EventHandler handler, i32 priority = 0);
    // 소비되면 true
    bool dispatch(const InputEvent& e);
    [[nodiscard]] usize subscriberCount() const noexcept;

private:
    std::shared_ptr<Subscription::Shared> m_shared;
};

} // namespace afferoryta
