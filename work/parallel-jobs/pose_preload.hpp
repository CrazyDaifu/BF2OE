#pragma once
// Windows x86. No engine pointers are read by background code. A registered
// resource must remain immutable until its explicit release or replacement.
#include "native_jobs.hpp"
#include <cstring>
#include <memory>

namespace bf2oe_jobs::animation
{
struct Frame
{
    float q[4], p[3];
};
struct Identity
{
    uintptr_t resource, mapping, tracks;
    unsigned frames, count, precision;
    bool operator==(const Identity &b) const noexcept
    {
        return resource == b.resource && mapping == b.mapping && tracks == b.tracks && frames == b.frames &&
               count == b.count && precision == b.precision;
    }
};
struct Handle
{
    uint64_t generation = 0;
    unsigned index = 0;
    explicit operator bool() const noexcept
    {
        return generation != 0;
    }
};

struct Buffer
{
    size_t &used;
    size_t charge;
    const unsigned length;
    const unsigned short control;
    std::unique_ptr<unsigned char[]> source;
    std::unique_ptr<Frame[]> table;
    uint16_t ids[255];
    Buffer(size_t &bytes, unsigned n, unsigned samples, unsigned short cw, const unsigned char *src)
        : used(bytes), charge(n + samples * sizeof(Frame)), length(n), control(cw), source(new unsigned char[n]),
          table(new Frame[samples])
    {
        std::memcpy(source.get(), src, n);
        used += charge;
    }
    // Move only the enclosing unique_ptr. Destruction and accounting are owner-only.
    Buffer(const Buffer &) = delete;
    void discardSource() noexcept
    {
        if (source)
        {
            source.reset();
            charge -= length;
            used -= length;
        }
    }
    ~Buffer()
    {
        used -= charge;
    }
};
inline unsigned word(const unsigned char *p) noexcept
{
    return p[0] | (unsigned(p[1]) << 8);
}
inline unsigned dword(const unsigned char *p) noexcept
{
    return word(p) | (word(p + 2) << 16);
}
inline unsigned short controlWord() noexcept
{
    unsigned short cw;
    __asm { fnstcw cw }
    return cw;
}
struct Decode
{
    std::unique_ptr<Buffer> data;
    bool execute(const std::atomic<bool> &cancel)
    {
        Buffer &b = *data;
        struct FloatScope
        {
            alignas(16) unsigned char saved[512];
            explicit FloatScope(unsigned short cw)
            {
                auto p = saved;
                __asm {
                    mov eax,p
                    fxsave [eax]
                    fninit
                    fldcw cw
                }
            }
            ~FloatScope()
            {
                auto p = saved;
                __asm {
                    mov eax,p
                    fxrstor [eax]
                }
            }
        } scope(b.control);
        const auto src = b.source.get();
        unsigned count = word(src + 4);
        unsigned at = 6 + 2 * count;
        if (!count || count > 255 || at + 5 > b.length)
            return false;
        const unsigned frames = dword(src + at), precision = src[at + 4];
        // The worker never trusts sizes beyond the actual owned allocations.
        if (!frames || frames > 1024 || !precision || precision > 16 ||
            frames * count * sizeof(Frame) != b.charge - b.length)
            return false;
        at += 5;
        int divisor = (1 << precision) - 1;
        const float rotationScale = 1.0f / 32767.0f;
        for (unsigned j = 0; j < count; ++j)
        {
            if (cancel.load(std::memory_order_relaxed) || at + 2 > b.length)
                return false;
            b.ids[j] = uint16_t(word(src + 6 + 2 * j));
            if (b.ids[j] == 0xffff)
                return false;
            for (unsigned i = 0; i < j; ++i)
                if (b.ids[j] == b.ids[i])
                    return false;
            unsigned total = word(src + at);
            at += 2;
            for (unsigned axis = 0; axis < 7; ++axis)
            {
                if (at + 2 > b.length)
                    return false;
                const unsigned words = word(src + at);
                at += 2;
                const unsigned end = at + 2 * words;
                if (words > total || end > b.length)
                    return false;
                total -= words;
                unsigned f = 0;
                while (at < end)
                {
                    const unsigned run = src[at] & 127, step = src[at + 1];
                    const bool same = (src[at] & 128) != 0;
                    if (!run || run > frames - f || step != (same ? 2u : run + 1) || at + 2 * step > end)
                        return false;
                    const unsigned next = at + step * 2;
                    at += 2;
                    for (unsigned k = 0; k < run; k++)
                    {
                        auto &frame = b.table[f++ * count + j];
                        auto bits = word(src + at);
                        int v = bits < 32768 ? int(bits) : int(bits) - 65536;
                        float result;
                        // Match B420 7FFD90 signed samples and the different scale widths.
                        if (axis < 4)
                        {
                            __asm {
                                fld rotationScale
                                fimul v
                                fstp result
                            }
                            frame.q[axis] = result;
                        }
                        else
                        {
                            __asm {
                                fld1
                                fidiv divisor
                                fimul v
                                fstp result
                            }
                            frame.p[axis - 4] = result;
                        }
                        if (!same)
                            at += 2;
                    }
                    at = next;
                }
                if (f != frames)
                    return false;
            }
            if (total)
                return false;
        }
        return at == b.length;
    }
};

// One owner. No waiting or allocation on the read path. The caller always
// retains the native source for misses and remains responsible for the cursor.
template <unsigned Capacity = 32, class Job = Decode> class Cache
{
    struct Entry
    {
        Identity key{};
        Handle handle{};
        Ticket pending{};
        bool published = false;
        std::unique_ptr<Buffer> active;
    };
    size_t used = 0, limit;
    uint64_t next = 1;
    Entry slots[Capacity];
    Pool<Job, Capacity> pool;
    Entry *find(Handle h) noexcept
    {
        if (!h || h.index >= Capacity)
            return nullptr;
        auto &e = slots[h.index];
        return e.handle.generation == h.generation ? &e : nullptr;
    }

  public:
    Cache(unsigned threads, size_t budget) : limit(budget), pool(threads)
    {
    }
    // Payload only. Compressed input is released by maintain(), never on lookup.
    size_t bytes() const noexcept
    {
        return used;
    }
    uint64_t workerCycles()
    {
        return pool.workerCycles();
    }
    void release(Handle h) noexcept
    {
        auto e = find(h);
        if (!e)
            return;
        pool.cancel(e->pending);
        e->handle = {};
    }
    void retire() noexcept
    {
        pool.retire();
        for (auto &e : slots)
            e.handle = {};
    }
    unsigned maintain() noexcept
    {
        for (auto &e : slots)
        {
            if (!e.handle)
                e.active.reset();
            else if (e.active)
                e.active->discardSource();
        }
        return pool.reap();
    }
    // The file bytes are still valid here. The engine may release them before
    // setting its loaded byte; publish() is a separate owner-side operation.
    Handle begin(Identity key, const unsigned char *raw, size_t length) noexcept
    {
        // Invalidate before checking the replacement: even a rejected new
        // resource must not inherit an old table at the same address.
        for (auto &e : slots)
            if (e.handle && e.key.resource == key.resource)
                release(e.handle);
        maintain();
        auto cw = controlWord();
        if (!next || !key.resource || !key.mapping || !key.tracks || !raw || !key.count || key.count > 255 ||
            key.frames < 2 || key.frames > 1024 || !key.precision || key.precision > 16 || length > 4 * 1024 * 1024 ||
            length < 11 + 2 * key.count || dword(raw) != 4 || word(raw + 4) != key.count ||
            dword(raw + 6 + 2 * key.count) != key.frames || raw[10 + 2 * key.count] != key.precision ||
            (cw & 0xc3f) != 0x3f || (cw & 0x300) == 0x100)
            return {};
        unsigned samples = key.count * key.frames;
        if (length + samples * sizeof(Frame) > limit - used)
            return {};
        for (unsigned i = 0; i < Capacity; i++)
            if (!slots[i].handle)
            {
                Job job;
                try
                {
                    job.data = std::make_unique<Buffer>(used, unsigned(length), samples, cw, raw);
                }
                catch (const std::bad_alloc &)
                {
                    return {};
                }
                Ticket ticket = pool.submit(std::move(job));
                if (!ticket)
                    return {};
                auto &e = slots[i];
                e.published = false;
                e.pending = ticket;
                e.key = key;
                e.handle = {next++, i};
                return e.handle;
            }
        return {};
    }
    bool publish(Handle h, const Identity &current) noexcept
    {
        auto e = find(h);
        if (!e)
            return false;
        if (!(e->key == current))
        {
            release(h);
            return false;
        }
        e->published = true;
        return true;
    }
    Poll poll(Handle h) noexcept
    {
        auto e = find(h);
        if (!e)
            return Poll::stale;
        if (!e->published)
            return Poll::pending;
        if (e->active)
            return Poll::ready;
        Job result;
        auto status = pool.take(e->pending, result);
        if (status == Poll::ready)
            e->active = std::move(result.data);
        else if (status != Poll::pending)
            release(h);
        return status;
    }
    bool pair(Handle h, const Identity &key, unsigned bone, unsigned track, unsigned first, unsigned second, Frame &a,
              Frame &b) noexcept
    {
        auto e = find(h);
        if (!e || !bone || !(e->key == key) || track >= key.count || first >= key.frames || second >= key.frames)
            return false;
        if (!e->active && poll(h) != Poll::ready)
            return false;
        auto &table = *e->active;
        if (table.control != controlWord() || table.ids[track] != bone)
            return false;
        a = table.table[first * key.count + track];
        b = table.table[second * key.count + track];
        return true;
    }
};
} // namespace bf2oe_jobs::animation
