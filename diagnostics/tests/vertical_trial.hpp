// Private x86 replay only. The observed caller consumes just the vertical displacement.
// Entry follows the original speed check and dt read. ST(0)=dt (not narrowed).
static unsigned char *originalLoop, *finish, *caller;
static unsigned hits, linear;
static const float halfStep = .5f;
static __declspec(naked) void heightLoop()
{
    __asm {
        mov eax,[ebp+4]
        cmp eax,[caller]
        jne original
        // Limit horizontal exception risk. Bound velocity, duration, and decay.
        // The timer stub returns a double, as does the B420 +8 timer slot.
        // Disallow non-default rounding; never use another caller's X/Z result.
        fnstcw word ptr [ebp-90h]
        mov ax,word ptr [ebp-90h]
        and ax,0c3fh
        cmp ax,3fh
        jne original
        cmp dword ptr [edi],0
        je simple
        cmp dword ptr [edi],35800000h
        jb original
        cmp dword ptr [edi],3f800000h
        ja original
        test bl,bl
        jnz original
      simple:
        // Absolute horizontal velocity [1/256,2048], time [1/4096,4].
        mov eax,[ebp+8]
        and eax,7fffffffh
        cmp eax,3b800000h
        jb original
        cmp eax,45000000h
        ja original
        mov eax,[ebp+14h]
        cmp eax,39800000h
        jb original
        cmp eax,40800000h
        ja original
        mov eax,[edi+8]
        and eax,7fffffffh
        cmp eax,44000000h
        ja original
        mov eax,[ebp+0ch]
        and eax,7fffffffh
        cmp eax,45000000h
        ja original
        // Only 1/15, 1/30 and 1/60. No change to the step used by x87.
        fst qword ptr [ebp-88h]
        cmp dword ptr [ebp-88h],11111111h
        jne original
        mov eax,[ebp-84h]
        cmp eax,3f911111h
        je timerOk
        cmp eax,3fa11111h
        je timerOk
        cmp eax,3fb11111h
        jne original
      timerOk:
        cmp dword ptr [ebp+10h],0
        jne original
        fnstsw ax
        test ax,20h
        jz original
        inc dword ptr [hits]
        cmp dword ptr [edi],0
        je step
        inc dword ptr [linear]
      step:
        fld dword ptr [ebp+14h]
        fcomp st(1)
        fnstsw ax
        test ah,5
        jp keep
        fstp st(0)
        fld dword ptr [ebp+14h]
      keep:
        fld dword ptr [edi+8]
        fmul st(0),st(1)
        fstp dword ptr [ebp-20h]
        fld dword ptr [ebp+0ch]
        cmp dword ptr [edi],0
        je update
        fmul dword ptr [edi]
        fstp dword ptr [ebp-14h]
        fld dword ptr [ebp-14h]
        fmul st(0),st(1)
        fstp dword ptr [ebp-8]
        fld dword ptr [ebp+0ch]
        fsub dword ptr [ebp-8]
        fstp dword ptr [ebp-38h]
        fld dword ptr [ebp-38h]
      update:
        fadd dword ptr [ebp-20h]
        fld st(0)
        fadd dword ptr [ebp+0ch]
        fmul dword ptr [halfStep]
        fmul st(0),st(2)
        fstp dword ptr [ebp-2ch]
        fld dword ptr [ebp-2ch]
        fadd dword ptr [esi+4]
        fstp dword ptr [esi+4]
        fstp dword ptr [ebp+0ch]
        fld dword ptr [ebp+14h]
        fsub st(0),st(1)
        fst dword ptr [ebp+14h]
        fldz
        fxch st(1)
        fcompp
        fnstsw ax
        test ah,41h
        je step
        jmp dword ptr [finish]
      original:
        jmp dword ptr [originalLoop]
    }
}
// Direct height oracle for inputs from the same bounded corpus. Only this private
// fixture temporarily identifies its own return label as the Y-only consumer.
using Integral = void(__thiscall *)(Aim *, Vec, float, Vec *);
static __declspec(noinline) void probe(Integral fn, Aim *aim, Vec *speed, float time, Vec *result)
{
    __asm {
        mov eax,offset consumed
        mov [caller],eax
        mov edx,speed
        mov ecx,aim
        push result
        push time
        push dword ptr [edx+8]
        push dword ptr [edx+4]
        push dword ptr [edx]
        call fn
      consumed:
        nop
    }
}

static unsigned short statusWord()
{
    unsigned short sw;
    __asm { fnstsw sw }
    return sw;
}

