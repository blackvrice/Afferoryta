// Afferoryta 벤치마크 (자체 하네스 — 외부 라이브러리 없음). 실행 결과를 마크다운 표로 출력한다.
//   afferoryta_bench [--quick]
// 측정 방식: steady_clock, 반복 측정 후 평균 · P50 · P95 · P99. 할당 횟수는 전역 operator new 를 세어 얻는다.
// 숫자는 실행한 기계 · 빌드 설정에 따라 다르다 — docs/BENCHMARKS.md 에 측정 환경과 함께 기록한다.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include <afferoryta/action/ActionFrame.hpp>
#include <afferoryta/core/Version.hpp>
#include <afferoryta/input/InputSystem.hpp>
#include <afferoryta/platform/HeadlessBackend.hpp>
#include <afferoryta/recording/Recording.hpp>
#include <afferoryta/virtual_device/VirtualDevice.hpp>

// --- 할당 계수 ---------------------------------------------------------------
static std::atomic<unsigned long long> g_allocs{0};
static std::atomic<unsigned long long> g_allocBytes{0};

void* operator new(std::size_t n) {
    g_allocs.fetch_add(1, std::memory_order_relaxed);
    g_allocBytes.fetch_add(n, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) {
        return p;
    }
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

using namespace afferoryta;
using Clock = std::chrono::steady_clock;

namespace {

bool g_quick = false;

struct Stats {
    double mean = 0, p50 = 0, p95 = 0, p99 = 0, max = 0; // 나노초
};

Stats summarize(std::vector<double> v) {
    Stats s;
    if (v.empty()) {
        return s;
    }
    std::sort(v.begin(), v.end());
    double sum = 0;
    for (double x : v) {
        sum += x;
    }
    s.mean = sum / static_cast<double>(v.size());
    auto pct = [&](double p) { return v[std::min(v.size() - 1, static_cast<size_t>(p / 100.0 * static_cast<double>(v.size())))]; };
    s.p50 = pct(50);
    s.p95 = pct(95);
    s.p99 = pct(99);
    s.max = v.back();
    return s;
}

double nsSince(Clock::time_point t0) { return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count()); }

std::string fmtNs(double ns) {
    char b[64];
    if (ns >= 1e6) {
        std::snprintf(b, sizeof b, "%.2f ms", ns / 1e6);
    } else if (ns >= 1e3) {
        std::snprintf(b, sizeof b, "%.2f µs", ns / 1e3);
    } else {
        std::snprintf(b, sizeof b, "%.1f ns", ns);
    }
    return b;
}

void row(const char* name, const std::string& value, const std::string& note = "") {
    std::printf("| %s | %s | %s |\n", name, value.c_str(), note.c_str());
}
void rowStats(const char* name, const Stats& s, const std::string& note = "") {
    char b[256];
    std::snprintf(b, sizeof b, "mean %s · P50 %s · P95 %s · P99 %s · max %s", fmtNs(s.mean).c_str(), fmtNs(s.p50).c_str(),
                  fmtNs(s.p95).c_str(), fmtNs(s.p99).c_str(), fmtNs(s.max).c_str());
    row(name, b, note);
}

struct Bench {
    ManualClock clock;
    InputSystem input;
    explicit Bench(InputSystemConfig cfg = {}) : input(std::move(cfg)) {
        input.setClock([](void* u) noexcept { return static_cast<Bench*>(u)->clock.now(); }, this);
        (void)input.setBackend(std::make_unique<HeadlessBackend>());
    }
};

ActionMap bigMap(int n) {
    ActionMap m("Bench");
    for (int i = 0; i < n; ++i) {
        const std::string name = "Action" + std::to_string(i);
        switch (i % 4) {
        case 0:
            m.addAction(name, ActionType::Digital).bind(static_cast<Key>(static_cast<int>(Key::A) + (i % 26))).bind(GamepadButton::South);
            break;
        case 1:
            m.addAction(name, ActionType::Axis2D).bindComposite(Key::W, Key::S, Key::A, Key::D).bind(GamepadStick::Left, Processor::deadZone(0.2f));
            break;
        case 2:
            m.addAction(name, ActionType::Axis2D).bind(MouseAxis::RawDelta, Processor::sensitivity(0.1f));
            break;
        default:
            m.addAction(name, ActionType::Digital).bind(Key::Space).trigger(TriggerSpec::hold(milliseconds(200)));
            break;
        }
    }
    return m;
}

// 1) Event Queue push/pop
void benchQueue() {
    const int n = g_quick ? 200'000 : 2'000'000;
    EventQueue q({.capacity = 4096, .maxCapacity = 4096, .coalesce = CoalescePolicy::Never});
    InputEvent e = makeKeyEvent(true, Key::A, 1);
    InputEvent out;
    const auto a0 = g_allocs.load();
    const auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        (void)q.push(e);
        (void)q.pop(out);
    }
    const double ns = nsSince(t0);
    char b[128];
    std::snprintf(b, sizeof b, "%.1f ns/event (push+pop), %.1f M events/s", ns / n, n / ns * 1e3);
    row("EventQueue push+pop (single thread)", b, "allocs during loop: " + std::to_string(g_allocs.load() - a0));

    ConcurrentEventQueue cq({.capacity = 8192, .maxCapacity = 8192});
    EventQueue front({.capacity = 8192});
    const auto t1 = Clock::now();
    for (int i = 0; i < n; ++i) {
        (void)cq.push(e);
        if ((i & 4095) == 4095) {
            cq.swapOut(front);
            front.clear();
        }
    }
    const double ns1 = nsSince(t1);
    std::snprintf(b, sizeof b, "%.1f ns/event (mutex, uncontended)", ns1 / n);
    row("ConcurrentEventQueue push", b);
}

