// Offline only. Integer-valued synthetic inputs keep squared distances exact.
// No live virtual calls, side effects, or gameplay decisions on worker threads.
#define NOMINMAX
#include "native_jobs.hpp"
#include <algorithm>
#include <memory>
#include <cstdio>
#include <chrono>
using namespace bf2oe_jobs;
struct Person
{
    float x, y, z, r;
    unsigned side;
    bool eligible;
};
struct Snapshot
{
    Person people[128];
    unsigned count;
};
struct Job
{
    std::shared_ptr<const Snapshot> input;
    unsigned begin = 0, end = 0;
    uint64_t mask[16][2]{};
    bool execute(const std::atomic<bool> &stop)
    {
        if (!input || input->count > 128 || begin > end || end > input->count || end - begin > 16)
            return false;
        for (unsigned i = begin; i < end; ++i)
        {
            if (stop.load(std::memory_order_relaxed))
                return false;
            auto &a = input->people[i];
            if (!a.side || !(a.r > 0.1f))
                continue;
            for (unsigned j = 0; j < input->count; ++j)
            {
                auto &b = input->people[j];
                if (!b.eligible || a.side == b.side)
                    continue;
                float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
                if ((dz * dz + dx * dx) + dy * dy <= a.r * a.r)
                    mask[i - begin][j / 64] |= uint64_t(1) << (j % 64);
            }
        }
        return true;
    }
};
static uint64_t cycles()
{
    ULONG64 t;
    if (!QueryThreadCycleTime(GetCurrentThread(), &t))
        throw std::runtime_error("thread clock");
    return t;
}
static void check(const Job &job)
{
    const auto &s = *job.input;
    for (unsigned i = job.begin; i < job.end; ++i)
        for (unsigned j = 0; j < s.count; ++j)
        {
            auto a = s.people[i], b = s.people[j];
            double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
            bool hit = a.side && a.r > 0.1f && b.eligible && a.side != b.side && x * x + y * y + z * z <= a.r * a.r;
            if (hit != bool(job.mask[i - job.begin][j / 64] & (uint64_t(1) << (j % 64))))
                throw std::runtime_error("hearing mismatch");
        }
}
static void bench(FILE *f, unsigned count)
{
    Pool<Job> pool(2);
    constexpr unsigned runs = 600;
    double us[2][runs]{};
    uint64_t owner[2]{}, workers[2]{};
    unsigned used = 0, late = 0;
    Snapshot world{};
    world.count = count;
    unsigned rng = 173;
    auto value = [&]() {
        rng = 1664525 * rng + 1013904223;
        return float(rng >> 24);
    };
    for (unsigned rep = 0; rep < runs; rep++)
    {
        for (unsigned i = 0; i < count; ++i)
            world.people[i] = {value(), value(), value(), value(), (i % 2) + 1, i % 9 != 0};
        world.people[0] = {0, 0, 0, 5, 1, true};
        world.people[1] = {3, 4, 0, 0, 2, true};
        for (unsigned k = 0; k < 2; k++)
        {
            auto mode = (rep + k) % 2;
            Job results[8];
            auto w = pool.workerCycles(), c = cycles();
            auto t = std::chrono::steady_clock::now();
            auto snap = std::make_shared<const Snapshot>(world);
            auto stats = pool.ordered(
                8, results, [&](unsigned i) { return Job{snap, i * count / 8, (i + 1) * count / 8}; },
                mode ? pool.ownerShare(8) : 8);
            us[mode][rep] = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count();
            owner[mode] += cycles() - c;
            used += stats.used;
            late += stats.fallback;
            if (stats.rejected)
                throw std::runtime_error("rejected");
            while (pool.reap())
            {
                if (std::chrono::steady_clock::now() - t > std::chrono::seconds(2))
                    throw std::runtime_error("cancel timeout");
                SwitchToThread();
            }
            workers[mode] += pool.workerCycles() - w;
            for (unsigned i = 0; i < 8; ++i)
            {
                auto &result = results[i];
                if (result.input != snap || result.begin != i * count / 8 || result.end != (i + 1) * count / 8)
                    throw std::runtime_error("wrong source order");
                check(result);
            }
        }
    }
    if (used + late != runs * 5)
        throw std::runtime_error("missing work");
    auto owned = std::make_shared<const Snapshot>(world);
    auto old = pool.submit(Job{owned, 0, 1});
    pool.retire();
    Job stale;
    if (!old || pool.take(old, stale) != Poll::stale)
        throw std::runtime_error("retired map");
    for (unsigned m = 0; m < 2; m++)
    {
        std::sort(us[m], us[m] + runs);
        fprintf(f, "%u mode %u us %.2f %.2f %.2f cycles %llu %llu\n", count, m, us[m][299], us[m][569], us[m][593],
                owner[m], workers[m]);
    }
    fprintf(f, "ready %u fallback %u\n", used, late);
}
extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int)
{
    auto f = fopen("hearing.log", "w");
    if (!f)
        return;
    try
    {
        for (auto n : {32, 64, 128})
            bench(f, n);
        fprintf(f, "PASS\n");
    }
    catch (const std::exception &e)
    {
        fprintf(f, "FAIL %s\n", e.what());
    }
    fclose(f);
}
