#define NOMINMAX
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <windows.h>
using namespace std;
struct Bone
{
    uint16_t offsets[6];
    char *data;
};
struct Clip
{
    uint16_t frames;
    unsigned char pad, precision;
    Bone *bones;
};
struct Pose
{
    float q[4], p[3];
};
struct Item
{
    Pose a, b;
    float t;
};
struct Batch
{
    vector<Item> input;
    vector<Pose> result;
};
using Read = void(__thiscall *)(Clip *, int, int, float *);
using Blend = void(__thiscall *)(float *, const float *, const float *, float);
using Lerp = void(__thiscall *)(float *, const float *, const float *, float);
static Blend blend;
static Lerp lerp;
static void interpolate(Pose &out, const Item &in)
{
    blend(out.q, in.a.q, in.b.q, in.t);
    if (fabsf(in.a.p[0] - in.b.p[0]) < FLT_EPSILON && fabsf(in.a.p[1] - in.b.p[1]) < FLT_EPSILON &&
        fabsf(in.a.p[2] - in.b.p[2]) < FLT_EPSILON)
        memcpy(out.p, in.a.p, 12);
    else
        lerp(out.p, in.a.p, in.b.p, in.t);
}

static void run(Batch &b)
{
    for (size_t i = 0; i < b.input.size(); ++i)
        interpolate(b.result[i], b.input[i]);
}
static void setCW(unsigned short control)
{
    __asm { fldcw control }
}
#include "sight_reuse.hpp"
#ifdef BF2OE_PRELOAD_TRIAL
#include "preload_study.hpp"
#endif
#ifdef BF2OE_JOB_TRIAL
#include "parallel_study.hpp"
#endif
static void verify(ofstream &log)
{
    unsigned char *image;
    DWORD imageSize;
    // The driver stages a hash-checked reference in a private working directory.
    // Copy and relocate for direct math calls only. Never enter the game startup code.
    const wchar_t *path = L"reference.bin";
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        throw std::runtime_error("open baseline");
    DWORD size = GetFileSize(f, nullptr), got = 0;
    std::vector<unsigned char> bytes(size);
    bool ok = ReadFile(f, bytes.data(), size, &got, nullptr) && got == size;
    CloseHandle(f);
    if (!ok)
        throw std::runtime_error("read baseline");
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER *>(bytes.data());
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS32 *>(bytes.data() + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.ImageBase != 0x400000 || nt->OptionalHeader.SizeOfImage > 16 * 1024 * 1024)
        throw std::runtime_error("bad baseline");
    imageSize = nt->OptionalHeader.SizeOfImage;
    image = static_cast<unsigned char *>(VirtualAlloc(nullptr, imageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!image)
        throw std::runtime_error("alloc");
    std::memcpy(image, bytes.data(), nt->OptionalHeader.SizeOfHeaders);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (sec[i].SizeOfRawData)
            std::memcpy(image + sec[i].VirtualAddress, bytes.data() + sec[i].PointerToRawData, sec[i].SizeOfRawData);
    auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    uint32_t delta = uint32_t(image) - nt->OptionalHeader.ImageBase;
    for (unsigned pos = 0; pos < dir.Size;)
    {
        auto r = reinterpret_cast<IMAGE_BASE_RELOCATION *>(image + dir.VirtualAddress + pos);
        if (r->SizeOfBlock < sizeof(*r) || pos + r->SizeOfBlock > dir.Size)
            throw std::runtime_error("bad relocation");
        auto e = reinterpret_cast<uint16_t *>(r + 1);
        for (unsigned i = 0; i < (r->SizeOfBlock - sizeof(*r)) / 2; i++)
        {
            unsigned type = e[i] >> 12, off = r->VirtualAddress + (e[i] & 0xfff);
            if (type == IMAGE_REL_BASED_ABSOLUTE)
                continue;
            if (type != IMAGE_REL_BASED_HIGHLOW || off + 4 > imageSize)
                throw std::runtime_error("bad fixup");
            uint32_t v;
            std::memcpy(&v, image + off, 4);
            v += delta;
            std::memcpy(image + off, &v, 4);
        }
        pos += r->SizeOfBlock;
    }

    auto crt = LoadLibraryW(L".\\msvcr71.dll");
    auto fn = GetProcAddress(crt, "_CIacos");
    if (!fn)
        throw runtime_error("acos");
    *(FARPROC *)(image + 0x47f5c8) = fn;
    DWORD old;
    if (!VirtualProtect(image, imageSize, PAGE_EXECUTE_READ, &old))
        throw runtime_error("protect");
    auto rot = Read(image + 0x3ffe50), pos = Read(image + 0x3ffea0);
    blend = Blend(image + 0x2d9290);
    lerp = Lerp(image + 0x05b0f0);
    using Sample = void(__thiscall *)(void *, int, float, float *, float *, int);
    Sample sample = Sample(image + 0x3fcd10);
    unsigned short saved;
    __asm { fnstcw saved }
#ifdef BF2OE_PRELOAD_TRIAL
    ofstream tables("tables",ios::binary);
#endif
    for (unsigned short cw : {0x007f, 0x027f, 0x037f})
    {
        setCW(cw);
        ifstream in("clips", ios::binary);
        unsigned head[3], clips = 0;
#if defined(BF2OE_PRELOAD_TRIAL)
        PreloadStudy preload;
#elif defined(BF2OE_JOB_TRIAL)
        ParallelStudy parallel;
#else
        vector<Batch> jobs;
        ReuseStudy study;
#endif
        while (in.read((char *)head, 12))
        {
            ++clips;
            vector<Bone> bones(head[0]);
            vector<vector<char>> store(head[0]);
            Clip clip = {(uint16_t)head[1], 0, (unsigned char)head[2], bones.data()};
            for (unsigned j = 0; j < head[0]; j++)
            {
                uint16_t size;
                in.read((char *)bones[j].offsets, 12);
                in.read((char *)&size, 2);
                store[j].resize(size * 2);
                bones[j].data = store[j].data();
                in.read(bones[j].data, size * 2);
                if (!in)
                    throw runtime_error("input");
            }
            // Only the cached time branch of 7FCD10. Remap the channels to non-root
            // slots to avoid applying the separate root transform.
            struct Context
            {
                int active = 1;
                char pad[16] = {};
                float time = 0;
                int first = 0;
                float weight = 0;
                int second = 0;
                char reserved[12] = {};
                uint16_t *map = nullptr;
                int last = 0;
                int unused = 0;
                Clip clip = {};
            } ctx;
            static_assert(offsetof(Context, clip) == 0x3c && sizeof(Bone) == 16);

            vector<uint16_t> mapping(head[0] + 1);
            for (unsigned k = 1; k <= head[0]; k++)
                mapping[k] = k - 1;
            ctx.map = mapping.data();
            ctx.last = head[0];
            ctx.clip = clip;
            auto direct = [&](Pose *out, int f, float t, int firstBone = 0) {
                ctx.first = f;
                ctx.second = (f + 1) % clip.frames;
                ctx.weight = t;
                for (int j = firstBone; j < (int)bones.size(); ++j)
                    sample(&ctx, j + 1, 0.f, out[j].q, out[j].p, 0);
            };
#if defined(BF2OE_PRELOAD_TRIAL)
            preload.test(log, tables, clips, clip, bones, rot, pos, direct, cw);
#elif defined(BF2OE_JOB_TRIAL)
            parallel.addClip(clip, store, bones, rot, pos, direct, cw);
#else
            study.measure(clip, store, bones, rot, pos, direct, cw);
            for (int f = 0; f < clip.frames; f++)
                for (float t : {0.f, .125f, .5f, .875f, 1.f})
                {
                    ctx.first = f;
                    ctx.second = (f + 1) % clip.frames;
                    ctx.weight = t;
                    Batch batch;
                    batch.result.resize(bones.size());
                    for (int j = 0; j < (int)bones.size(); j++)
                    {
                        sample(&ctx, j + 1, 0.f, batch.result[j].q, batch.result[j].p, 0);
                        Item item = {};
                        item.t = t;
                        rot(&clip, j, f, item.a.q);
                        pos(&clip, j, f, item.a.p);
                        rot(&clip, j, (f + 1) % clip.frames, item.b.q);
                        pos(&clip, j, (f + 1) % clip.frames, item.b.p);
                        batch.input.push_back(item);
                    }
                    jobs.push_back(move(batch));
                }
#endif
        }
#if defined(BF2OE_PRELOAD_TRIAL)
        preload.finish(log, cw);
        if(cw==0x27f)PreloadStudy::library(log,rot,pos);
#elif defined(BF2OE_JOB_TRIAL)
        parallel.runChecks(log,cw);
#else
        study.report(log, cw);
        if (!clips || jobs.size() <= 32)
            throw runtime_error("no clips");
        log << clips << " clips " << jobs.size() << " batches" << endl;
        auto shadow = jobs;
        for (auto &b : shadow)
            for (auto &pose : b.result)
                memset(&pose, 0xff, sizeof pose);
        // The worker receives values only. It cannot read or mutate the clip context.
        thread worker([&]() {
            unsigned short control = cw;
            setCW(control);
            for (auto &b : shadow)
                run(b);
        });

        worker.join();
        size_t n = 0;
        for (size_t j = 0; j < jobs.size(); j++)
        {
            auto &a = jobs[j].result;
            auto &b = shadow[j].result;
            if (memcmp(a.data(), b.data(), a.size() * sizeof(Pose)))
                throw runtime_error("mismatch");
            n += a.size();
        }
        // Deliberately synchronous cost control. It excludes snapshot preparation.
        if (cw == 0x027f)
        {
            auto work = CreateEvent(nullptr, FALSE, FALSE, nullptr), done = CreateEvent(nullptr, FALSE, FALSE, nullptr);
            if (!work || !done)
                throw runtime_error("event");
            size_t start = 0, count = 0;
            thread lane([&]() {
                setCW(cw);
                for (;;)
                {
                    WaitForSingleObject(work, INFINITE);
                    if (!count)
                        return;
                    for (size_t i = 0; i < count; i++)
                        run(shadow[start + i]);
                    SetEvent(done);
                }
            });
            for (unsigned qty : {1, 8, 32})
            {
                vector<double> time[2];
                for (int i = 0; i < 500; i++)
                    for (int k = 0; k < 2; k++)
                    {
                        int mode = (k + i) % 2;
                        size_t off = (i * 17) % (jobs.size() - qty);
                        auto a = chrono::steady_clock::now();
                        if (mode)
                        {
                            start = off;
                            count = qty;
                            SetEvent(work);
                            WaitForSingleObject(done, INFINITE);
                        }
                        else
                            for (unsigned j = 0; j < qty; j++)
                                run(shadow[off + j]);
                        time[mode].push_back(chrono::duration<double, micro>(chrono::steady_clock::now() - a).count() /
                                             qty);
                    }
                int laneIndex = 0;
                for (auto &v : time)
                {
                    sort(v.begin(), v.end());
                    log << (laneIndex++ ? "worker " : "inline ") << qty << " batches us/batch p50/p95/p99 " << v[249]
                        << " " << v[474] << " " << v[494] << endl;
                }
            }
            count = 0;
            SetEvent(work);
            lane.join();
            CloseHandle(work);
            CloseHandle(done);
        }
        log << "CW " << hex << cw << dec << " poses " << n << " exact" << endl;
#endif
    }
    setCW(saved);
    VirtualFree(image, 0, MEM_RELEASE);
    FreeLibrary(crt);
    log << "PASS" << endl;
}
extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int)
{
    ofstream log("result");
    try
    {
        verify(log);
    }
    catch (const exception &e)
    {
        log << e.what() << endl;
    }
}