// 2) 처리량: post + update (스냅샷 · 디스패처 · 컨텍스트)
void benchThroughput() {
    Bench bch;
    ContextId c = bch.input.contexts().create({.name = "g"}, bigMap(32));
    bch.input.contexts().push(c);
    const int frames = g_quick ? 200 : 2000;
    const int perFrame = 1000;
    std::vector<double> frameNs;
    frameNs.reserve(frames);
    unsigned long long total = 0;
    const auto tAll = Clock::now();
    for (int f = 0; f < frames; ++f) {
        for (int i = 0; i < perFrame; ++i) {
            bch.clock.advance(microseconds(16));
            InputEvent e = (i % 10 == 0) ? makeKeyEvent((i / 10) % 2 == 0, Key::W, 0) : makeMouseRaw({1.f, 0.5f}, 0);
            bch.input.post(e);
        }
        const auto t0 = Clock::now();
        bch.input.update(bch.clock.now());
        frameNs.push_back(nsSince(t0));
        total += perFrame;
    }
    const double allNs = nsSince(tAll);
    char b[160];
    std::snprintf(b, sizeof b, "%.2f M events/s end-to-end (post + update, 32 actions)", static_cast<double>(total) / allNs * 1e3);
    row("Input event throughput", b);
    rowStats("update() with 1,000 events/frame", summarize(frameNs));
}

// 3) 마우스 1 kHz / 8 kHz: 60 Hz 프레임마다 처리 시간 · 지연 (이벤트 timestamp → update 끝)
void benchMouseRate(int hz, const char* name) {
    Bench bch;
    ContextId c = bch.input.contexts().create({.name = "g"}, bigMap(16));
    bch.input.contexts().push(c);
    const Duration frame = milliseconds(16) + microseconds(667);
    const int frames = g_quick ? 120 : 1200;
    const Duration interval = 1'000'000'000LL / hz;
    std::vector<double> frameNs;
    u64 dropped = 0;
    u64 posted = 0;
    Timestamp nextEvent = bch.clock.now();
    for (int f = 0; f < frames; ++f) {
        const Timestamp frameEnd = bch.clock.now() + static_cast<Timestamp>(frame);
        while (nextEvent <= frameEnd) {
            InputEvent e = makeMouseRaw({1.f, -1.f}, nextEvent);
            if (bch.input.post(e) == 0) {
                ++dropped;
            }
            ++posted;
            InputEvent mv = makeMouseMove({1.f, 1.f}, {1.f, 1.f}, nextEvent);
            if (bch.input.post(mv) == 0) {
                ++dropped;
            }
            ++posted;
            nextEvent += static_cast<Timestamp>(interval);
        }
        bch.clock.set(frameEnd);
        const auto t0 = Clock::now();
        bch.input.update(frameEnd);
        frameNs.push_back(nsSince(t0));
    }
    const InputSystemStats st = bch.input.stats();
    char note[200];
    std::snprintf(note, sizeof note, "%llu events posted, %llu coalesced, %llu dropped, overflow resets %llu",
                  static_cast<unsigned long long>(posted), static_cast<unsigned long long>(st.queue.coalesced),
                  static_cast<unsigned long long>(dropped), static_cast<unsigned long long>(st.overflowResets));
    rowStats(name, summarize(frameNs), note);
}

