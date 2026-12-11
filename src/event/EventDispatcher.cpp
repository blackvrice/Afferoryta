#include <afferoryta/event/EventDispatcher.hpp>

#include <algorithm>

namespace afferoryta::inline AFFERORYTA_ABI_NAMESPACE {

// entries 는 dispatch 중에 재배치되지 않는다: 처리기 안의 구독은 pending 에 쌓고, 해지는 비활성 표시만 한다.
// 처리기 함수 객체는 dispatch 가 끝난 뒤에만 파괴된다 → 처리기가 자기 구독을 풀어도 안전하다.
struct Subscription::Shared {
    struct Entry {
        u64 id = 0;
        i32 priority = 0;
        EventFilter filter;
        EventHandler handler;
        bool active = true;
    };
    std::vector<Entry> entries; // 우선순위 내림차순, 같으면 구독 순
    std::vector<Entry> pending; // dispatch 중 추가된 구독
    u64 nextId = 1;
    u32 dispatchDepth = 0;
    bool dirty = false;

    void insertSorted(Entry entry) {
        auto it = std::find_if(entries.begin(), entries.end(),
                               [&](const Entry& e) { return e.priority < entry.priority; });
        entries.insert(it, std::move(entry));
    }
    void remove(u64 id) {
        for (Entry& e : entries) {
            if (e.id == id) {
                e.active = false;
                dirty = true;
            }
        }
        std::erase_if(pending, [&](const Entry& e) { return e.id == id; });
        settle();
    }
    void settle() {
        if (dispatchDepth != 0) {
            return;
        }
        if (dirty) {
            std::erase_if(entries, [](const Entry& e) { return !e.active; });
            dirty = false;
        }
        if (!pending.empty()) {
            std::vector<Entry> adds;
            adds.swap(pending);
            for (Entry& e : adds) {
                insertSorted(std::move(e));
            }
        }
    }
};

EventFilter EventFilter::types(std::initializer_list<EventType> ts) noexcept {
    EventFilter f;
    f.typeMask = 0;
    for (EventType t : ts) {
        f.typeMask |= eventTypeBit(t);
    }
    return f;
}

EventFilter EventFilter::category(DeviceCategoryMask mask) noexcept {
    EventFilter f;
    f.categories = mask;
    return f;
}

bool EventFilter::matches(const InputEvent& e) const noexcept {
    if ((typeMask & eventTypeBit(e.type)) == 0) {
        return false;
    }
    if (window.valid() && e.window != window) {
        return false;
    }
    if (categories != 0 && (eventCategory(e.type) & categories) == 0) {
        return false;
    }
    if ((e.flags & requiredFlags) != requiredFlags || (e.flags & excludedFlags) != 0) {
        return false;
    }
    return true;
}

Subscription::Subscription(Subscription&& o) noexcept : m_owner(std::move(o.m_owner)), m_id(o.m_id) {
    o.m_id = 0;
}

Subscription& Subscription::operator=(Subscription&& o) noexcept {
    if (this != &o) {
        reset();
        m_owner = std::move(o.m_owner);
        m_id = o.m_id;
        o.m_id = 0;
    }
    return *this;
}

Subscription::~Subscription() { reset(); }

void Subscription::reset() noexcept {
    if (m_id != 0) {
        if (auto shared = m_owner.lock()) {
            shared->remove(m_id);
        }
    }
    m_owner.reset();
    m_id = 0;
}

bool Subscription::active() const noexcept {
    if (m_id == 0) {
        return false;
    }
    auto shared = m_owner.lock();
    if (!shared) {
        return false;
    }
    const auto isMine = [&](const Shared::Entry& e) { return e.id == m_id && e.active; };
    return std::any_of(shared->entries.begin(), shared->entries.end(), isMine) ||
           std::any_of(shared->pending.begin(), shared->pending.end(), isMine);
}

EventDispatcher::EventDispatcher() : m_shared(std::make_shared<Subscription::Shared>()) {}
EventDispatcher::~EventDispatcher() = default;

Subscription EventDispatcher::subscribe(EventFilter filter, EventHandler handler, i32 priority) {
    auto& s = *m_shared;
    const u64 id = s.nextId++;
    Subscription::Shared::Entry entry{id, priority, filter, std::move(handler), true};
    if (s.dispatchDepth > 0) {
        s.pending.push_back(std::move(entry)); // 다음 이벤트부터
    } else {
        s.insertSorted(std::move(entry));
    }
    return Subscription(m_shared, id);
}

bool EventDispatcher::dispatch(const InputEvent& e) {
    auto& s = *m_shared;
    ++s.dispatchDepth;
    bool consumed = false;
    for (auto& entry : s.entries) {
        if (!entry.active || !entry.filter.matches(e)) {
            continue;
        }
        if (entry.handler && entry.handler(e).consume) {
            consumed = true;
            break;
        }
    }
    --s.dispatchDepth;
    s.settle();
    return consumed;
}

usize EventDispatcher::subscriberCount() const noexcept {
    usize n = m_shared->pending.size();
    for (const auto& e : m_shared->entries) {
        n += e.active ? 1u : 0u;
    }
    return n;
}

} // namespace afferoryta
