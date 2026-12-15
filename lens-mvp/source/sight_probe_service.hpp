#pragma once

#include <atomic>
#include <new>
#include <windows.h>
#include "sight_probe_core.hpp"

namespace bf2oe_sight {
constexpr int Pending=-2, NoPacket=-3;
namespace detail {
static_assert(sizeof(uintptr_t) == sizeof(U), "RendDX9 mesh identity is x86");
static_assert(std::atomic<uint64_t>::is_always_lock_free, "Mesh identity publication must be nonblocking");
inline std::atomic<uint64_t> sequence{0};
inline U ReserveSerial() noexcept {
    const uint64_t next = sequence.fetch_add(1) + 1;
    return next < UINT32_MAX ? static_cast<U>(next) : 0;
}

struct PageStore {
    static constexpr U Page = 4096, PageCount = 2048, RecordCount = 384, RecordPages = 70;
    struct Record {
        uintptr_t mesh;
        U lod, revision, count, vertexCount, faceCount, segmentCount, maxPart;
        bool reserved;
        uint16_t pages[RecordPages];
    };
    Byte bytes[PageCount][Page];
    uint16_t available[PageCount];
    Record records[RecordCount]{};
    U epoch = 0, free = 0;

    void Begin(U generation) noexcept {
        if (epoch == generation) return;
        epoch = generation;
        free = PageCount;
        for (U i = 0; i < PageCount; ++i) available[i] = static_cast<uint16_t>(i);
        for (auto& r : records) r.count = 0;
    }

    void Release(Record& record) noexcept {
        while (record.count) available[free++] = record.pages[--record.count];
    }

    void Forget(uintptr_t mesh, U revision) noexcept {
        for (auto& r : records) if (r.count && r.mesh == mesh && r.revision == revision) Release(r);
    }

    void Transfer(Record& record, Packet& packet, bool store) noexcept {
        U cursor = 0;
        const auto copy = [&](void* data, U length) noexcept {
            auto* out = static_cast<Byte*>(data);
            while (length) {
                const U span = Page - cursor % Page;
                const U count = length < span ? length : span;
                auto* page = bytes[record.pages[cursor / Page]] + cursor % Page;
                if (store) std::memcpy(page, out, count);
                else std::memcpy(out, page, count);
                cursor += count;
                out += count;
                length -= count;
            }
        };
        copy(packet.segments, record.segmentCount * sizeof(Segment));
        copy(packet.vertices, record.vertexCount * sizeof(Vertex));
        copy(packet.indices, record.faceCount * 3 * sizeof(uint16_t));
    }

    bool Offer(uintptr_t mesh, U lod, U revision, Packet& packet) noexcept {
        const U length = packet.segmentCount * sizeof(Segment) + packet.vertexCount * sizeof(Vertex) +
            packet.faceCount * 3 * sizeof(uint16_t);
        const U needed = (length + Page - 1) / Page;
        if (!needed || needed > RecordPages) return false;
        Record* destination = nullptr;
        for (auto& r : records) {
            if (r.count && r.mesh == mesh) {
                if (r.revision != revision) Release(r);
                else if (r.lod == lod) return true;
            }
            if (!r.count) destination = &r;
        }

        // Find all required space before evicting. Prefer retaining smaller
        // packets to avoid one model displacing many others.
        Record* victims[RecordPages];
        U victimCount = 0, remaining = free;
        while (!destination || remaining < needed) {
            Record* largest = nullptr;
            for (auto& r : records) {
                if (!r.reserved && r.count > needed && (!largest || r.count > largest->count)) largest = &r;
            }
            if (!largest || victimCount == RecordPages) {
                while (victimCount) victims[--victimCount]->reserved = false;
                return false;
            }
            largest->reserved = true;
            victims[victimCount++] = largest;
            destination = largest;
            remaining += largest->count;
        }
        for (U i = 0; i < victimCount; ++i) {
            victims[i]->reserved = false;
            Release(*victims[i]);
        }
        auto& out = *destination;
        out.mesh = mesh; out.lod = lod; out.revision = revision; out.count = needed;
        out.vertexCount = packet.vertexCount; out.faceCount = packet.faceCount; out.segmentCount = packet.segmentCount;
        out.maxPart = packet.maxPart; out.reserved = false;
        for (U i = 0; i < needed; ++i) out.pages[i] = available[--free];
        Transfer(out, packet, true);
        return true;
    }

