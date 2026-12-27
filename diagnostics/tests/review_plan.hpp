// Only used by the pinned, offline x86 replay. No world objects or engine calls.
#pragma once
#pragma pack(push, 1)
struct ReviewRow
{
    uint32_t kind, frame, group, cw, mx, ok;
    uint64_t start, end;
    unsigned char input[112], args[16], after[112], vectors[24];
    double dt;
    uint32_t integrationCalls;
};
#pragma pack(pop)
static_assert(sizeof(ReviewRow) == 316);
struct ViewTest
{
    float planes[24];
    Vec point;
    float threshold;
    unsigned group, cw, mx, ok;
};
static_assert(offsetof(ViewTest, group) == 112);
using Inside = bool(__thiscall *)(const float *, const Vec *, float);

static void reviewViews(ofstream &log, Inside inside, const vector<ViewTest> &rows)
{
    // Direct versus exact reuse within a single review. No lookup by pointer.
    vector<unsigned char> results(rows.size());
    unsigned hits[3]{};
    vector<double> costs[3];
    for (unsigned rep = 0; rep < 20; ++rep)
    {
        for (unsigned turn = 0; turn < 3; ++turn)
        {
            unsigned mode = (rep + turn) % 3;
            unsigned count = 0;
            const ViewTest *cache[32]{};
            bool values[32]{};
            unsigned next = 0;
            control(rows.front().cw);
            auto begin = Clock::now();
            for (size_t i = 0; i < rows.size(); ++i)
            {
                const auto &r = rows[i];
                _mm_setcsr(r.mx);
                bool found = false;
                unsigned slot = 0;
                if (mode)
                {
                    // Index by three position words only. Always compare the whole key.
                    if (mode == 2)
                    {
                        unsigned v[3];
                        memcpy(v, &r.point, 12);
                        slot = ((v[0] * 2654435761u) ^ (v[1] * 2246822519u) ^ (v[2] * 3266489917u)) >> 27;
                    }
                    for (unsigned k = slot; k < (mode == 2 ? slot + 1 : 8); ++k)
                    {
                        const auto *p = cache[k];
                        if (p && p->group == r.group && p->mx == r.mx && !memcmp(p, &r, 112))
                        {
                            results[i] = values[k];
                            found = true;
                            ++count;
                            break;
                        }
                    }
                }
                if (!found)
                {
                    results[i] = inside(r.planes, &r.point, r.threshold);
                    if (mode)
                    {
                        if (mode == 1)
                            slot = next;
                        cache[slot] = &r;
                        values[slot] = results[i];
                        next = (next + 1) % 8;
                    }
                }
            }
            costs[mode].push_back(chrono::duration<double, micro>(Clock::now() - begin).count());
            hits[mode] = count;
            for (size_t i = 0; i < rows.size(); ++i)
                check(results[i] == rows[i].ok, "view verdict");
        }
    }
    for (unsigned i = 0; i < 3; i++)
    {
        log << "view rows=" << rows.size() << " mode=" << i << " hits=" << hits[i] << " total_us";
        report(log, costs[i]);
        log << endl;
    }
}

