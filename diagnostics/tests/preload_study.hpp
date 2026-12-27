#pragma once
#include "../../work/parallel-jobs/pose_preload.hpp"
#include <chrono>
using namespace bf2oe_jobs;
namespace pre = bf2oe_jobs::animation;

static void expectPre(bool ok, const char *detail)
{
    if (!ok)
        throw runtime_error(detail);
}
using PreClock = chrono::steady_clock;
static double preUs(PreClock::time_point t)
{
    return chrono::duration<double, micro>(PreClock::now() - t).count();
}
template <class Cache> static Poll awaitForTest(Cache &cache, pre::Handle h)
{
    auto start = PreClock::now();
    for (;;)
    {
        auto state = cache.poll(h);
        if (state != Poll::pending)
            return state;
        expectPre(preUs(start) < 3000000, "publish timeout");
        SwitchToThread();
    }
}
template <class Cache> static void collectForTest(Cache &cache)
{
    auto start = PreClock::now();
    while (cache.maintain())
    {
        expectPre(preUs(start) < 3000000, "retirement timeout");
        SwitchToThread();
    }
    expectPre(cache.bytes() == 0, "leaked clip payload");
}
static atomic<bool> blockDecode{false}, enteredDecode{false}, leftGate{false};
struct HeldDecode : pre::Decode
{
    bool execute(const atomic<bool> &cancel)
    {
        if (blockDecode.load() && !enteredDecode.exchange(true))
        {
            auto start = PreClock::now();
            // Deliberately ignore cancellation until the owner has completed its fallback.
            while (blockDecode.load() && preUs(start) < 2000000)
                SwitchToThread();
            leftGate = true;
            // Model work already past the last cancellation check: a successful
            // old result must remain invisible even if its replacement is live.
            const atomic<bool> never{false};
            return pre::Decode::execute(never);
        }
        return pre::Decode::execute(cancel);
    }
};
static unsigned long long currentCycles()
{
    ULONG64 v;
    expectPre(QueryThreadCycleTime(GetCurrentThread(), &v) != 0, "cycle counter");
    return v;
}

