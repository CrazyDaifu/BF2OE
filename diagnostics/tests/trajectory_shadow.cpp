#define NOMINMAX
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <windows.h>
using namespace std;
using Clock = chrono::steady_clock;
static void check(bool ok, const char *error)
{
    if (!ok)
        throw runtime_error(error);
}
struct Vec
{
    float x, y, z;
};
struct Aim
{
    float drag, unused, gravity, speed;
    double time;
    Vec rel, normal, targetV, shooterV, forward;
    uint32_t flag;
    double extreme;
    float angle, step;
    unsigned char options[8];
};
static_assert(sizeof(Aim) == 112 && offsetof(Aim, angle) == 0x60);
using Init = void *(__thiscall *)(Aim *);
using Set = bool(__thiscall *)(Aim *, const Vec *, const Vec *, const Vec *, void *, double);
using Solve = bool(__thiscall *)(Aim *, double, float, int, Vec *, Vec *, double *);
static Init init;
static Set target;
static Solve solve;
static thread_local double tick;
static thread_local unsigned reads;
#ifdef BF2OE_REVIEW_TRACE
#include <intrin.h>
static const void *integrationReturn;
static thread_local unsigned integrationReads;
#endif
static double __fastcall timer(void *)
{
#ifdef BF2OE_REVIEW_TRACE
    if (_ReturnAddress() == integrationReturn)
        ++integrationReads;
#endif
    ++reads;
    return tick;
}
// Only a synthetic timer and the original CRT _finite are needed on the selected paths.
static unsigned char* setup(const wchar_t* name)
{
    // Private, hash-pinned image. Do not invoke the bridge's entry point or service.
    auto base = (unsigned char *)LoadLibraryExW(name, nullptr, DONT_RESOLVE_DLL_REFERENCES);
    auto crt = LoadLibraryW(L".\\msvcr71.dll");
    check(base && crt, "references");
    auto finiteFn = GetProcAddress(crt, "_finite");
    check(finiteFn != nullptr, "_finite");
    DWORD old;
    check(VirtualProtect(base + 0x12b16c, 4, PAGE_READWRITE, &old), "test import");
    memcpy(base + 0x12b16c, &finiteFn, 4);
    check(VirtualProtect(base + 0x12b16c, 4, old, &old), "restore protection");
    static void *slots[] = {nullptr, nullptr, (void *)&timer};
    static auto table = slots;
    auto timerObject = &table;
    memcpy(base + 0x160e50, &timerObject, sizeof(timerObject));
    init = (Init)(base + 0x11e2f0);
    target = (Set)(base + 0x11e380);
    solve = (Solve)(base + 0x11ea00);
    return base;
}
struct Input
{
    Aim aim;
    double now, dt;
    float accuracy;
    int high;
    unsigned short cw;
    bool wantTime;
    unsigned mxcsr = 0x1f80;
};
struct Output
{
    Aim aim;
    Vec direction, point;
    double impact;
    unsigned calls, mx;
    unsigned short status, control;
    bool ok;
};
static void control(unsigned short cw)
{
    __asm { fnclex }
    __asm
    {
        fldcw cw
    }
}
static void evaluate(const Input &in, Output &out)
{
    out = {};
    out.aim = in.aim;
    tick = in.dt;
    reads = 0;
    control(in.cw);
    _mm_setcsr(in.mxcsr);
    out.ok =
        solve(&out.aim, in.now, in.accuracy, in.high, &out.direction, &out.point, in.wantTime ? &out.impact : nullptr);
    unsigned short sw, cw;
    __asm { fnstsw sw }
    __asm { fnstcw cw }
    out.status = sw;
    out.control = cw;
    out.mx = _mm_getcsr();
    out.calls = reads;
}
static vector<Input> fixtures()
{
    vector<Input> all;
    for (unsigned short cw : {0x7f, 0x27f, 0x37f})
    {
        control(cw);
        for (double dt : {1. / 30, 1. / 60})
            for (float speed : {0.f, 25.f, 199.999f, 200.f, 200.001f, 1000.f})
                for (float distance : {0.f, 12.f, 80.f, 300.f})
                    for (float drag : {0.f, .00015f})
                        for (int high : {0, 1})
                            for (int moving : {0, 1})
                            {
                                Input in = {};
                                init(&in.aim);
                                in.now = 30.125;
                                in.dt = dt;
                                in.cw = cw;
                                in.high = high;
                                in.accuracy = .5f;
                                in.wantTime = moving != 0;
                                in.aim.speed = speed;
                                in.aim.gravity = -9.81f;
                                in.aim.drag = drag;
                                Vec rel{distance, high ? 3.f : -1.f, distance * .2f},
                                    v{moving ? 3.f : 0.f, 0.f, moving ? -2.f : 0.f}, own{moving ? 1.f : 0.f, 0, 0};
                                check(target(&in.aim, &rel, &v, &own, nullptr, in.now), "set");
                                all.push_back(in);
                            }
    }
    return all;
}
// Compare the full numeric input, not padding or a resource address.
static bool sameInput(const Input &a, const Input &b)
{
    return !memcmp(&a.aim, &b.aim, sizeof(Aim)) && !memcmp(&a.now, &b.now, sizeof(double)) &&
           !memcmp(&a.dt, &b.dt, sizeof(double)) && !memcmp(&a.accuracy, &b.accuracy, sizeof(float)) &&
           a.high == b.high && a.cw == b.cw && a.wantTime == b.wantTime && a.mxcsr == b.mxcsr;
}
static bool equalResult(const Output &a, const Output &b)
{
    return !memcmp(&a.aim, &b.aim, sizeof(Aim)) && !memcmp(&a.direction, &b.direction, sizeof(Vec)) &&
           !memcmp(&a.point, &b.point, sizeof(Vec)) && !memcmp(&a.impact, &b.impact, 8) && a.calls == b.calls &&
           a.mx == b.mx && a.status == b.status && a.control == b.control && a.ok == b.ok;
}
struct Key
{
    unsigned map, life, sequence;
    bool operator==(Key b) const
    {
        return map == b.map && life == b.life && sequence == b.sequence;
    }
};
using Results = array<Output, 32>;
// One producer, one worker. Only the owner consumes or discards a completed slot.
// The fixture waits only to measure synchronous costs or drain after a failed poll.
class Lane
{
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    thread worker;
    atomic<bool> ready{false}, stop{false};
    array<Input, 32> inputs;
    Results results;
    Key key{};
    unsigned count = 0;
    bool split = false;
    atomic<unsigned> front{0}, back{0};
    void loop()
    {
        while (WaitForSingleObject(wake, INFINITE) == WAIT_OBJECT_0)
        {
            if (stop.load())
                return;
            if (split)
            {
                // A published suffix is immutable until the producer reclaims the whole slot.
                for (unsigned i = count; i > front.load(memory_order_acquire); --i)
                {
                    evaluate(inputs[i - 1], results[i - 1]);
                    back.store(i - 1, memory_order_release);
                }
            }
            else
                for (unsigned i = 0; i < count; i++)
                    evaluate(inputs[i], results[i]);
            ready.store(true, memory_order_release);
            ready.notify_one();
        }
    }