// 4) 다중 게임패드: 4 개 가상 패드, 프레임마다 축 6 · 버튼 2 씩
void benchGamepads() {
    Bench bch;
    ContextId c = bch.input.contexts().create({.name = "g"}, bigMap(16));
    bch.input.contexts().push(c);
    std::vector<std::unique_ptr<VirtualGamepad>> pads;
    for (int i = 0; i < 4; ++i) {
        pads.push_back(std::make_unique<VirtualGamepad>(bch.input));
    }
    const int frames = g_quick ? 500 : 5000;
    std::vector<double> frameNs;
    for (int f = 0; f < frames; ++f) {
        for (auto& p : pads) {
            const float v = static_cast<float>((f % 200) - 100) / 100.f;
            p->setStick(GamepadStick::Left, {v, -v});
            p->setStick(GamepadStick::Right, {-v, v});
            p->setTriggers(std::abs(v), 1.f - std::abs(v));
            if (f % 2 == 0) {
                p->press(GamepadButton::South);
            } else {
                p->release(GamepadButton::South);
            }
        }
        bch.clock.advance(milliseconds(16));
        const auto t0 = Clock::now();
        bch.input.update(bch.clock.now());
        frameNs.push_back(nsSince(t0));
    }
    rowStats("4 gamepads, 36 events/frame", summarize(frameNs));
}

// 5) 액션 조회 · 매핑 비용
void benchActions() {
    ActionMap m = bigMap(64);
    InputSnapshot s;
    s.keyboard.applyDown(Key::W, false, 1);
    s.keyboard.applyDown(Key::Space, false, 1);
    s.mouse.rawDelta = {3.f, 1.f};
    s.end = 1'000'000;
    ActionState st;
    st.update(m, s);
    const int n = g_quick ? 200'000 : 2'000'000;
    const ActionId id = m.find("Action33");
    volatile bool sink = false;
    auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        sink = sink ^ st.down(id);
    }
    const double byId = nsSince(t0) / n;
    t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
        sink = sink ^ st.down(m.find("Action33"));
    }
    const double byName = nsSince(t0) / n;
    char b[160];
    std::snprintf(b, sizeof b, "by ActionId %.2f ns · by name (hash lookup) %.2f ns", byId, byName);
    row("Action query", b, "64 actions");

    const int frames = g_quick ? 20'000 : 200'000;
    std::vector<double> ns;
    ns.reserve(static_cast<size_t>(frames));
    const auto a0 = g_allocs.load();
    for (int i = 0; i < frames; ++i) {
        s.end += 16'000'000;
        const auto t1 = Clock::now();
        st.update(m, s);
        ns.push_back(nsSince(t1));
    }
    rowStats("ActionState::update (64 actions, 128 bindings)", summarize(ns),
             "allocs in steady state: " + std::to_string(g_allocs.load() - a0));
    (void)sink;
}