struct PreloadStudy
{
    ifstream raw{"raw", ios::binary};
    pre::Cache<16> cache{2, 2 * 1024 * 1024};
    unsigned long long initial = cache.workerCycles();
    size_t exact = 0, root = 0, peak = 0;
    vector<double> loadTimes, readyTimes, timing[2];
    uint64_t cycles[2] = {}, ownerLoad = 0;
    unsigned firstReady = 0;
    static unsigned id(const vector<unsigned char> &file, unsigned j)
    {
        return pre::word(file.data() + 6 + j * 2);
    }
    template <class Direct>
    static void lifecycle(ofstream &log, pre::Identity key, const vector<unsigned char> &bytes, Direct direct)
    {
        pre::Cache<2, HeldDecode> c(1, 1024 * 1024);
        unsigned bone = id(bytes, 0);
        expectPre(bone != 0, "test needs non-root track");
        pre::Frame a{}, b{};
        vector<Pose> reference(key.count), actual(key.count);
        direct(reference.data(), 0, .5f);
        blockDecode = true;
        enteredDecode = false;
        leftGate = false;
        auto rawCopy = bytes;
        auto old = c.begin(key, rawCopy.data(), rawCopy.size());
        fill(rawCopy.begin(), rawCopy.end(), 0);
        expectPre(c.publish(old, key), "first publication");
        auto start = PreClock::now();
        while (!enteredDecode)
            expectPre(preUs(start) < 1000000, "worker did not start");
        auto charge = c.bytes();
        expectPre(charge == bytes.size() + key.count * key.frames * sizeof(pre::Frame), "charge mismatch");
        auto other = key;
        other.resource++;
        auto waiting = c.begin(other, bytes.data(), bytes.size());
        auto extra = other;
        extra.resource++;
        expectPre(old && waiting && !c.begin(extra, bytes.data(), bytes.size()), "full queue");
        start = PreClock::now();
        if (!c.pair(old, key, bone, 0, 0, 1, a, b))
            direct(actual.data(), 0, .5f);
        else
            throw runtime_error("published a partial table");
        double fallback = preUs(start);
        expectPre(!memcmp(actual.data(), reference.data(), key.count * sizeof(Pose)), "cold fallback");
        c.release(old);
        start = PreClock::now();
        c.retire();
        double retire = preUs(start);
        expectPre(c.poll(old) == Poll::stale && c.poll(waiting) == Poll::stale && c.bytes() == 2 * charge,
                  "pending bytes must survive while the reader is blocked");
        expectPre(!c.begin(key, bytes.data(), bytes.size()), "busy old epoch");
        expectPre(!leftGate.load() && blockDecode.load(), "retirement waited");
        blockDecode = false;
        collectForTest(c);
        // A new generation with the exact same identity, but a changed first signed sample.
        auto modified = bytes;
        modified[11 + 2 * key.count + 6] ^= 1;
        // A new map can submit the same address before a cancelled worker returns.
        blockDecode = true;
        enteredDecode = false;
        leftGate = false;
        auto late = c.begin(key, bytes.data(), bytes.size());
        expectPre(c.publish(late, key), "old generation");
        start = PreClock::now();
        while (!enteredDecode)
            expectPre(preUs(start) < 1000000, "late worker");
        c.retire();
        auto changed = c.begin(key, modified.data(), modified.size());
        fill(modified.begin(), modified.end(), 0);
        c.release(old);
        expectPre(!c.publish(late, key) && !c.publish(old, key) && !c.pair(changed, key, bone, 0, 0, 1, a, b),
                  "early publication");
        expectPre(c.publish(changed, key) && !leftGate.load() && c.poll(changed) == Poll::pending, "overlap blocked");
        blockDecode = false;
        expectPre(awaitForTest(c, changed) == Poll::ready && c.pair(changed, key, bone, 0, 0, 1, a, b), "replacement");
        expectPre(c.poll(late) == Poll::stale, "old table replaced a newer generation");
        auto prev = a;
        auto fresh = c.begin(key, bytes.data(), bytes.size());
        expectPre(c.publish(fresh, key) && !c.pair(changed, key, bone, 0, 0, 1, a, b) &&
                      awaitForTest(c, fresh) == Poll::ready && c.pair(fresh, key, bone, 0, 0, 1, a, b) &&
                      memcmp(&a, &prev, sizeof a),
                  "stale generation");
        c.maintain();
        expectPre(c.bytes() == charge - bytes.size(), "compressed source retained");
        auto wrong = key;
        wrong.mapping++;
        expectPre(!c.pair(fresh, wrong, bone, 0, 0, 1, a, b) && !c.pair(fresh, key, bone + 1, 0, 0, 1, a, b) &&
                      !c.pair(fresh, key, 0, 0, 0, 1, a, b) && !c.pair(fresh, key, bone, 0, 0, key.frames, a, b),
                  "identity bounds");
        auto cw = pre::controlWord();
        setCW(cw == 0x27f ? 0x37f : 0x27f);
        bool wrongControl = c.pair(fresh, key, bone, 0, 0, 1, a, b);
        setCW(cw);
        expectPre(!wrongControl, "precision change");
        expectPre(!c.begin(key, nullptr, 0) && c.poll(fresh) == Poll::stale, "invalid replacement");
        auto invalid = c.begin(key, bytes.data(), bytes.size());
        expectPre(!c.publish(invalid, wrong) && !c.publish(invalid, key), "identity changed before publication");
        collectForTest(c);
        for (int problem = 0; problem < 5; problem++)
        {
            auto bad = bytes;
            size_t first = 11 + key.count * 2;
            if (problem == 0)
                bad.pop_back();
            if (problem == 1)
                bad[first + 4] = 0;
            if (problem == 2)
                bad[first + 5] = 0;
            if (problem == 3)
                bad.push_back(0);
            if (problem == 4)
            {
                bad[8] = bad[6];
                bad[9] = bad[7];
            }
            auto h = c.begin(key, bad.data(), bad.size());
            expectPre(h && c.publish(h, key) && awaitForTest(c, h) == Poll::failed && c.bytes() == 0,
                      "invalid BAF accepted");
        }
        pre::Cache<2> bounded(1, charge);
        expectPre(bool(bounded.begin(key, bytes.data(), bytes.size())) &&
                      !bounded.begin(other, bytes.data(), bytes.size()),
                  "budget");
        bounded.retire();
        collectForTest(bounded);
        for (unsigned i = 0; i < 512; i++)
        {
            auto token = c.begin(key, bytes.data(), bytes.size());
            if (i % 8 == 0)
                expectPre(token && c.publish(token, key) && awaitForTest(c, token) == Poll::ready, "map load");
            c.retire();
            expectPre(c.poll(token) == Poll::stale, "post map read");
            if (i % 8 == 7)
                collectForTest(c);
        }
        collectForTest(c);
        log << "held fallback_us=" << fallback << " retire_us=" << retire << " cycles=512 reclaimed=" << c.bytes()
            << endl;
    }