  public:
    Lane()
    {
        check(wake != nullptr, "wake");
        worker = thread([this] { loop(); });
    }
    ~Lane()
    {
        stop.store(true);
        SetEvent(wake);
        worker.join();
        CloseHandle(wake);
    }
    bool submit(Key k, const Input *source, unsigned n, bool share = false)
    {
        if (count || !n || n > inputs.size())
            return false;
        // Only the two positive, bounded test steps are admitted.
        for (unsigned i = 0; i < n; ++i)
            if (source[i].dt != 1. / 30 && source[i].dt != 1. / 60)
                return false;
        split = share;
        if (split)
        {
            front.store(0);
            back.store(n);
        }
        key = k;
        count = n;
        copy_n(source, n, inputs.data());
        ready.store(false, memory_order_release);
        check(SetEvent(wake) != 0, "wake failed");
        return true;
    }
    // Each result is copied into its own original index. Never mix solver histories.
    unsigned duplicates = 0, busy = 0, used = 0;
    void reclaim()
    {
        check(split && used <= count - back.load(), "suffix accounting");
        duplicates += count - back.load() - used;
        count = 0;
        used = 0;
    }
    unsigned distribute(Key k, const Input *source, unsigned n, Results &out)
    {
        check(n > 0 && n <= inputs.size(), "split size");
        if (count && ready.load(memory_order_acquire))
            reclaim();
        if (!submit(k, source, n, true))
        {
            ++busy;
            for (unsigned i = 0; i < n; ++i)
                evaluate(source[i], out[i]);
            return 0;
        }
        for (unsigned i = 0; i < n; ++i)
        {
            front.store(i + 1, memory_order_release);
            if (back.load(memory_order_acquire) <= i)
            {
                used = n - i;
                copy_n(results.data() + i, used, out.data() + i);
                return used;
            }
            evaluate(source[i], out[i]);
        }
        return 0;
    }
    void drain()
    {
        if (count)
        {
            wait();
            reclaim();
        }
    }
    uint64_t cycles()
    {
        ULONG64 result;
        check(QueryThreadCycleTime(worker.native_handle(), &result) != 0, "worker cycles");
        return result;
    }
    void wait()
    {
        ready.wait(false, memory_order_acquire);
    }
    bool take(Key k, Results &out, const Input *current = nullptr)
    {
        if (split || !count || !ready.load(memory_order_acquire))
            return false;
        bool accept = k == key;
        if (current)
            accept = accept && count == 1 && sameInput(inputs[0], *current);
        if (accept)
            copy_n(results.data(), count, out.data());
        count = 0;
        return accept;
    }
};
static void report(ofstream &log, vector<double> &v)
{
    sort(v.begin(), v.end());
    for (unsigned p : {50, 95, 99})
        log << " " << v[(v.size() * p - 1) / 100];
}
static void splitBench(ofstream &log, Lane &lane, const vector<Input> &timed, unsigned n, const char *name)
{
    constexpr unsigned batches = 256;
    vector<Results> baseline(batches), parallel(batches);
    vector<double> micros[2];
    unsigned taken = 0;
    uint64_t ownerCycles[2] = {}, remoteCycles[2] = {};
    auto owner = []() {
        ULONG64 v;
        check(QueryThreadCycleTime(GetCurrentThread(), &v) != 0, "owner cycles");
        return v;
    };
    micros[0].reserve(6 * batches);
    micros[1].reserve(6 * batches);
    lane.duplicates = lane.busy = 0;
    for (unsigned round = 0; round < 6; round++)
    {
        for (unsigned trial = 0; trial < 2; trial++)
        {
            bool split = (round + trial) % 2;
            auto beforeWorker = lane.cycles(), beforeOwner = owner();
            for (unsigned b = 0; b < batches; b++)
            {
                auto src = timed.data() + ((b * 37 + round * 13) % (timed.size() - n + 1));
                auto start = Clock::now();
                if (split)
                    taken += lane.distribute({5, round, b}, src, n, parallel[b]);
                else
                    for (unsigned j = 0; j < n; j++)
                        evaluate(src[j], baseline[b][j]);
                micros[split].push_back(chrono::duration<double, micro>(Clock::now() - start).count());
            }
            if (split)
                lane.drain();
            ownerCycles[split] += owner() - beforeOwner;
            remoteCycles[split] += lane.cycles() - beforeWorker;
        }
        for (unsigned b = 0; b < batches; b++)
            for (unsigned j = 0; j < n; j++)
                check(equalResult(baseline[b][j], parallel[b][j]), "split result");
    }
    log << name << " n=" << n << " remote=" << taken << "/" << 6 * batches * n << " duplicate=" << lane.duplicates
        << " busy=" << lane.busy;
    for (int k = 0; k < 2; k++)
    {
        double total = 0;
        for (double v : micros[k])
            total += v;
        log << (k ? " split " : " direct ") << total;
        report(log, micros[k]);
        log << " Mcycles=" << ownerCycles[k] * 1e-6 << "+" << remoteCycles[k] * 1e-6;
    }
    log << endl;
}
#include "vertical_trial.hpp"
static void run(ofstream &log)
{
    setup(L".\\aim.dll");
    auto all = fixtures();
    compareVertical(log, all);
    check(all.size() == 1152, "fixture count");
    // Check the step callback and absolute scale independently of solver parity.
    using Integral = void(__thiscall *)(Aim *, Vec, float, Vec *);
    auto integral = (Integral)((unsigned char *)GetModuleHandleW(L"aim.dll") + 0x11e520);
    Aim aim = {};
    Vec displacement = {};
    tick = 1. / 30;
    reads = 0;
    aim.gravity = -10;
    integral(&aim, Vec{10, 0, 0}, 1, &displacement);
    check(reads == 1 && fabs(displacement.x - 10) < .0001 && fabs(displacement.y + 5) < .0001 && displacement.z == 0,
          "analytic");
    integral(&aim, Vec{}, 1, &displacement);
    check(reads == 1 && !displacement.x && !displacement.y && !displacement.z, "zero velocity");
    Lane lane;
    Results expected = {}, received = {};
    unsigned ok = 0, failedChanged = 0, calls = 0, sequence = 0;
    for (size_t off = 0; off < all.size(); off += 32)
    {
        array<Input, 32> jobs;
        copy_n(all.data() + off, 32, jobs.data());
        for (int pass = 0; pass < 2; pass++)
        {
            Key key = {1, 1, ++sequence};
            check(lane.submit(key, jobs.data(), 32), "submit");
            for (unsigned j = 0; j < 32; j++)
            {
                auto &out = expected[j];
                evaluate(jobs[j], out);
                ok += out.ok;
                calls += out.calls;
                failedChanged += !out.ok && memcmp(&jobs[j].aim, &out.aim, sizeof(Aim)) != 0;
                check(out.control == jobs[j].cw, "control");
                // Carry prior state even after a failed solve.
                jobs[j].aim = out.aim;
                jobs[j].now += jobs[j].dt;
            }
            lane.wait();
            check(lane.take(key, received), "take");
            for (unsigned j = 0; j < 32; j++)
                check(equalResult(expected[j], received[j]), "differential");
            check(!lane.take(key, received), "duplicate");
        }
    }
    log << "solves=" << all.size() * 2 << " ok=" << ok << " failureMutations=" << failedChanged
        << " timerReads=" << calls << endl;
    check(ok && failedChanged && calls, "missing paths");
    Key original{1, 1, ++sequence};
    for (auto stale : {Key{2, 1, sequence}, Key{1, 2, sequence}, Key{1, 1, sequence + 1}})
    {
        check(lane.submit(original, all.data(), 1), "cancel submit");
        check(!lane.submit(original, all.data(), 1), "busy");
        lane.wait();
        check(!lane.take(stale, received) && !lane.take(original, received), "stale");
    }
    check(!lane.submit(original, all.data(), 33) && !lane.submit(original, all.data(), 0), "bounds");
    Input paused = all[1];
    paused.dt = 0;
    check(!lane.submit(original, &paused, 1), "zero step");
    // An angle mutation invalidates the snapshot even without a ticket change.
    Input changed = all[1];
    changed.aim.step = nextafterf(changed.aim.step, 1.f);
    check(lane.submit(original, &all[1], 1), "changed input submit");
    lane.wait();
    check(!lane.take(original, received, &changed), "stale angle");
    // Inputs in the timing set have a nonzero horizontal distance and projectile speed.
    vector<Input> timed;
    for (const auto &in : all)
        if (in.cw == 0x27f && in.aim.speed && in.aim.rel.x)
            timed.push_back(in);
    for (unsigned qty : {1, 8, 32})
    {
        vector<double> times[2];
        for (unsigned rep = 0; rep < 600; rep++)
        {
            const Input *src = timed.data() + ((rep * 37) % (timed.size() - qty + 1));
            for (unsigned turn = 0; turn < 2; turn++)
            {
                bool remote = (rep + turn) % 2;
                Key key = {2, 2, ++sequence};
                auto start = Clock::now();
                if (remote)
                {
                    check(lane.submit(key, src, qty), "bench submit");
                    lane.wait();
                    check(lane.take(key, received), "bench take");
                }
                else
                    for (unsigned j = 0; j < qty; j++)
                        evaluate(src[j], expected[j]);
                times[remote].push_back(chrono::duration<double, micro>(Clock::now() - start).count() / qty);
            }
            for (unsigned j = 0; j < qty; j++)
                check(equalResult(expected[j], received[j]), "timed result");
        }
        log << "batch=" << qty << " inline_us";
        report(log, times[0]);
        log << " roundtrip_us";
        report(log, times[1]);
        log << endl;
    }
    // Synthetic lead: perform independent original solves on the owner before consuming.
    for (unsigned lead : {0, 1, 4, 16})
    {
        unsigned hits = 0;
        for (unsigned rep = 0; rep < 600; rep++)
        {
            auto &in = timed[(rep * 37) % timed.size()];
            Key key = {3, 1, ++sequence};
            check(lane.submit(key, &in, 1), "lead");
            for (unsigned j = 0; j < lead; j++)
                evaluate(timed[(rep + j + 1) % timed.size()], expected[1]);
            bool hit = lane.take(key, received, &in);
            hits += hit;
            evaluate(in, expected[0]);
            if (!hit)
            {
                lane.wait();
                check(!lane.take({0, 0, 0}, received), "late");
            }
            else
                check(equalResult(received[0], expected[0]), "lead result");
        }
        log << "lead=" << lead << " ready=" << hits << "/600" << endl;
    }
    vector<Input> shortRange;
    for (const auto &in : timed)
        if (in.aim.rel.x <= 80 && !in.high && in.aim.speed >= 199 && in.dt == 1. / 30)
            shortRange.push_back(in);
    check(shortRange.size() >= 32 && timed.size() >= 32, "benchmark coverage");
    for (unsigned n : {2, 8, 16, 32})
    {
        splitBench(log, lane, timed, n, "mixed");
        splitBench(log, lane, shortRange, n, "short");
    }
    check(lane.submit({4, 1, ++sequence}, timed.data(), 32), "stop pending");
}
#ifdef BF2OE_REVIEW_TRACE
#include "review_plan.hpp"
#elif defined(BF2OE_LEAD_TRACE)
#include "lead_trace.hpp"
#endif
extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int)
{
    ofstream log("result");
    try
    {
#ifdef BF2OE_REVIEW_TRACE
        runReview(log);
#elif defined(BF2OE_LEAD_TRACE)
        runLead(log);
#else
        run(log);
#endif
        log << "PASS" << endl;
    }
    catch (const exception &e)
    {
        log << e.what() << endl;
    }
}