    bool Take(uintptr_t mesh, U lod, U revision, Packet& packet) noexcept {
        for (auto& r : records) {
            if (!r.count || r.mesh != mesh || r.lod != lod || r.revision != revision) continue;
            packet.vertexCount = r.vertexCount; packet.faceCount = r.faceCount; packet.segmentCount = r.segmentCount;
            packet.maxPart = r.maxPart;
            Transfer(r, packet, false);
            return true;
        }
        return false;
    }
};

// This guard only surrounds the synchronous copy from the native loader.
// The claimed mailbox is always released, including on a failed memory read.
inline bool CaptureGuarded(const Borrowed& source, U lod, Packet& out) noexcept {
    __try { return Capture(source, lod, out); }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
        GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return false; }
}

struct Service {
    static constexpr U IdentitySlots = 4096, CacheSlots = 8, RetryMs = 250, ProofMs = 1000;
    enum UState : U { Free, Writing, Ready, Done };
    struct Incoming {
        std::atomic<U> state{Free};
        uintptr_t mesh;
        U epoch, lod, revision;
        Packet packet;
    };
    struct Key {
        Sight sight;
        U epoch, revision, partCount;
        bool operator==(const Key& other) const noexcept {
            return epoch == other.epoch && revision == other.revision && partCount == other.partCount && sight == other.sight;
        }
    };
    struct Cached { Key key; U when; int result; };

    HANDLE signal = nullptr, worker = nullptr;
    std::atomic<bool> running{true};
    std::atomic<U> epoch{0};
    std::atomic<uint64_t> identities[IdentitySlots]{};
    SRWLOCK identityWrite = SRWLOCK_INIT;
    SRWLOCK storeLock = SRWLOCK_INIT, displayLock = SRWLOCK_INIT;
    Incoming incoming[4];
    PageStore store;
    Packet work;
    Point projected[MaxSegmentItems];
    Cached cache[CacheSlots]{};
    U nextCache = 0;
    std::atomic<U> requestState{Free};
    Key request{}, previous{};
    Matrix parts[MaxParts];
    U requestedAt = 0, finishedAt = 0;
    int verdict = Unknown;
    Key missed{};
    U missedAt=0, missedVersion=0, workerVersion=0;
    // Stores are serialized by storeLock. A newly available packet cancels
    // negative caching even when it arrived after the worker released the lock.
    std::atomic<U> storeVersion{0};

    void Reset() noexcept {
        const U boundary = ReserveSerial();
        const U expected = boundary ? boundary : UINT32_MAX;
        U active = epoch.load();
        while (active < expected && !epoch.compare_exchange_weak(active, expected)) {}
        SetEvent(signal);
    }

    // Lookups stay lock-free. Only resource creation and retirement serialize
    // the short slot-selection step. No engine calls while this lock is held.
    static constexpr U Ways = 8;
    std::atomic<uint64_t>& Slot(uintptr_t mesh, U offset = 0) noexcept {
        const U start = ((static_cast<U>(mesh) >> 4) * 2654435761u) >> 20;
        return identities[(start + offset) % IdentitySlots];
    }

    U Revision(uintptr_t mesh) noexcept {
        if (!mesh) return 0;
        for (U i=0; i<Ways; ++i) {
            const uint64_t entry = Slot(mesh,i).load();
            if (static_cast<U>(entry) != mesh) continue;
            const U revision = static_cast<U>(entry >> 32);
            return revision > epoch.load() ? revision : 0;
        }
        return 0;
    }

    U BeginMesh(uintptr_t mesh) noexcept {
        if (!mesh) return 0;
        AcquireSRWLockExclusive(&identityWrite);
        U chosen=Ways;
        const U generation=epoch.load();
        for (U i=0; i<Ways; ++i) {
            const uint64_t entry=Slot(mesh,i).load();
            if (static_cast<U>(entry)==mesh) { chosen=i; break; }
            if (chosen==Ways && (entry>>32)<=generation) chosen=i;
        }
        const U revision=chosen==Ways ? 0 : ReserveSerial();
        if (revision>generation) Slot(mesh,chosen).store((uint64_t(revision)<<32)|mesh);
        ReleaseSRWLockExclusive(&identityWrite);
        return revision && Revision(mesh)==revision ? revision : 0;
    }