#include "../../work/parallel-jobs/native_jobs.hpp"
#include <memory>
struct ViewChunk
{
    shared_ptr<const vector<ViewTest>> batch;
    Inside inside = nullptr;
    unsigned offset = 0;
    array<unsigned char, 128> mask{};
    bool execute(const atomic<bool> &cancel)
    {
        control(batch->front().cw);
        for (size_t i = offset; i < batch->size() && i - offset < mask.size(); ++i)
        {
            if ((i % 32) == 0 && cancel.load(memory_order_relaxed))
                return false;
            const auto &v = (*batch)[i];
            _mm_setcsr(v.mx);
            mask[i - offset] = inside(v.planes, &v.point, v.threshold);
        }
        return true;
    }
};
static void parallelViews(ofstream &log, Inside inside, const vector<ViewTest> &rows)
{
    bf2oe_jobs::Pool<ViewChunk> pool(2);
    vector<unsigned char> verdict(rows.size());
    vector<double> elapsed[2];
    unsigned used = 0, late = 0, rejected = 0, total = 0;
    for (unsigned round = 0; round < 8; ++round)
    {
        for (unsigned turn = 0; turn < 2; ++turn)
        {
            unsigned mode = (round + turn) % 2;
            for (size_t i = 0, j; i < rows.size(); i = j)
            {
                j = i + 1;
                while (j < rows.size() && rows[j].group == rows[i].group)
                    ++j;
                if (j - i <= 128)
                    continue;
                unsigned count = unsigned((j - i + 127) / 128);
                check(count <= 8, "view batch size");
                auto t = Clock::now();
                if (!mode)
                {
                    control(rows[i].cw);
                    for (size_t k = i; k < j; ++k)
                    {
                        const auto &v = rows[k];
                        _mm_setcsr(v.mx);
                        verdict[k] = inside(v.planes, &v.point, v.threshold);
                    }
                }
                else
                {
                    pool.reap();
                    auto batch = make_shared<const vector<ViewTest>>(rows.begin() + i, rows.begin() + j);
                    ViewChunk answers[8];
                    auto counts = pool.ordered(
                        count, answers, [&](unsigned k) { return ViewChunk{batch, inside, 128 * k}; },
                        pool.ownerShare(count));
                    used += counts.used;
                    late += counts.fallback;
                    rejected += counts.rejected;
                    for (unsigned k = 0; k < count; ++k)
                    {
                        check(answers[k].batch == batch && answers[k].offset == 128 * k, "view order");
                        copy_n(answers[k].mask.begin(), min<size_t>(128, j - i - 128 * k),
                               verdict.begin() + i + 128 * k);
                    }
                    total += unsigned(j - i);
                }
                elapsed[mode].push_back(chrono::duration<double, micro>(Clock::now() - t).count());
                for (size_t k = i; k < j; ++k)
                    check(verdict[k] == rows[k].ok, "view split mismatch");
            }
        }
    }
    check(!elapsed[0].empty() && elapsed[0].size() == elapsed[1].size(), "missing view groups");
    log << "view chunks groups=" << elapsed[0].size() / 8 << " tests=" << total / 8 << " used=" << used
        << " late=" << late << " rejected=" << rejected << " direct_us";
    report(log, elapsed[0]);
    log << " split_us";
    report(log, elapsed[1]);
    log << endl;
}

