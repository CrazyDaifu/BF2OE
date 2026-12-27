#pragma once
#include "../../work/parallel-jobs/native_jobs.hpp"
#include <emmintrin.h>
#include <memory>
#include <numeric>
#include <string>
using namespace bf2oe_jobs;

static void ensure(bool condition, const char *name)
{
    if (!condition)
        throw runtime_error(name);
}
using TrialClock = chrono::steady_clock;
static double elapsed(TrialClock::time_point t)
{
    return chrono::duration<double, micro>(TrialClock::now() - t).count();
}
static uint64_t ownerCycles()
{
    ULONG64 v;
    ensure(QueryThreadCycleTime(GetCurrentThread(), &v) != 0, "owner cycles");
    return v;
}
struct FloatingScope
{
    alignas(16) unsigned char env[512];
    explicit FloatingScope(unsigned short cw)
    {
        auto p = env;
        __asm {
            mov eax,p
            fxsave [eax]
        }
        __asm { fninit }
        setCW(cw);
        _mm_setcsr(0x1f80);
    }
    ~FloatingScope()
    {
        auto p = env;
        __asm {
            mov eax,p
            fxrstor [eax]
        }
    }
};

struct Segment
{
    double a[3], b[3];
};
struct Bounds
{
    double lo[3], hi[3];
    bool touches(const Segment &r) const
    {
        double first = 0, last = 1;
        for (int k = 0; k < 3; k++)
        {
            double delta = r.b[k] - r.a[k];
            if (delta == 0)
            {
                if (r.a[k] < lo[k] || r.a[k] > hi[k])
                    return false;
            }
            else
            {
                double u = (lo[k] - r.a[k]) / delta, v = (hi[k] - r.a[k]) / delta;
                if (v < u)
                    swap(u, v);
                first = max(first, u);
                last = min(last, v);
                if (first > last)
                    return false;
            }
        }
        return true;
    }
};
struct Geometry
{
    vector<Bounds> boxes;
    vector<Segment> rays;
};
struct Index
{
    struct Node
    {
        Bounds box;
        unsigned begin, end, left, right;
    };
    vector<Node> nodes;
    vector<unsigned> ids;
    unsigned build(const Geometry &g, unsigned start, unsigned end, const atomic<bool> &stop)
    {
        if (stop.load())
            throw runtime_error("retired index");
        auto box = g.boxes[ids[start]];
        for (unsigned i = start + 1; i < end; i++)
            for (int k = 0; k < 3; k++)
            {
                box.lo[k] = min(box.lo[k], g.boxes[ids[i]].lo[k]);
                box.hi[k] = max(box.hi[k], g.boxes[ids[i]].hi[k]);
            }
        unsigned here = unsigned(nodes.size());
        nodes.push_back({box, start, end, 0, 0});
        if (end - start > 8)
        {
            int axis = 0;
            for (int k = 1; k < 3; k++)
                if (box.hi[k] - box.lo[k] > box.hi[axis] - box.lo[axis])
                    axis = k;
            auto mid = start + (end - start) / 2;
            nth_element(ids.begin() + start, ids.begin() + mid, ids.begin() + end, [&](unsigned a, unsigned b) {
                auto &x = g.boxes[a];
                auto &y = g.boxes[b];
                return x.lo[axis] + x.hi[axis] < y.lo[axis] + y.hi[axis];
            });
            auto l = build(g, start, mid, stop), r = build(g, mid, end, stop);
            nodes[here].left = l;
            nodes[here].right = r;
        }
        return here;
    }
    void visit(const Geometry &g, unsigned node, const Segment &ray, vector<unsigned> &hits) const
    {
        const auto &x = nodes[node];
        if (!x.box.touches(ray))
            return;
        if (x.right)
        {
            visit(g, x.left, ray, hits);
            visit(g, x.right, ray, hits);
        }
        else
            for (auto i = x.begin; i < x.end; i++)
                if (g.boxes[ids[i]].touches(ray))
                    hits.push_back(ids[i]);
    }
};
struct ClipInput
{
    unsigned short frames, cw;
    unsigned char precision;
    Read rot, pos;
    vector<Bone> bones;
    vector<vector<char>> data;
};
struct TrialJob
{
    shared_ptr<const ClipInput> clip;
    shared_ptr<const Geometry> geometry;
    shared_ptr<const Index> index;
    unsigned begin = 0, end = 0;
    // Each submission starts with empty, private output vectors.
    vector<Pose> decoded;
    vector<unsigned> candidates;
    bool execute(const atomic<bool> &cancel)
    {
        FloatingScope scope(clip ? clip->cw : 0x27f);
        if (clip)
        {
            // Verified read-only channel helpers from the isolated fixture image.
            const size_t count = clip->bones.size();
            Clip local{clip->frames, 0, clip->precision, const_cast<Bone *>(clip->bones.data())};
            decoded.resize(count * clip->frames);
            for (unsigned f = 0; f < clip->frames; f++)
            {
                if (cancel.load(memory_order_relaxed))
                    return false;
                for (unsigned j = 0; j < count; j++)
                {
                    auto &value = decoded[f * count + j];
                    clip->rot(&local, j, f, value.q);
                    clip->pos(&local, j, f, value.p);
                }
            }
        }
        else if (!index)
        {
            auto tree = make_shared<Index>();
            tree->ids.resize(geometry->boxes.size());
            iota(tree->ids.begin(), tree->ids.end(), 0u);
            tree->build(*geometry, 0, unsigned(tree->ids.size()), cancel);
            index = tree;
        }
        else
        {
            for (unsigned i = begin; i < end; i++)
            {
                if (cancel.load(memory_order_relaxed))
                    return false;
                size_t start = candidates.size();
                index->visit(*geometry, 0, geometry->rays[i], candidates);
                sort(candidates.begin() + start, candidates.end());
                candidates.push_back(UINT32_MAX);
            }
        }
        return true;
    }
};
using TrialPool = Pool<TrialJob>;
static void waitDone(TrialPool &pool, Ticket ticket, TrialJob &result)
{
    // Offline throughput barrier only. Deadline trials never use this call.
    auto start = TrialClock::now();
    Poll poll;
    while ((poll = pool.take(ticket, result)) == Poll::pending)
    {
        ensure(elapsed(start) < 5000000, "worker timeout");
        SwitchToThread();
    }
    ensure(poll == Poll::ready, "missing job");
    ensure(pool.take(ticket, result) == Poll::stale, "duplicate result");
}
struct ParallelStudy
{
    vector<TrialJob> anim, queries;
    vector<vector<Pose>> original;
    size_t copied = 0;
    double copyUs = 0;
    template <class Direct>
    void addClip(Clip clip, const vector<vector<char>> &store, const vector<Bone> &bones, Read rot, Read pos,
                 Direct direct, unsigned short cw)
    {
        auto start = TrialClock::now();
        auto snapshot = make_shared<ClipInput>();
        snapshot->frames = clip.frames;
        snapshot->precision = clip.precision;
        snapshot->cw = cw;
        snapshot->rot = rot;
        snapshot->pos = pos;
        snapshot->bones = bones;
        snapshot->data = store;
        for (size_t i = 0; i < bones.size(); i++)
        {
            snapshot->bones[i].data = snapshot->data[i].data();
            copied += sizeof(Bone) + store[i].size();
        }
        TrialJob job;
        job.clip = snapshot;
        anim.push_back(move(job));
        copyUs += elapsed(start);
        vector<Pose> ref(clip.frames * bones.size() * 5);
        size_t j = 0;
        for (int f = 0; f < clip.frames; f++)
            for (float t : {0.f, .125f, .5f, .875f, 1.f})
            {
                direct(ref.data() + j, f, t);
                j += bones.size();
            }
        original.push_back(move(ref));
    }
    void prepareGeometry(TrialPool &pool, ofstream &log)
    {
        FloatingScope scope(0x27f);
        ifstream input("bounds", ios::binary);
        uint32_t sizes[2] = {};
        input.read((char *)sizes, 8);
        ensure(input && sizes[0] && sizes[0] <= 100000 && sizes[1] == 2048, "bounds dimensions");
        auto g = make_shared<Geometry>();
        g->boxes.resize(sizes[0]);
        g->rays.resize(sizes[1]);
        input.read((char *)g->boxes.data(), sizes[0] * sizeof(Bounds));
        input.read((char *)g->rays.data(), sizes[1] * sizeof(Segment));
        ensure(bool(input), "bounds input");
        TrialJob job, result;
        job.geometry = g;
        auto start = TrialClock::now();
        auto ticket = pool.submit(move(job));
        ensure(bool(ticket), "index submission");
        waitDone(pool, ticket, result);
        log << "bounds=" << sizes[0] << " build_us=" << elapsed(start) << " index_bytes="
            << result.index->nodes.capacity() * sizeof(Index::Node) + result.index->ids.capacity() * 4 << endl;
        size_t total = 0;
        double scanUs = 0;
        for (unsigned i = 0; i < sizes[1]; i += 128)
        {
            TrialJob batch;
            batch.begin = i;
            batch.end = i + 128;
            batch.geometry = g;
            batch.index = result.index;
            queries.push_back(batch);
            auto q = pool.submit(move(batch));
            vector<unsigned> expected;
            auto scan = TrialClock::now();
            for (unsigned k = i; k < i + 128; k++)
            {
                for (unsigned id = 0; id < sizes[0]; id++)
                    if (g->boxes[id].touches(g->rays[k]))
                        expected.push_back(id);
                expected.push_back(UINT32_MAX);
            }
            scanUs += elapsed(scan);
            vector<unsigned> oracle(expected.size());
            input.read((char *)oracle.data(), oracle.size() * sizeof(unsigned));
            ensure(input && oracle == expected, "NumPy slab comparison");
            TrialJob finished;
            waitDone(pool, q, finished);
            ensure(finished.candidates == expected, "candidate order");
            total += expected.size() - 128;
        }
        ensure(input.peek() == EOF, "extra candidates");
        log << "ordered 2048 rays, hits=" << total << " scan_us=" << scanUs << endl;
    }
    void runChecks(ofstream &, unsigned short);
};
static void sameJob(const TrialJob &a, const TrialJob &b)
{
    ensure(a.clip == b.clip && a.index == b.index && a.begin == b.begin && a.end == b.end, "wrong result owner");
    ensure(a.candidates == b.candidates && a.decoded.size() == b.decoded.size(), "batch result");
    if (!a.decoded.empty())
        ensure(!memcmp(a.decoded.data(), b.decoded.data(), a.decoded.size() * sizeof(Pose)), "decoded bit drift");
}