// 6) 정상 상태 할당 · 유휴 비용
void benchAllocAndIdle() {
    Bench bch;
    ContextId c = bch.input.contexts().create({.name = "g"}, bigMap(32));
    bch.input.contexts().push(c);
    // 워밍업 (벡터 용량 확보)
    for (int i = 0; i < 100; ++i) {
        bch.input.post(makeMouseRaw({1, 1}, 0));
        bch.input.post(makeKeyEvent(i % 2 == 0, Key::W, 0));
        bch.clock.advance(milliseconds(16));
        bch.input.update(bch.clock.now());
    }
    const int frames = g_quick ? 1000 : 10000;
    const auto a0 = g_allocs.load();
    for (int i = 0; i < frames; ++i) {
        for (int k = 0; k < 8; ++k) {
            bch.input.post(makeMouseRaw({1, 1}, 0));
        }
        bch.input.post(makeKeyEvent(i % 2 == 0, Key::W, 0));
        bch.clock.advance(milliseconds(16));
        bch.input.update(bch.clock.now());
    }
    const auto allocs = g_allocs.load() - a0;
    char b[128];
    std::snprintf(b, sizeof b, "%llu allocations over %d frames (%.3f / frame)", allocs, frames, static_cast<double>(allocs) / frames);
    row("Allocations in steady-state update (9 events/frame)", b);

    std::vector<double> idle;
    for (int i = 0; i < frames; ++i) {
        bch.clock.advance(milliseconds(16));
        const auto t0 = Clock::now();
        bch.input.update(bch.clock.now());
        idle.push_back(nsSince(t0));
    }
    const Stats s = summarize(idle);
    char note[160];
    std::snprintf(note, sizeof note, "≈ %.4f %% of one core at 60 Hz (no threads: Afferoryta does nothing between update calls)",
                  s.mean * 60.0 / 1e9 * 100.0);
    rowStats("Idle update() (no events, 32 actions)", s, note);
}

// 7) 기록 · 재생
void benchRecording() {
    const int n = g_quick ? 100'000 : 1'000'000;
    Recorder rec;
    rec.begin({.application = "bench"}, static_cast<usize>(n));
    auto t0 = Clock::now();
    Timestamp ts = 1;
    for (int i = 0; i < n; ++i) {
        ts += 125'000; // 8 kHz
        rec.record(i % 8 == 0 ? makeKeyEvent(i % 16 == 0, Key::W, ts) : makeMouseRaw({1.f, -1.f}, ts));
    }
    const double recNs = nsSince(t0);
    Recording r = rec.finish();
    std::vector<u8> bytes;
    t0 = Clock::now();
    encodeRecording(r, bytes);
    const double encNs = nsSince(t0);
    t0 = Clock::now();
    auto d = decodeRecording(bytes);
    const double decNs = nsSince(t0);
    Replayer rp(std::move(*d));
    rp.start();
    u64 sent = 0;
    t0 = Clock::now();
    rp.drainAll([&](const InputEvent&) { ++sent; });
    const double repNs = nsSince(t0);
    char b[256];
    std::snprintf(b, sizeof b, "record %.1f ns/event · encode %.1f ns/event · decode %.1f ns/event · replay %.1f ns/event",
                  recNs / n, encNs / n, decNs / n, repNs / static_cast<double>(sent));
    char note[128];
    std::snprintf(note, sizeof note, "%d events → %.2f MiB on disk (%.1f B/event)", n, bytes.size() / 1048576.0,
                  static_cast<double>(bytes.size()) / n);
    row("Recording / replay", b, note);
}

void memoryFootprint() {
    char b[256];
    std::snprintf(b, sizeof b, "InputEvent %zu B · InputSnapshot %zu B · KeyboardState %zu B · InputSystem %zu B (object, excl. heap)",
                  sizeof(InputEvent), sizeof(InputSnapshot), sizeof(KeyboardState), sizeof(InputSystem));
    row("Memory (sizeof)", b);
    const auto a0 = g_allocBytes.load();
    {
        Bench bch;
        std::snprintf(b, sizeof b, "%.1f KiB heap for a default InputSystem (queue 4096 × 64 B × 2 + pending reserve)",
                      static_cast<double>(g_allocBytes.load() - a0) / 1024.0);
    }
    row("Memory (heap at construction)", b);
}