struct SolveGroup
{
    unsigned frame;
    vector<Input> inputs;
    vector<Output> expected;
};
static void immediate(ofstream &log, const vector<SolveGroup> &groups)
{
    Lane lane;
    unsigned seq = 0, submitted = 0, used = 0;
    Results received;
    for (const auto &g : groups)
    {
        for (unsigned i = 0; i < g.inputs.size(); ++i)
        {
            const auto &in = g.inputs[i];
            const Key key = {1, 1, ++seq};
            // Discard the last missed answer if it has finished. Never wait here.
            check(!lane.take({0, 0, 0}, received), "obsolete answer");
            bool posted = lane.submit(key, &in, 1);
            submitted += posted;
            if (posted && lane.take(key, received, &in))
            {
                ++used;
            }
            else
                evaluate(in, received[0]);
            check(equalResult(received[0], g.expected[i]), "immediate result");
        }
    }
    log << "immediate calls=" << seq << " submitted=" << submitted << " used=" << used << " fallback=" << seq - used
        << endl;
}
static void reviewSolves(ofstream &log, const vector<SolveGroup> &groups)
{
    Lane lane;
    vector<double> times[2];
    unsigned used = 0, eligible = 0;
    uint64_t owner[2]{}, worker[2]{};
    auto cycles = []() {
        ULONG64 t;
        check(QueryThreadCycleTime(GetCurrentThread(), &t) != 0, "thread cycles");
        return t;
    };
    // Optimistic bound: every input of a plan pass is available together.
    // The real caller can consume an answer before the next input exists.
    for (unsigned rep = 0; rep < 6; ++rep)
    {
        for (unsigned turn = 0; turn < 2; ++turn)
        {
            unsigned mode = (rep + turn) % 2;
            auto w = lane.cycles();
            for (const auto &group : groups)
            {
                unsigned n = unsigned(group.inputs.size());
                Results out;
                auto c = cycles();
                auto begin = Clock::now();
                if (mode && n >= 8)
                {
                    eligible += n;
                    used += lane.distribute({1, rep + 1, group.frame}, group.inputs.data(), n, out);
                }
                else
                    for (unsigned j = 0; j < n; ++j)
                        evaluate(group.inputs[j], out[j]);
                times[mode].push_back(chrono::duration<double, micro>(Clock::now() - begin).count());
                owner[mode] += cycles() - c;
                for (unsigned j = 0; j < n; ++j)
                    check(equalResult(group.expected[j], out[j]), "split result");
            }
            lane.drain();
            worker[mode] += lane.cycles() - w;
        }
    }
    log << "groups=" << groups.size() << " used=" << used << "/" << eligible << " late=" << lane.duplicates
        << " busy=" << lane.busy << endl;
    for (unsigned i = 0; i < 2; ++i)
    {
        log << "mode=" << i << " group_us";
        report(log, times[i]);
        log << " cycles=" << owner[i] << "+" << worker[i] << endl;
    }
}
static void runReview(ofstream &log)
{
    auto base = setup(L".\\aim.dll");
    integrationReturn = base + 0x11e586;
    ifstream f("inputs.bin", ios::binary);
    vector<ViewTest> views;
    vector<SolveGroup> groups;
    ReviewRow r;
    unsigned solves = 0, changed = 0, extra = 0, nonoverlap = 0;
    uint64_t prior = 0;
    while (f.read(reinterpret_cast<char *>(&r), sizeof r))
    {
        check(r.cw == 0x7f && (r.mx == 0x1fa0 || r.mx == 0x1fa1) && r.ok <= 1 && r.end >= r.start, "trace header");
        if (r.kind == 2)
        {
            ViewTest v{};
            memcpy(&v, r.input, 112);
            v.group = r.group;
            v.cw = r.cw;
            v.mx = r.mx;
            v.ok = r.ok;
            views.push_back(v);
            continue;
        }
        check(r.kind == 3 && r.dt == 1. / 30., "prediction step");
        if (prior && prior <= r.start)
            ++nonoverlap;
        prior = r.end;
        Input in{};
        memcpy(&in.aim, r.input, sizeof(Aim));
        memcpy(&in.now, r.args, 8);
        memcpy(&in.accuracy, r.args + 8, 4);
        memcpy(&in.high, r.args + 12, 4);
        in.cw = r.cw;
        in.mxcsr = r.mx;
        in.dt = r.dt;
        Output answer;
        integrationReads = 0;
        evaluate(in, answer);
        check(unsigned(answer.ok) == r.ok && !memcmp(&answer.aim, r.after, sizeof(Aim)), "solver state");
        check(!memcmp(&answer.direction, r.vectors, 12) && !memcmp(&answer.point, r.vectors + 12, 12),
              "solver vectors");
        check(integrationReads == r.integrationCalls && answer.calls >= integrationReads, "integration timer");
        extra += answer.calls > integrationReads;
        changed += !answer.ok && memcmp(r.input, r.after, sizeof(Aim)) != 0;
        if (groups.empty() || groups.back().frame != r.frame)
            groups.push_back({r.frame});
        groups.back().inputs.push_back(in);
        groups.back().expected.push_back(answer);
        ++solves;
    }
    log << "solves=" << solves << " changedFailures=" << changed << " additionalTimerSites=" << extra
        << " nonoverlap=" << nonoverlap << endl;
    check(views.size() == 97684 && solves == 31665 && changed == 2696 && groups.size() == 1703, "trace coverage");
    reviewViews(log, (Inside)(base + 0x121c80), views);
    parallelViews(log, (Inside)(base + 0x121c80), views);
    immediate(log, groups);
    reviewSolves(log, groups);
}