    template <class Direct>
    void test(ofstream &log, ofstream &tables, unsigned number, Clip &clip, const vector<Bone> &bones, Read rot,
              Read pos, Direct direct, unsigned short cw)
    {
        unsigned size = 0;
        raw.read((char *)&size, 4);
        expectPre(raw && size >= 16 && size <= 4000000, "raw length");
        vector<unsigned char> file(size);
        raw.read((char *)file.data(), size);
        expectPre(bool(raw), "raw body");
        const unsigned count = unsigned(bones.size());
        pre::Identity key{number, 1000 + number, 2000 + number, clip.frames, count, clip.precision};
        if (number == 1)
            lifecycle(log, key, file, direct);
        auto owner = currentCycles();
        auto start = PreClock::now();
        auto token = cache.begin(key, file.data(), size);
        expectPre(cache.publish(token, key), "publication");
        loadTimes.push_back(preUs(start));
        ownerLoad += currentCycles() - owner;
        expectPre(bool(token), "load admission");
        firstReady += cache.poll(token) == Poll::ready;
        expectPre(awaitForTest(cache, token) == Poll::ready, "decode");
        readyTimes.push_back(preUs(start));
        peak = max(peak, cache.bytes());
        vector<Pose> reference(count);
        vector<pre::Frame> dense(clip.frames * count);
        for (unsigned f = 0; f < clip.frames; f++)
        {
            for (unsigned j = 0; j < count; j++)
            {
                auto bone = id(file, j);
                pre::Frame a{}, b{}, native{};
                bool ready = cache.pair(token, key, bone, j, f, (f + 1) % clip.frames, a, b);
                rot(&clip, j, f, native.q);
                pos(&clip, j, f, native.p);
                expectPre(ready == bool(bone), "eligibility");
                if (!bone)
                {
                    root++;
                    a = native;
                }
                expectPre(!memcmp(&a, &native, sizeof a), "signed channel mismatch");
                dense[f * count + j] = a;
            }
        }
        if (number <= 3)
            for (unsigned f = 0; f < 2; f++)
                tables.write((char *)&dense[f * count], 8 * sizeof(pre::Frame));
        for (unsigned f = 0; f < clip.frames; f++)
            for (float t : {0.f, .125f, .5f, .875f, 1.f})
            {
                direct(reference.data(), f, t);
                for (unsigned j = 0; j < count; j++)
                {
                    pre::Frame a{}, b{};
                    if (!cache.pair(token, key, id(file, j), j, f, (f + 1) % clip.frames, a, b))
                        continue;
                    Pose out;
                    Item item{};
                    static_assert(sizeof(Pose) == sizeof(pre::Frame));
                    memcpy(&item.a, &a, sizeof a);
                    memcpy(&item.b, &b, sizeof b);
                    item.t = t;
                    interpolate(out, item);
                    expectPre(!memcmp(&out, &reference[j], sizeof out), "sample mismatch");
                    ++exact;
                }
            }
        if (cw != 0x27f)
            return;
        vector<pre::Frame> out(count * 2);
        for (unsigned rep = 0; rep < 8; rep++)
            for (unsigned f = 0; f < clip.frames; f++)
            {
                unsigned next = (f + 1) % clip.frames;
                for (unsigned k = 0; k < 2; k++)
                {
                    unsigned mode = (k + rep + f) & 1;
                    auto before = currentCycles();
                    start = PreClock::now();
                    for (unsigned j = 0; j < count; j++)
                    {
                        auto &a = out[2 * j];
                        auto &b = out[2 * j + 1];
                        if (mode && cache.pair(token, key, id(file, j), j, f, next, a, b))
                            continue;
                        rot(&clip, j, f, a.q);
                        pos(&clip, j, f, a.p);
                        rot(&clip, j, next, b.q);
                        pos(&clip, j, next, b.p);
                    }
                    auto cost = preUs(start);
                    cycles[mode] += currentCycles() - before;
                    timing[mode].push_back(cost);
                    for (unsigned j = 0; j < count; j++)
                    {
                        expectPre(!memcmp(&out[2 * j], &dense[f * count + j], sizeof(pre::Frame)) &&
                                      !memcmp(&out[2 * j + 1], &dense[next * count + j], sizeof(pre::Frame)),
                                  "timing mismatch");
                    }
                }
            }
    }