    void RetireMesh(uintptr_t mesh) noexcept {
        if (!mesh) return;
        U revision=0;
        AcquireSRWLockExclusive(&identityWrite);
        for (U i=0; i<Ways; ++i) {
            auto& slot=Slot(mesh,i);
            const uint64_t entry=slot.load();
            if (static_cast<U>(entry)!=mesh) continue;
            revision=static_cast<U>(entry>>32);
            slot.store(0);
            break;
        }
        ReleaseSRWLockExclusive(&identityWrite);
        if (revision && TryAcquireSRWLockExclusive(&storeLock)) {
            store.Forget(mesh,revision);
            ReleaseSRWLockExclusive(&storeLock);
        }
    }

    bool Current(const Key& key) noexcept {
        return key.revision && Revision(key.sight.mesh) == key.revision && epoch.load() == key.epoch;
    }

    bool Store(Incoming& item) noexcept {
        const U generation = epoch.load();
        if (item.epoch != generation || Revision(item.mesh) != item.revision) return false;
        store.Begin(generation);
        if (!store.Offer(item.mesh, item.lod, item.revision, item.packet)) return false;
        storeVersion.store(storeVersion.load(std::memory_order_relaxed)+1,std::memory_order_release);
        return true;
    }

    bool Offer(const Borrowed& source, uintptr_t mesh, U lod, U revision) noexcept {
        const U generation = epoch.load();
        if (!revision || revision != Revision(mesh)) return false;
        for (auto& item : incoming) {
            U state = Free;
            if (!item.state.compare_exchange_strong(state, Writing)) continue;
            if (!CaptureGuarded(source, lod, item.packet) || epoch.load() != generation || Revision(mesh) != revision) {
                item.state.store(Free);
                return false;
            }
            item.mesh = mesh; item.lod = lod; item.epoch = generation; item.revision = revision;
            if (TryAcquireSRWLockExclusive(&storeLock)) {
                const bool retained = Store(item);
                ReleaseSRWLockExclusive(&storeLock);
                item.state.store(Free);
                return retained;
            }
            item.state.store(Ready);
            SetEvent(signal);
            return true;
        }
        return false;
    }

    int CachedResult(const Key& key, U now, bool& refresh) noexcept {
        if (!Current(key)) return Unknown;
        for (const auto& item : cache) {
            if (item.key == key && now - item.when < ProofMs) {
                refresh = now - item.when >= ProofMs - RetryMs;
                return item.result;
            }
        }
        return Unknown;
    }

    // A null matrix set only collects an already finished matching request.
    int Resolve(const Sight& sight, const Matrix* matrices, U count) noexcept {
        const Key key{sight, epoch.load(), Revision(sight.mesh), count};
        if (!TryAcquireSRWLockExclusive(&displayLock)) return Unknown;
        const bool valid = sight.valid() && count && count <= MaxParts && Current(key);
        // Read the completion flag before sampling time so finishedAt cannot
        // appear to be in the future when the worker crosses a tick boundary.
        const bool done = requestState.load() == Done;
        const U now = GetTickCount();
        if (done && (matrices || (valid && request == key))) {
            if (valid && request == key && verdict == NoPacket) {
                missed=key;missedAt=finishedAt;missedVersion=workerVersion;
            }
            if (valid && request == key && (verdict == Normal || verdict == Overlay) && now - finishedAt < ProofMs) {
                Cached* out = nullptr;
                for (auto& item : cache) if (item.key == key) { out = &item; break; }
                if (!out) out = &cache[nextCache++ % CacheSlots];
                *out = {key, finishedAt, verdict};
            }
            requestState.store(Free);
        }
        bool refresh = false;
        int available = valid ? CachedResult(key, now, refresh) : Unknown;
        if (valid && available == Unknown) {
            if (!matrices && requestState.load()!=Free && request==key) available=Pending;
            else if (missed==key && now-missedAt<ProofMs &&
                     missedVersion==storeVersion.load(std::memory_order_acquire)) available=NoPacket;
        }
        if (matrices && (available == Unknown || refresh) && valid && requestState.load() == Free &&
            (!(previous == key) || now - requestedAt >= RetryMs)) {
            request = previous = key;
            requestedAt = now;
            std::memcpy(parts, matrices, count * sizeof(Matrix));
            requestState.store(Ready);
            SetEvent(signal);
        }
        ReleaseSRWLockExclusive(&displayLock);
        return available;
    }

