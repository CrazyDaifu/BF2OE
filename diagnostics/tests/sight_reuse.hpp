// Offline paired experiment. One immutable clip and x87 mode per lifetime.
// No cache entries survive a call to measure. All frame indices are local.
struct ReuseStudy
{
    using Clock = chrono::steady_clock;
    static double us(Clock::time_point start)
    {
        return chrono::duration<double, micro>(Clock::now() - start).count();
    }
    struct Row
    {
        vector<double> times[4];
        size_t hits = 0, whole = 0, poses = 0, batches = 0, changedStatus = 0, declined = 0, statusDifferences[4] = {};
    } rows[4];
    size_t ready = 0, late = 0, denseBytes = 0, peakBytes = 0, copyBytes = 0;
    double copyUs = 0, decodeUs = 0, readyUs = 0;
    struct Ticket
    {
        int frame;
        float t;
        bool same(const Ticket &other) const
        {
            return frame == other.frame && !memcmp(&t, &other.t, sizeof(float));
        }
    };
    static unsigned flags()
    {
        unsigned short sw;
        __asm { fnstsw sw }
        return sw;
    }
    static void initialFlags(bool warm)
    {
        __asm { fnclex }
        if (warm)
        {
            int divisor = 3;
            __asm {
                fld1
                fidiv divisor
                fstp st(0)
            }
        }
    }
    // A ticket is local to one immutable mapping, precision, and frame pairing.
    // The second frame is always (first+1)%count.
    template <class Direct>
    void measure(Clip clip, const vector<vector<char>> &store, const vector<Bone> &bones, Read rot, Read pos,
                 Direct direct, unsigned short cw)
    {
        const size_t n = bones.size();
        // Copy only owned compressed streams and rebind the private descriptors.
        auto start = Clock::now();
        auto bytes = store;
        auto records = bones;
        for (size_t j = 0; j < n; j++)
        {
            records[j].data = bytes[j].data();
            copyBytes += bytes[j].size() + sizeof(Bone);
        }
        clip.bones = records.data();
        copyUs += us(start);
        vector<Pose> frames;
        vector<Pose> expected(n), output(n), wholeValue(n), lastValue(n);
        atomic<bool> published{false};
        frames.resize(n * clip.frames);
        thread prepare([&, clip]() mutable {
            setCW(cw);
            auto begin = Clock::now();
            for (int f = 0; f < clip.frames; f++)
                for (size_t j = 0; j < n; j++)
                {
                    auto &v = frames[n * f + j];
                    rot(&clip, int(j), f, v.q);
                    pos(&clip, int(j), f, v.p);
                }
            decodeUs += us(begin);
            readyUs += us(start);
            published.store(true, memory_order_release);
        });
        bool failed = false;
        // Race a single pass against publication. Never read an incomplete table.
        // The oracle below needs the native value even if a worker is ready.
        for (int f = 0; f < clip.frames; f++)
        {
            bool available = published.load(memory_order_acquire);
            direct(expected.data(), f, .375f);
            if (!available)
            {
                ++late;
                continue;
            }
            ++ready;
            for (size_t j = 0; j < n; j++)
            {
                Item item = {frames[f * n + j], frames[((f + 1) % clip.frames) * n + j], .375f};
                interpolate(output[j], item);
            }
            if (memcmp(output.data(), expected.data(), n * sizeof(Pose)))
                failed = true;
        }
        // Synchronize outside the pass, before the controlled warm trials.
        prepare.join();
        if (failed)
            throw runtime_error("published mismatch");
        denseBytes += frames.size() * sizeof(Pose);
        peakBytes = max(peakBytes, frames.size() * sizeof(Pose));
        static_assert(sizeof(Item) == 60 && sizeof(Pose) == 28);

        vector<Item> lastInput(n);
        for (int scenario = 0; scenario < 4; scenario++)
        {
            Row &row = rows[scenario];
            Ticket last = {-1, 0};
            bool valid = false;
            unsigned serial = 0;
            for (int f = 0; f < clip.frames; f++)
            {
                for (int phase = 0; phase < 5; phase++)
                {
                    Ticket key = {f, (phase + 1) * .125f};
                    const int repeat = scenario == 0 ? 1 : (scenario == 1 ? 2 : 4);
                    for (int step = 0; step < repeat; step++)
                    {
                        // A B A B forces the single-batch entry to miss even under recurrence.
                        if (scenario == 3)
                            key.frame = (f + (step & 1)) % clip.frames;
                        if (scenario == 2 && step == 2)
                            key.t = nextafterf(key.t, 1.f);
                        const auto second = (key.frame + 1) % clip.frames;
                        auto eval = [&](int mode, Pose *out) {
                            // A clean x87 state would lose the inexact flag on a cache hit.
                            if (mode && !(flags() & 32))
                            {
                                direct(out, key.frame, key.t);
                                return false;
                            }
                            if (mode == 0)
                            {
                                direct(out, key.frame, key.t);
                                return false;
                            }
                            if (mode == 3 && key.same(last))
                            {
                                memcpy(out, wholeValue.data(), (n - 1) * sizeof(Pose));
                                direct(out, key.frame, key.t, int(n - 1));
                                return true;
                            }
                            for (size_t j = 0; j + 1 < n; j++)
                            {
                                Item in = {frames[n * key.frame + j], frames[n * second + j], key.t};
                                if (mode == 2 && valid && !memcmp(&lastInput[j], &in, sizeof(Item)))
                                {
                                    out[j] = lastValue[j];
                                    continue;
                                }
                                interpolate(out[j], in);
                                if (mode == 2)
                                {
                                    lastInput[j] = in;
                                    lastValue[j] = out[j];
                                }
                            }
                            // Keep the last native call for the final x87 condition codes.
                            // This checks the batch boundary only, not intermediate consumers.
                            direct(out, key.frame, key.t, int(n - 1));
                            if (mode == 2)
                                valid = true;
                            if (mode == 3)
                            {
                                last = key;
                                memcpy(wholeValue.data(), out, n * sizeof(Pose));
                            }
                            return true;
                        };
                        row.batches++;
                        row.poses += n - 1;
                        row.whole += key.same(last);
                        if (valid)
                            for (size_t j = 0; j + 1 < n; j++)
                            {
                                Item in = {frames[n * key.frame + j], frames[n * second + j], key.t};
                                row.hits += !memcmp(&lastInput[j], &in, sizeof(Item));
                            }
                        initialFlags(false);
                        direct(expected.data(), key.frame, key.t);
                        unsigned clean = flags();
                        if (key.same(last))
                        {
                            initialFlags(false);
                            memcpy(output.data(), wholeValue.data(), n * sizeof(Pose));
                            row.changedStatus += (clean & 63) != (flags() & 63);
                            if (eval(3, output.data()) || (flags() & 63) != (clean & 63) ||
                                memcmp(expected.data(), output.data(), n * sizeof(Pose)))
                                throw runtime_error("bad cold fallback");
                            row.declined++;
                        }
                        unsigned sw[4] = {};
                        for (unsigned k = 0; k < 4; k++)
                        {
                            const unsigned mode = (serial + k) % 4;
                            initialFlags(true);
                            auto begin = Clock::now();
                            bool used = eval(mode, output.data());
                            sw[mode] = flags();
                            double elapsed = us(begin);
                            if (cw == 0x27f)
                                row.times[mode].push_back(elapsed);
                            if (used != (mode != 0))
                                throw runtime_error("unexpected warm fallback");
                            if (memcmp(expected.data(), output.data(), n * sizeof(Pose)))
                                throw runtime_error("reuse mismatch");
                        }
                        for (int k = 1; k < 4; ++k)
                        {
                            if ((sw[k] & 63) != (sw[0] & 63) || (sw[k] & 63) != ((clean & 63) | 32))
                                throw runtime_error("warm flag mismatch");
                            row.statusDifferences[k] += sw[k] != sw[0];
                        }
                        ++serial;
                    }
                }
            }
        }
    }
    void report(ofstream &log, unsigned short cw)
    {
        log << "reuse cw=" << hex << cw << dec << " streams=" << copyBytes << " dense=" << denseBytes
            << " peakClip=" << peakBytes << " copy/decode/ready us=" << copyUs << " " << decodeUs << " " << readyUs
            << endl;
        log << "first pass ready=" << ready << " late=" << late << endl;
        const char *namesByScenario[] = {"sweep", "repeat", "oneULP", "alternating"};
        int index = 0;
        for (auto &row : rows)
        {
            log << namesByScenario[index++] << " ";
            log << "batches=" << row.batches << " same=" << row.whole << " poses=" << row.poses << " hits=" << row.hits
                << " cleanDifferences=" << row.changedStatus << " declined=" << row.declined
                << " fullSWDifferences=" << row.statusDifferences[1] << "," << row.statusDifferences[2] << ","
                << row.statusDifferences[3] << endl;
            if (row.declined != row.whole)
                throw runtime_error("cold gate");
            for (size_t different : row.statusDifferences)
                if (different)
                    throw runtime_error("batch status mismatch");
            const char *names[] = {"direct", "decoded", "perBone", "whole"};
            int mode = 0;
            for (auto &v : row.times)
                if (!v.empty())
                {
                    sort(v.begin(), v.end());
                    double total = 0;
                    for (double t : v)
                        total += t;
                    log << names[mode++] << " totalUs=" << total << " P50/95/99";
                    for (size_t p : {50, 95, 99})
                        log << " " << v[(p * v.size() - 1) / 100];
                    log << endl;
                }
        }
    }
};