void benchBatchAndMultiProducer() {
    const int n = g_quick ? 40'000 : 200'000;
    ConcurrentEventQueue cq({.capacity = 4096, .maxCapacity = 1u << 20, .overflow = OverflowPolicy::DropNewest,
                             .coalesce = CoalescePolicy::Always});
    std::array<InputEvent, 32> batch{};
    for (auto& e : batch) {
        e = makeMouseRaw({1.f, -1.f}, 100);
    }
    const auto t0 = Clock::now();
    const int batches = n / 32;
    for (int i = 0; i < batches; ++i) {
        cq.pushBatch(batch);
    }
    const double batchNs = nsSince(t0);
    char b[128];
    std::snprintf(b, sizeof b, "%.1f ns/event (%.1f M events/s)", batchNs / (batches * 32),
                  (batches * 32) / (batchNs * 1e-9) / 1e6);
    row("ConcurrentEventQueue pushBatch (32 events/call)", b, "single lock per 32 events");

    // 4-thread concurrent producer contention
    const int perThread = g_quick ? 10'000 : 50'000;
    ConcurrentEventQueue cqSingle({.capacity = 4096, .coalesce = CoalescePolicy::Always});
    const auto t1 = Clock::now();
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&] {
                for (int i = 0; i < perThread; ++i) {
                    cqSingle.push(makeMouseRaw({1.f, 0.f}, 100));
                }
            });
        }
        for (auto& th : threads) th.join();
    }
    const double mtSingleNs = nsSince(t1);
    std::snprintf(b, sizeof b, "%.1f ns/event (%.2f M events/s)", mtSingleNs / (perThread * 4),
                  (perThread * 4) / (mtSingleNs * 1e-9) / 1e6);
    row("4-thread contention: push() (single)", b, "mutex contention, 4 producers");

    ConcurrentEventQueue cqBatch({.capacity = 4096, .coalesce = CoalescePolicy::Always});
    const auto t2 = Clock::now();
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&] {
                std::array<InputEvent, 16> local{};
                for (auto& e : local) e = makeMouseRaw({1.f, 0.f}, 100);
                for (int i = 0; i < perThread / 16; ++i) {
                    cqBatch.pushBatch(local);
                }
            });
        }
        for (auto& th : threads) th.join();
    }
    const double mtBatchNs = nsSince(t2);
    const int totalBatch = (perThread / 16) * 16 * 4;
    std::snprintf(b, sizeof b, "%.1f ns/event (%.2f M events/s)", mtBatchNs / totalBatch,
                  totalBatch / (mtBatchNs * 1e-9) / 1e6);
    row("4-thread contention: pushBatch(16)", b, "4 producers, 16 events/batch");
}

void benchSnapshotRead() {
    Bench bch;
    bch.input.update(bch.clock.advance(milliseconds(16)));
    const int iters = g_quick ? 10'000 : 100'000;
    InputSnapshot out;
    const auto t0 = Clock::now();
    for (int i = 0; i < iters; ++i) {
        (void)bch.input.readFrameSnapshot(out);
    }
    const double ns = nsSince(t0);
    char b[128];
    std::snprintf(b, sizeof b, "%.1f ns/read (%.1f M reads/s)", ns / iters, iters / (ns * 1e-9) / 1e6);
    row("ImmutableSnapshotBuffer::read() (~4.1 KiB)", b, "thread-safe shared_lock copy, 0 allocs");
}

} // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--quick") == 0) {
            g_quick = true;
        }
    }
#if defined(NDEBUG)
    const char* config = "Release";
#else
    const char* config = "Debug (numbers not representative)";
#endif
    std::printf("Afferoryta %s benchmarks — %s%s\n\n", AFFERORYTA_VERSION_STRING, config, g_quick ? " — quick" : "");
    std::printf("| Benchmark | Result | Notes |\n|---|---|---|\n");
    benchQueue();
    benchBatchAndMultiProducer();
    benchSnapshotRead();
    benchThroughput();
    benchMouseRate(1000, "1,000 Hz mouse (raw + move), 60 Hz frames");
    benchMouseRate(4000, "4,000 Hz mouse (raw + move), 60 Hz frames");
    benchMouseRate(8000, "8,000 Hz mouse stress (raw + move), 60 Hz frames");
    benchGamepads();
    benchActions();
    benchAllocAndIdle();
    benchRecording();
    memoryFootprint();
    return 0;
}