    void Pump() noexcept {
        AcquireSRWLockExclusive(&storeLock);
        store.Begin(epoch.load());
        for (auto& item : incoming) if (item.state.load() == Ready) {
            Store(item);
            item.state.store(Free);
        }
        const bool hasRequest = requestState.load() == Ready;
        const bool ready = hasRequest && Current(request) && store.epoch == request.epoch &&
            store.Take(request.sight.mesh, request.sight.lod, request.revision, work);
        if (hasRequest && !ready) workerVersion=storeVersion.load(std::memory_order_relaxed);
        ReleaseSRWLockExclusive(&storeLock);
        if (!hasRequest) return;
        const int result = ready ? Decide(work, request.sight, parts, request.partCount, projected) : NoPacket;
        verdict = Current(request) ? result : Unknown;
        finishedAt = GetTickCount();
        requestState.store(Done);
    }

    static DWORD WINAPI Run(void* pointer) noexcept {
        auto& service = *static_cast<Service*>(pointer);
        while (WaitForSingleObject(service.signal, INFINITE) == WAIT_OBJECT_0 && service.running.load()) service.Pump();
        return 0;
    }
};

inline SRWLOCK lifetime = SRWLOCK_INIT;
inline Service* service = nullptr;
struct Live {
    bool entered = TryAcquireSRWLockShared(&lifetime) != FALSE;
    ~Live() { if (entered) ReleaseSRWLockShared(&lifetime); }
    Service* get() const noexcept { return entered ? service : nullptr; }
};
}

// Start and Stop belong to explicit component lifetime, outside DllMain. Resource
// writers serialize slot changes. Every draw and loader entry uses
// one try-lock at the lifetime boundary and fails closed if contested.
inline bool Start() noexcept {
    using namespace detail;
    AcquireSRWLockExclusive(&lifetime);
    const U epoch = !service ? ReserveSerial() : 0;
    if (epoch) {
        if (auto* next = new (std::nothrow) Service) {
            next->epoch.store(epoch);
            next->signal = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (next->signal) next->worker = CreateThread(nullptr, 0, &Service::Run, next, 0, nullptr);
            if (next->worker) service = next;
            else {
                if (next->signal) CloseHandle(next->signal);
                delete next;
            }
        }
    }
    const bool ready = service != nullptr;
    ReleaseSRWLockExclusive(&lifetime);
    return ready;
}

inline void Stop() noexcept {
    using namespace detail;
    AcquireSRWLockExclusive(&lifetime);
    if (auto* active = service) {
        service = nullptr;
        active->running.store(false);
        SetEvent(active->signal);
        WaitForSingleObject(active->worker, INFINITE);
        CloseHandle(active->worker);
        CloseHandle(active->signal);
        delete active;
    }
    ReleaseSRWLockExclusive(&lifetime);
}

inline U Generation() noexcept { detail::Live live; auto* active = live.get(); return active ? active->epoch.load() : 0; }
inline U BeginMesh(uintptr_t mesh) noexcept { detail::Live live; auto* active = live.get(); return active ? active->BeginMesh(mesh) : 0; }
inline U Revision(uintptr_t mesh) noexcept { detail::Live live; auto* active = live.get(); return active ? active->Revision(mesh) : 0; }
inline void RetireMesh(uintptr_t mesh) noexcept { detail::Live live; if (auto* active = live.get()) active->RetireMesh(mesh); }
inline bool Offer(const Borrowed& source, uintptr_t mesh, U lod, U revision) noexcept {
    detail::Live live;
    auto* active = live.get();
    return active && active->Offer(source, mesh, lod, revision);
}
inline int Observe(const Sight& sight, const Matrix* matrices, U partCount) noexcept {
    detail::Live live;
    auto* active = live.get();
    return active && matrices ? active->Resolve(sight, matrices, partCount) : Unknown;
}
inline int Collect(const Sight& sight, U partCount) noexcept {
    detail::Live live;
    auto* active = live.get();
    return active ? active->Resolve(sight, nullptr, partCount) : Unknown;
}
}