    // Large replay is separate from the first-read and cost measurements.
    static void library(ofstream &log, Read rot, Read pos)
    {
        ifstream in("library", ios::binary);
        if (!in)
            return;
        uint32_t count = 0;
        in.read((char *)&count, 4);
        expectPre(in && count && count <= 20000, "library count");
        pre::Cache<16> batch(2, 8 * 1024 * 1024);
        size_t verified = 0, roots = 0, maxBytes = 0, groups = 0, early = 0;
        unsigned variants[17] = {};
        unsigned available[4] = {}, observed[4] = {};
        const unsigned leads[] = {1, 4, 8, 15};
        for (unsigned begin = 0; begin < count; begin += 16)
        {
            struct Source
            {
                vector<unsigned char> bytes;
                vector<Bone> bones;
                vector<vector<char>> store;
                Clip clip{};
                pre::Identity key{};
                pre::Handle token{};
            };
            Source group[16];
            auto n = min(16u, count - begin);
            for (unsigned k = 0; k < n; k++)
            {
                auto &src = group[k];
                uint32_t size = 0, head[3] = {};
                in.read((char *)&size, 4);
                expectPre(in && size >= 16 && size <= 4000000, "library length");
                src.bytes.resize(size);
                in.read((char *)src.bytes.data(), size);
                in.read((char *)head, 12);
                expectPre(in && head[0] && head[0] <= 255 && head[1] <= 1024 && head[2] <= 16, "library header");
                src.bones.resize(head[0]);
                src.store.resize(head[0]);
                for (unsigned j = 0; j < head[0]; j++)
                {
                    uint16_t len = 0;
                    in.read((char *)src.bones[j].offsets, 12);
                    in.read((char *)&len, 2);
                    src.store[j].resize(len * 2);
                    src.bones[j].data = src.store[j].data();
                    in.read(src.bones[j].data, len * 2);
                    expectPre(bool(in), "library track");
                }
                src.clip = {uint16_t(head[1]), 0, (unsigned char)head[2], src.bones.data()};
                ++variants[head[2]];
                src.key = {1 + k, 101 + k, 201 + k, head[1], head[0], head[2]};
                src.token = batch.begin(src.key, src.bytes.data(), src.bytes.size());
                expectPre(src.token && batch.publish(src.token, src.key), "library admission");
                early += batch.poll(src.token) == Poll::ready;
                maxBytes = max(maxBytes, batch.bytes());
                // Synthetic lead measured in additional reads of staged clips.
                for (int i = 0; i < 4; i++)
                    if (k >= leads[i])
                    {
                        observed[i]++;
                        available[i] += batch.poll(group[k - leads[i]].token) == Poll::ready;
                    }
            }
            for (unsigned k = 0; k < n; k++)
            {
                auto &src = group[k];
                expectPre(awaitForTest(batch, src.token) == Poll::ready, "library publication");
                for (unsigned j = 0; j < src.key.count; j++)
                {
                    auto bone = id(src.bytes, j);
                    for (unsigned f = 0; f < src.key.frames; f++)
                    {
                        pre::Frame a{}, b{}, oracle{};
                        auto ready = batch.pair(src.token, src.key, bone, j, f, f, a, b);
                        if (!bone)
                        {
                            expectPre(!ready, "root shortcut");
                            roots++;
                            continue;
                        }
                        rot(&src.clip, j, f, oracle.q);
                        pos(&src.clip, j, f, oracle.p);
                        expectPre(ready && !memcmp(&a, &oracle, sizeof a) && !memcmp(&b, &oracle, sizeof b),
                                  "library frame");
                        verified++;
                    }
                }
            }
            batch.retire();
            for (unsigned k = 0; k < n; k++)
                expectPre(batch.poll(group[k].token) == Poll::stale, "library epoch");
            collectForTest(batch);
            ++groups;
        }
        expectPre(in.peek() == EOF, "library trailing bytes");
        for (int i = 0; i < 4; i++)
            log << "lead=" << leads[i] << " ready=" << available[i] << "/" << observed[i] << endl;
        log << "library clips=" << count << " groups=" << groups << " frames=" << verified << " excluded=" << roots
            << " p14=" << variants[14] << " p15=" << variants[15] << " firstReady=" << early << " peak=" << maxBytes
            << " retained=" << batch.bytes() << endl;
    }
    void finish(ofstream &log, unsigned short cw)
    {
        auto worker = cache.workerCycles() - initial;
        cache.retire();
        collectForTest(cache);
        log << "preload exact " << exact << " root excluded=" << root * 5 << " cw=" << hex << cw << dec
            << " bytes=" << peak << " firstReady=" << firstReady << " ownerLoad=" << ownerLoad << " worker=" << worker
            << " retained=" << cache.bytes() << endl;
        auto report = [&](const char *label, vector<double> &v) {
            sort(v.begin(), v.end());
            double sum = 0;
            for (double n : v)
                sum += n;
            log << label << " n=" << v.size() << " totalUs=" << sum << " p50/p95/p99=";
            for (int p : {50, 95, 99})
                log << v[(p * v.size() - 1) / 100] << " ";
            log << endl;
        };
        report("load", loadTimes);
        report("ready", readyTimes);
        if (cw == 0x27f)
        {
            report("original-pair", timing[0]);
            report("cached-pair", timing[1]);
            log << "cycles original=" << cycles[0] << " cached=" << cycles[1] << endl;
        }
    }
};