static void benchmark(ofstream &log, TrialPool &pool, unsigned workers, const char *label, const vector<TrialJob> &jobs)
{
    const unsigned count = unsigned(jobs.size());
    ensure(count >= 2 && count <= 32, "job count");
    atomic<bool> no{false};
    vector<TrialJob> expected = jobs;
    for (auto &j : expected)
        ensure(j.execute(no), "direct");
    struct Metrics
    {
        vector<double> times;
        unsigned used = 0, fallback = 0, dropped = 0;
        uint64_t owner = 0, worker = 0;
    } metrics[3];
    constexpr unsigned rounds = 96;
    for (unsigned rep = 0; rep < rounds; rep++)
    {
        // Rotate treatment order and the start of each batch, preserving the same inputs.
        for (unsigned k = 0; k < 3; k++)
        {
            const unsigned mode = (rep + k) % 3;
            auto &m = metrics[mode];
            const unsigned local = mode == 0 ? count : (mode == 1 ? 1 : pool.ownerShare(count));
            vector<TrialJob> results(count);

            auto w = pool.workerCycles(), c = ownerCycles();
            auto begin = TrialClock::now();
            auto stats =
                pool.ordered(count, results.data(), [&](unsigned i) { return jobs[(i + rep) % count]; }, local);
            m.used += stats.used;
            m.fallback += stats.fallback;
            m.dropped += stats.rejected;
            auto wall = elapsed(begin);
            m.owner += ownerCycles() - c;
            // Drain for this measurement only. The owner never waits for a late result.
            while (pool.reap())
            {
                ensure(elapsed(begin) < 5000000, "cancel timeout");
                SwitchToThread();
            }
            m.worker += pool.workerCycles() - w;
            m.times.push_back(wall);
            for (unsigned i = 0; i < count; i++)
                sameJob(expected[(i + rep) % count], results[i]);
        }
    }
    for (unsigned mode = 0; mode < 3; mode++)
    {
        auto &m = metrics[mode];
        unsigned submitted = mode == 0 ? 0 : (mode == 1 ? count - 1 : count - pool.ownerShare(count));
        ensure(m.used + m.fallback + m.dropped == rounds * submitted, "task accounting");
        sort(m.times.begin(), m.times.end());
        const char *names[] = {"direct", "allTail", "split"};
        log << label << " workers=" << workers << " policy=" << names[mode] << " ready=" << m.used
            << " fallback=" << m.fallback << " dropped=" << m.dropped << " wall_us_p50_p95_p99=";
        for (unsigned p : {50, 95, 99})
            log << m.times[(p * rounds - 1) / 100] << ",";
        log << " Mcycles_owner_worker=" << m.owner / 1.e6 << "," << m.worker / 1.e6 << endl;
    }
}
struct TestWork
{
    unsigned value = 0;
    shared_ptr<unsigned> owned;
    atomic<bool> *entered = nullptr;
    bool execute(const atomic<bool> &cancel)
    {
        if (value == 42)
            throw runtime_error("intentional");
        if (entered)
        {
            entered->store(true);
            auto start = TrialClock::now();
            while (!cancel.load() && elapsed(start) < 2000000)
                SwitchToThread();
        }
        return true;
    }
};
static void testLifecycle()
{
    atomic<bool> entered{false};
    Pool<TestWork, 2> pool(1);
    auto payload = make_shared<unsigned>(13);
    weak_ptr<unsigned> watch = payload;
    auto first = pool.submit({1, move(payload), &entered});
    auto start = TrialClock::now();
    while (!entered.load())
        ensure(elapsed(start) < 1000000, "not started");
    auto next = pool.submit({2});
    TestWork out, rejected{3, make_shared<unsigned>(99)};
    ensure(first && next && !pool.submit(move(rejected)) && rejected.owned && *rejected.owned == 99, "full");
    ensure(pool.take(first, out) == Poll::pending, "must not block");
    pool.retire();
    ensure(pool.take(first, out) == Poll::stale && pool.take(next, out) == Poll::stale, "epoch");
    while (pool.reap())
        ensure(elapsed(start) < 1000000, "retire delay");
    ensure(watch.expired(), "resource retained");
    for (unsigned i = 0; i < 10000; i++)
    {
        auto id = pool.submit({i});
        ensure(bool(id) && pool.take(first, out) == Poll::stale, "old token");
        Poll status;
        while ((status = pool.take(id, out)) == Poll::pending)
            SwitchToThread();
        ensure(i == 42 ? status == Poll::failed : status == Poll::ready && out.value == i, "wrap or failure");
        ensure(pool.take(id, out) == Poll::stale, "single consume");
        if (i % 17 == 0)
            pool.retire();
    }
    // Repeatedly reuse a tiny pool without draining between maps.
    for (unsigned i = 0; i < 1500; i++)
    {
        TestWork result[2];
        auto f = [&](unsigned j) { return TestWork{100 + i * 2 + j}; };
        auto stats = pool.ordered(2, result, f, 0);
        ensure(stats.used + stats.fallback + stats.rejected == 2 && result[0].value == 100 + i * 2 &&
                   result[1].value == 101 + i * 2,
               "mixed epoch result");
        pool.retire();
    }
    while (pool.reap())
        SwitchToThread();
    bool failed = false;
    try
    {
        TestWork results[2];
        pool.ordered(2, results, [](unsigned i) { return TestWork{i == 0 ? 42u : 10u}; }, 1);
    }
    catch (const runtime_error &)
    {
        failed = true;
    }
    ensure(failed, "owner failure not reported");
    while (pool.reap())
        SwitchToThread();
    entered = false;
    ensure(bool(pool.submit({9, {}, &entered})), "close");
    start = TrialClock::now();
    while (!entered.load())
        ensure(elapsed(start) < 1000000, "close while running");
}
void ParallelStudy::runChecks(ofstream &log, unsigned short cw)
{
    if (cw == 0x7f)
    {
        testLifecycle();
        log << "lifecycle PASS: cancellation, failure, saturation, reuse and retirement" << endl;
    }
    {
        TrialPool pool(2);
        prepareGeometry(pool, log);
        vector<Ticket> ids;
        for (auto job : anim)
            ids.push_back(pool.submit(move(job)));
        size_t poses = 0;
        for (size_t i = 0; i < ids.size(); i++)
        {
            TrialJob answer;
            waitDone(pool, ids[i], answer);
            auto count = answer.clip->bones.size();
            size_t k = 0;
            for (unsigned f = 0; f < answer.clip->frames; f++)
                for (float t : {0.f, .125f, .5f, .875f, 1.f})
                {
                    for (size_t j = 0; j < count; j++)
                    {
                        auto &a = answer.decoded[f * count + j];
                        auto &b = answer.decoded[((f + 1) % answer.clip->frames) * count + j];
                        Pose out;
                        interpolate(out, {a, b, t});
                        ensure(!memcmp(&out, &original[i][k++], sizeof out), "native sample mismatch");
                    }
                }
            poses += k;
        }
        log << "parallel exact " << poses << " cw=" << hex << cw << dec << " snapshot_bytes=" << copied
            << " copy_us=" << copyUs << endl;
    }
    if (cw != 0x27f)
        return;
    vector<TrialJob> mixed;
    for (size_t i = 0; i < queries.size(); i++)
    {
        mixed.push_back(queries[i]);
        if (i < anim.size())
            mixed.push_back(anim[i]);
    }
    for (unsigned workers : {1, 2, 4})
    {
        TrialPool trial(workers);
        vector<TrialJob> tinyJobs{queries[0], queries[1]};
        tinyJobs[0].end = 1;
        tinyJobs[1].end = tinyJobs[1].begin + 1;
        benchmark(log, trial, workers, "twoRays", tinyJobs);
        // Eight disjoint jobs from a common ray prefix, with identical inputs per policy.
        for (unsigned width : {2, 8, 32, 64})
        {
            vector<TrialJob> batch(8, queries.front());
            for (unsigned i = 0; i < batch.size(); ++i)
            {
                batch[i].begin = i * width;
                batch[i].end = (i + 1) * width;
            }
            auto label = std::string("rays") + std::to_string(width * 8);
            benchmark(log, trial, workers, label.c_str(), batch);
        }
        benchmark(log, trial, workers, "animation", anim);
        benchmark(log, trial, workers, "spatial", queries);
        benchmark(log, trial, workers, "mixed", mixed);
        unsigned short checkCW;
        __asm {fnstcw checkCW}
        ensure(checkCW == cw, "caller control word");
    }
}