static void compareVertical(ofstream &log, const vector<Input> &inputs)
{
    auto stock = solve;
    auto stockInit = init;
    auto stockTarget = target;
    auto base = setup(L".\\trial.dll");
    auto trial = solve;
    caller = base + 0x11ed91;
    finish = base + 0x11e73f;
    originalLoop = base + 0x11e5a0;
    auto site = base + 0x11e59a;
    check(!memcmp(site, "\x8d\x9b\0\0\0\0", 6), "entry bytes");
    DWORD old;
    check(VirtualProtect(site, 6, PAGE_READWRITE, &old), "trial write");
    uint32_t rel = uint32_t(&heightLoop) - uint32_t(site + 5);
    site[0] = 0xe9;
    memcpy(site + 1, &rel, 4);
    site[5] = 0x90;
    check(VirtualProtect(site, 6, old, &old) && FlushInstructionCache(GetCurrentProcess(), site, 6), "trial seal");
    auto compare = [&](Input in) {
        Output a, b;
        for (int rep = 0; rep < 2; rep++)
        {
            solve = stock;
            evaluate(in, a);
            solve = trial;
            evaluate(in, b);
            if (!equalResult(a, b))
            {
                log << "fail " << in.aim.speed << " " << in.aim.rel.x << " " << in.cw << " " << a.status << " "
                    << b.status << endl;
                throw runtime_error("height mismatch");
            }
            in.aim = a.aim;
            in.now += in.dt;
        }
    };
    // Another caller needs all components, including nonzero Z.
    auto integral = (Integral)(base + 0x11e520);
    Aim test = {};
    test.gravity = -10;
    Vec position = {};
    tick = 1. / 30;
    integral(&test, Vec{10, 2, 3}, 1, &position);
    check(hits == 0 && fabs(position.x - 10) < .0001 && fabs(position.z - 3) < .0001, "other caller");
    for (auto &in : inputs)
        compare(in);
    check(hits > linear && linear > 0, "missing branch");
    auto prior = hits;
    for (auto in : inputs)
    {
        in.cw |= 0x400;
        compare(in);
    }
    check(prior == hits, "rounding fallback");
    uint32_t seed = 173;
    auto choose = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return (seed >> 8) * (1.f / 16777216);
    };
    vector<Input> samples[3];
    for (int j = 0; j < 6144; j++)
    {
        auto in = inputs[(j * 37) % inputs.size()];
        control(in.cw);
        in.aim.speed = j % 3 == 0 ? 1000.f : (j % 3 == 1 ? 25.f + choose() * 160 : 350.f + choose() * 550);
        in.aim.drag = j % 3 == 0 ? 0 : choose() * .0003f;
        in.aim.gravity = -choose() * 14;
        in.accuracy = choose();
        Vec r{1 + choose() * (j % 3 == 1 ? 80 : 450), choose() * 24 - 12, choose() * 18 - 9},
            v{choose() * 10 - 5, choose() * 6 - 3, choose() * 10 - 5}, own{choose() * 5 - 2, 0, choose() * 5 - 2};
        check(target(&in.aim, &r, &v, &own, nullptr, in.now), "random setup");
        compare(in);
        samples[j % 3].push_back(in);
    }
    auto reference = (Integral)((unsigned char *)GetModuleHandleW(L"aim.dll") + 0x11e520);
    unsigned probes = 0, priorHits = hits;
    for (auto &group : samples)
        for (auto &in : group)
        {
            Vec speed{in.aim.speed, in.aim.rel.y, 0};
            tick = in.dt;
            for (float time : {0.001f, float(tick), 0.387f, 2.f})
            {
                Vec a{}, b{};
                control(in.cw);
                probe(reference, &in.aim, &speed, time, &a);
                auto sw = statusWord();
                control(in.cw);
                probe(integral, &in.aim, &speed, time, &b);
                check(!memcmp(&a.y, &b.y, sizeof(float)) && sw == statusWord(), "direct height or x87 status");
                ++probes;
            }
        }
    check(hits > priorHits, "no direct height coverage");
    log << "height checks=" << probes << " accelerated=" << hits - priorHits << endl;
    // Fields from scripts are independent stress values, not resolved game parameters.
    // Use only positive finite steps and durations: the stock loop may not terminate otherwise.
    unsigned checks = 0, accelerated = 0;
    auto extreme = [&](float drag, float gravity, Vec speed, float duration, double dt, unsigned short cw,
                       bool mustFallback) {
        tick = dt;
        Aim aim = {};
        aim.drag = drag;
        aim.gravity = gravity;
        Vec a{}, b{};
        auto before = hits;
        control(cw);
        probe(reference, &aim, &speed, duration, &a);
        auto sw = statusWord();
        control(cw);
        probe(integral, &aim, &speed, duration, &b);
        auto testSw = statusWord();
        check(!memcmp(&a.y, &b.y, 4) && sw == testSw, "extreme height/status");
        if (mustFallback)
            check(before == hits, "unsupported input accepted");
        if (before == hits)
            check(!memcmp(&a, &b, sizeof(Vec)), "fallback changed other axes");
        ++checks;
        accelerated += before != hits;
    };
    for (float drag : {0.f, .00001f, .01f, .1f, .5f, 1.f, 2.f, 7.f, 15.f, 50.f, 200.f, 750.f, -1.f})
    {
        for (unsigned short cw : {0x7f, 0x27f, 0x37f})
            for (double dt : {1. / 60, 1. / 30, 1. / 15})
                for (float vx : {.01f, 25.f, 50.f, 199.999f, 200.f, 200.001f, 800.f, 800.62f, 1940.f})
                    for (float vy : {0.f, 3.125f, -15.5f})
                        for (float g : {98.1f, -14.73f, 0.f, -274.68f})
                            for (float duration : {.033333335f, .99f, 4.f})
                                extreme(drag, g, {vx, vy, 0}, duration, dt, cw,
                                        drag < 0 || drag > 1 || (drag > 0 && vx > 200));
    }
    check(checks == 37908 && accelerated > 0 && accelerated < checks, "extreme coverage");
    log << "extreme checks=" << checks << " accelerated=" << accelerated << " fallback=" << checks - accelerated
        << endl;
    checks = accelerated = 0;
    // Read-only session field tuples with synthetic velocity angles, not a captured shot.
    for (auto row : {Vec{0, -14.73f, 25}, Vec{0, -14.73f, 50}, Vec{0, -14.73f, 800}, Vec{0, -14.73f, 800.62f},
                     Vec{0, -14.73f, 1000}, Vec{0, -7.365f, 50}, Vec{.00628318591f, -1.473f, 100}})
    {
        for (unsigned short cw : {0x7f, 0x27f, 0x37f})
            for (float vy : {0.f, 3.125f, -15.5f})
                for (float duration : {.033333335f, .99f, 4.f})
                    extreme(row.x, row.y, {row.z, vy, 0}, duration, 1. / 30, cw, false);
    }
    log << "field-tuple checks=" << checks << " accelerated=" << accelerated << endl;
    for (float drag : {-0.f, -.1f, 1.e-20f, 1.001f})
        extreme(drag, -14.73f, {50, 3.125f, 0}, 1, 1. / 30, 0x27f, true);
    for (float vx : {1.e-25f, 2049.f})
        extreme(0, -14.73f, {vx, 3.125f, 0}, 1, 1. / 30, 0x27f, true);
    for (float duration : {.0001f, 4.01f})
        extreme(0, -14.73f, {50, 3.125f, 0}, duration, 1. / 30, 0x27f, true);
    extreme(0, -513, {50, 3.125f, 0}, 1, 1. / 30, 0x27f, true);
    extreme(0, -14.73f, {50, 2049, 0}, 1, 1. / 30, 0x27f, true);
    extreme(0, -14.73f, {50, 3.125f, 1}, 1, 1. / 30, 0x27f, true);
    extreme(0, -14.73f, {50, 3.125f, 0}, 1, 1. / 120, 0x27f, true);
    check(checks == 201, "boundary coverage");
    caller = base + 0x11ed91;
    log << "trial hits " << hits << " linear " << linear << endl;
    for (auto &group : samples)
    {
        vector<double> times[2];
        auto before = hits;
        for (int round = 0; round < 6; round++)
        {
            for (int pass = 0; pass < 2; pass++)
            {
                int k = (round + pass) % 2;
                solve = k ? trial : stock;
                Output out;
                for (auto &in : group)
                {
                    auto start = Clock::now();
                    evaluate(in, out);
                    times[k].push_back(chrono::duration<double, micro>(Clock::now() - start).count());
                }
            }
        }
        check((&group - samples) == 2 ? hits == before : hits > before, "speed branch");
        log << "group " << (&group - samples) << " hits=" << hits - before;
        for (auto &v : times)
        {
            double total = 0;
            for (auto x : v)
                total += x;
            log << " us=" << total;
            report(log, v);
        }
        log << endl;
    }
    solve = stock;
    init = stockInit;
    target = stockTarget;
}
