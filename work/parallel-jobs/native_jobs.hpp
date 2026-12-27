#pragma once
// One owner submits, polls, cancels and retires. Only workers block on the queue.
// Work owns its data until taken or discarded. It must never borrow a live game object.
#include <array>
#include <atomic>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <windows.h>

namespace bf2oe_jobs
{
enum class Poll
{
    stale,
    pending,
    ready,
    failed
};
// Tickets are local to the pool instance and must not outlive it.
struct Ticket
{
    uint64_t epoch = 0, id = 0;
    unsigned slot = 0;
    explicit operator bool() const
    {
        return id != 0;
    }
};

template <class Work, unsigned N = 32, unsigned MaxThreads = 4> class Pool
{
    static_assert(N > 0 && MaxThreads > 0 && N <= 4096 && MaxThreads <= 64);
    static_assert(std::is_nothrow_move_assignable_v<Work> && std::is_nothrow_default_constructible_v<Work>);
    struct alignas(64) Slot
    {
        std::atomic<bool> done{false}, cancelled{false};
        uint64_t id = 0;
        bool success = false;
        Work job;
    };
    std::array<Slot, N> slots{};
    std::array<std::thread, MaxThreads> threads;
    // A slot stays occupied until its worker has popped the index and finished.
    // Hence a free slot also guarantees room in this single-producer FIFO.
    std::array<std::atomic<unsigned>, N> queue{};
    unsigned head = 0, tail = 0, cursor = 0;
    const unsigned workerCount;
    SRWLOCK consumers = SRWLOCK_INIT;
    uint64_t epoch = 1, next = 1;
    std::atomic<bool> stopping{false};
    HANDLE wake = nullptr;

    static void clear(Slot &s) noexcept
    {
        s.job = Work{};
        s.id = 0;
    }
    void loop() noexcept
    {
        while (WaitForSingleObject(wake, INFINITE) == WAIT_OBJECT_0)
        {
            AcquireSRWLockExclusive(&consumers);
            if (stopping.load())
            {
                ReleaseSRWLockExclusive(&consumers);
                return;
            }
            unsigned i = queue[head].load(std::memory_order_acquire);
            head = (head + 1) % N;
            ReleaseSRWLockExclusive(&consumers);
            Slot &s = slots[i];
            s.success = false;
            if (!s.cancelled.load())
            {
                try
                {
                    s.success = s.job.execute(s.cancelled);
                }
                catch (...)
                {
                    s.success = false;
                }
            }
            s.done.store(true, std::memory_order_release);
        }
    }
    void close() noexcept
    {
        stopping.store(true);
        retire();
        if (wake)
            ReleaseSemaphore(wake, MaxThreads, nullptr);
        for (auto &th : threads)
            if (th.joinable())
                th.join();
        if (wake)
            CloseHandle(wake);
    }
    Slot *lookup(Ticket t) noexcept
    {
        if (!t || t.slot >= N || t.epoch != epoch)
            return nullptr;
        auto &s = slots[t.slot];
        return s.id == t.id && !s.cancelled.load() ? &s : nullptr;
    }

  public:
    explicit Pool(unsigned workers) : workerCount(workers)
    {
        if (!workers || workers > MaxThreads)
            throw std::invalid_argument("worker count");
        wake = CreateSemaphoreW(nullptr, 0, N + MaxThreads, nullptr);
        if (!wake)
            throw std::runtime_error("worker semaphore");
        try
        {
            for (unsigned i = 0; i < workers; i++)
                threads[i] = std::thread([this] { loop(); });
        }
        catch (...)
        {
            close();
            throw;
        }
    }
    Pool(const Pool &) = delete;
    Pool &operator=(const Pool &) = delete;
    // Only during final shutdown, outside engine callbacks and the loader lock.
    ~Pool()
    {
        close();
    }
    Ticket submit(Work &&job) noexcept
    {
        if (!next || !epoch || stopping.load())
            return {};
        for (unsigned k = 0; k < N; k++)
        {
            const unsigned i = cursor;
            cursor = (cursor + 1) % N;
            Slot &s = slots[i];
            if (s.id && !(s.cancelled.load() && s.done.load(std::memory_order_acquire)))
                continue;
            s.job = std::move(job);
            s.done.store(false);
            s.cancelled.store(false);
            s.id = next++;
            queue[tail].store(i, std::memory_order_release);
            if (!ReleaseSemaphore(wake, 1, nullptr))
            {
                job = std::move(s.job);
                s.id = 0;
                return {};
            }
            tail = (tail + 1) % N;
            return {epoch, s.id, i};
        }
        return {};
    }
    Poll take(Ticket t, Work &result) noexcept
    {
        auto s = lookup(t);
        if (!s)
            return Poll::stale;
        if (!s->done.load(std::memory_order_acquire))
            return Poll::pending;
        bool ok = s->success;
        if (ok)
            result = std::move(s->job);
        clear(*s);
        return ok ? Poll::ready : Poll::failed;
    }
    void cancel(Ticket t) noexcept
    {
        if (auto s = lookup(t))
            s->cancelled.store(true);
    }
    // Retire a map without waiting for outstanding reads of immutable snapshots.
    void retire() noexcept
    {
        if (epoch)
            ++epoch;
        for (auto &s : slots)
            if (s.id)
                s.cancelled.store(true);
    }
    // Reap retired payloads from owner maintenance, even while the pool is idle.
    unsigned reap() noexcept
    {
        unsigned remaining = 0;
        for (auto &s : slots)
            if (s.id && s.cancelled.load())
            {
                if (s.done.load(std::memory_order_acquire))
                    clear(s);
                else
                    ++remaining;
            }
        return remaining;
    }
    // Only for a complete, immutable, independent batch. Owner callbacks must not re-enter the pool. make(i) returns a
    // fresh job by value. Consume the outputs in input order after this function returns.
    struct Counts
    {
        unsigned used = 0, fallback = 0, rejected = 0;
    };
    // Estimate only for roughly equal costs. Pass keepLocal=count for very small jobs.
    unsigned ownerShare(unsigned count) const noexcept
    {
        return count / (workerCount + 1) + (count % (workerCount + 1) != 0);
    }
    template <class Factory> Counts ordered(unsigned count, Work *output, Factory make, unsigned keepLocal)
    {
        if (count > N || keepLocal > count || (count && !output))
            throw std::invalid_argument("batch bounds");
        std::array<Ticket, N> tickets{};
        Counts stats;
        const std::atomic<bool> noCancel{false};
        try
        {
            for (unsigned i = count; i > keepLocal;)
            {
                --i;
                tickets[i] = submit(make(i));
                if (!tickets[i])
                    stats.rejected++;
            }
            for (unsigned i = 0; i < count; i++)
            {
                if (tickets[i])
                {
                    auto state = take(tickets[i], output[i]);
                    if (state == Poll::ready)
                    {
                        stats.used++;
                        continue;
                    }
                    cancel(tickets[i]);
                    stats.fallback++;
                }
                output[i] = make(i);
                if (!output[i].execute(noCancel))
                    throw std::runtime_error("owner execution failed");
            }
        }
        catch (...)
        {
            for (auto ticket : tickets)
                cancel(ticket);
            throw;
        }
        return stats;
    }
    uint64_t workerCycles()
    {
        uint64_t sum = 0;
        for (auto &th : threads)
            if (th.joinable())
            {
                ULONG64 cycles;
                if (!QueryThreadCycleTime(th.native_handle(), &cycles))
                    throw std::runtime_error("worker CPU");
                sum += cycles;
            }
        return sum;
    }
};
} // namespace bf2oe_jobs
