// Offline trace only. QPC frequency is 10 MHz. Object tokens are opaque and
// have no lifetime guarantee beyond a review. Never dereference a token.
#pragma once
#pragma pack(push, 1)
struct LeadRow
{
    uint32_t site, plan, review, subject, context, flags, param, result, before, after;
    uint64_t start, end, prepare, prepared;
    uint32_t words[9];
    uint8_t aim[112];
};
#pragma pack(pop)
static_assert(sizeof(LeadRow) == 220);

struct RayTrial
{
    const LeadRow *recent[16]{};
    unsigned count = 0, hits = 0, changed = 0, outputChanged = 0;
    uint64_t matchedTicks = 0;
    void observe(const LeadRow &r, unsigned limit, bool withInitial)
    {
        unsigned index = 0;
        for (; index < count; ++index)
        {
            auto &p = *recent[index];
            if (p.review != r.review || p.subject != r.subject || p.context != r.context || p.flags != r.flags ||
                p.param != r.param || memcmp(p.words, r.words, sizeof r.words) ||
                (withInitial && p.before != r.before))
                continue;
            ++hits;
            changed += p.result != r.result;
            outputChanged += p.after != r.after;
            matchedTicks += r.end - r.start;
            break;
        }
        // Keep the first answer for a matching key, as an actual cache would.
        auto chosen = index < count ? recent[index] : &r;
        if (index == count && count < limit)
            ++count;
        for (unsigned j = min(index, limit - 1); j > 0; --j)
            recent[j] = recent[j - 1];
        recent[0] = chosen;
    }
};

// Time the matching policy separately. The real engine query and its side
// effects are not replayed, so matched time is not an achieved CPU saving.
static void measureRayLookup(ofstream &log, const vector<LeadRow> &rows, unsigned limit, unsigned hits)
{
    vector<double> times;
    for (unsigned rep = 0; rep < 24; ++rep)
    {
        RayTrial trial;
        auto start = Clock::now();
        for (const auto &r : rows)
            if (r.site >= 5)
                trial.observe(r, limit, true);
        times.push_back(chrono::duration<double, micro>(Clock::now() - start).count());
        check(trial.hits == hits && !trial.changed && !trial.outputChanged, "lookup regression");
    }
    log << "lookup slots=" << limit << " total_us";
    report(log, times);
    log << endl;
}

static void runLead(ofstream &log)
{
    setup(L".\\aim.dll");
    ifstream f("lead.bin", ios::binary);
    vector<LeadRow> rows;
    LeadRow row;
    while (f.read((char *)&row, sizeof row))
        rows.push_back(row);
    check(rows.size() == 48718 && f.eof() && !f.gcount(), "lead trace size");
    array<RayTrial, 4> trials{};
    const unsigned limits[] = {16, 1, 4, 16};
    vector<double> lead, duration;
    unsigned rays = 0, statics = 0, overlap = 0, fit = 0, ready = 0;
    uint64_t previous = 0, totalRay = 0;
    vector<Input> actual;
    vector<Output> expected;
    for (const auto &r : rows)
    {
        check(r.end >= r.start && r.result <= 1, "trace order");
        if (r.site >= 5)
        {
            ++rays;
            totalRay += r.end - r.start;
            for (unsigned i = 0; i < trials.size(); ++i)
                trials[i].observe(r, limits[i], i != 0);
            continue;
        }
        if (r.site == 4)
        {
            ++statics;
            continue;
        }
        check(r.site == 3 && r.prepare <= r.prepared && r.prepared <= r.start, "preparation order");
        overlap += r.prepare < previous;
        previous = r.end;
        lead.push_back((r.start - r.prepared) * 0.1);
        duration.push_back((r.end - r.start) * 0.1);
        fit += (r.start - r.prepared >= r.end - r.start);
        Input in{};
        memcpy(&in.aim, r.aim, sizeof in.aim);
        memcpy(&in.now, r.words, 8);
        memcpy(&in.accuracy, &r.param, 4);
        in.high = r.flags;
        // Step and control are from the preceding same-build fixture. This
        // capture checked stability of the control word, not its absolute value.
        in.dt = 1. / 30.;
        in.cw = 0x7f;
        in.mxcsr = 0x1fa0;
        Output baseline;
        evaluate(in, baseline);
        check(unsigned(baseline.ok) == r.result, "native validity");
        actual.push_back(in);
        expected.push_back(baseline);
        // before / after denote actual aim-state and x87-control changes for this row type.
        ready += (!r.before && !r.after && in.high == 0 && in.accuracy == 0.5f && in.now == in.aim.time);
    }
    log << "rays=" << rays << " ray_us=" << totalRay * .1 << " static=" << statics << endl;
    for (unsigned i = 0; i < trials.size(); ++i)
    {
        auto &a = trials[i];
        log << "slots=" << limits[i] << " initial=" << (i != 0) << " hits=" << a.hits
            << " verdictDiff=" << a.changed << " outputDiff=" << a.outputChanged
            << " matched_us=" << a.matchedTicks * .1 << endl;
        if (i)
            check(!a.changed && !a.outputChanged, "strict lookup difference");
    }
    check(trials[0].outputChanged == 128 && trials[1].hits == 6700 && trials[2].hits == 9455 &&
              trials[3].hits == 9748,
          "lookup coverage");
    for (unsigned i = 1; i < trials.size(); ++i)
        measureRayLookup(log, rows, limits[i], trials[i].hits);
    log << "predictions=" << actual.size() << " stable=" << ready << " overlap=" << overlap << " fit=" << fit
        << " lead_us";
    report(log, lead);
    log << " solve_us";
    report(log, duration);
    log << endl;
    check(ready == actual.size() && ready == 28963 && statics == 1001 && rays == 18754 && trials[0].outputChanged,
          "coverage");
    // Optimistic: speculate low arc as soon as setTargetData returns. The
    // actual branch is still checked at consumption. Submission consumes lead.
    Lane lane;
    Results out;
    unsigned index = 0, posted = 0, used = 0, postedInWindow = 0, overrun = 0;
    for (const auto &r : rows)
    {
        if (r.site != 3)
            continue;
        auto start = Clock::now();
        auto deadline = start + chrono::nanoseconds(100 * (r.start - r.prepared));
        Key key{1, r.subject, index + 1};
        Input guess = actual[index];
        guess.now = guess.aim.time;
        guess.high = 0;
        guess.accuracy = .5f;
        check(!lane.take({0, 0, 0}, out), "obsolete answer");
        bool sent = lane.submit(key, &guess, 1);
        posted += sent;
        bool submittedOnTime = sent && Clock::now() <= deadline;
        postedInWindow += submittedOnTime;
        // Offline emulation of the intervening owner work only.
        while (Clock::now() < deadline)
            _mm_pause();
        // A completed answer seen only after an overlong submission does not
        // qualify as useful overlap. Count it separately and fall back.
        bool available = sent && lane.take(key, out, &actual[index]);
        overrun += available && !submittedOnTime;
        if (available && submittedOnTime)
            ++used;
        else
            evaluate(actual[index], out[0]);
        check(equalResult(expected[index], out[0]), "predicted output");
        ++index;
    }
    log << "submitted=" << posted << " postedInWindow=" << postedInWindow << " consumed=" << used
        << " submissionOverrunsWithAnswer=" << overrun << " fallback=" << index - used << endl;
}
