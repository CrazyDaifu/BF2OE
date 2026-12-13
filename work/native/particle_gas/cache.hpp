#pragma once
#include <stdint.h>

// The native payload is PE32/i386. These aligned 32-bit operations are compiler
// intrinsics; this header introduces no Win32 imports or runtime allocation.
extern "C" long __cdecl _InterlockedCompareExchange(long volatile*,long,long);
extern "C" long __cdecl _InterlockedIncrement(long volatile*);
extern "C" long __cdecl _InterlockedDecrement(long volatile*);
#pragma intrinsic(_InterlockedCompareExchange)
#pragma intrinsic(_InterlockedIncrement)
#pragma intrinsic(_InterlockedDecrement)

namespace particle_gas {

enum class Classification : uint32_t { Unknown, Empty, NativeRequired };
enum class Decision : uint32_t { Native, SkipEmpty };

// Zero-initialize (Cache cache{}). No particle, template or candidate pointers
// are retained. Only the owner thread changes pass/classification fields;
// observed mutations may invalidate the revision from any thread.
class Cache {
    volatile long ownerThread_,revision_,mutationDepth_;
    uint32_t passDepth_,passSerial_,blocked_,scanning_;
    uintptr_t manager_;
    Classification classification_;
    long classifiedRevision_;

    static long load(const volatile long& value) noexcept {
        return _InterlockedCompareExchange(const_cast<volatile long*>(&value),0,0);
    }
    bool owner(uint32_t thread) const noexcept {
        return thread&&uint32_t(load(ownerThread_))==thread;
    }
    void forget() noexcept {
        manager_=0;classification_=Classification::Unknown;classifiedRevision_=0;
    }
    void blockPass() noexcept {
        blocked_=1;classification_=Classification::Unknown;
    }
    bool stable(uint32_t serial,uintptr_t manager,long revision) const noexcept {
        return passDepth_==1&&!blocked_&&passSerial_==serial&&manager_==manager&&
            load(mutationDepth_)==0&&load(revision_)==revision;
    }
public:
    // Pair every begin/end, including rejected nested passes. The first real
    // outer engine pass binds the owner TID for this Cache lifetime.
    void beginPass(uint32_t thread) noexcept {
        if(!thread)return;
        _InterlockedCompareExchange(&ownerThread_,long(thread),0);
        if(!owner(thread))return;
        if(passDepth_){++passDepth_;blockPass();return;}
        passDepth_=1;++passSerial_;blocked_=scanning_=0;forget();
    }
    void endPass(uint32_t thread) noexcept {
        if(!owner(thread)||!passDepth_)return;
        if(--passDepth_)return;
        ++passSerial_;blocked_=scanning_=0;forget();
    }

    // Pair at entry/exit of each covered writer, not only after its first
    // store. Depth preserves invalidation through nested create/drain/unload.
    void mutationBegin() noexcept {
        _InterlockedIncrement(&mutationDepth_);
        _InterlockedIncrement(&revision_);
    }
    void mutationEnd() noexcept {
        _InterlockedIncrement(&revision_);
        _InterlockedDecrement(&mutationDepth_);
    }

    // Run only after the original blur update and immunity prefix. reader()
    // classifies current live metadata and returns Empty only after a complete
    // stable scan; NativeRequired means gas exists or metadata cannot safely
    // be preclassified. It skips repeat probes in this pass, not native effects.
    // Unknown means a transient incomplete read and is never cached.
    template<class Reader>
    Decision query(uint32_t thread,uintptr_t manager,Reader&& reader) {
        if(!owner(thread)||passDepth_!=1||blocked_)return Decision::Native;
        if(scanning_){blockPass();return Decision::Native;}
        if(!manager){forget();return Decision::Native;}
        if(manager_!=manager){forget();manager_=manager;}
        if(load(mutationDepth_)!=0)return Decision::Native;
        const long revision=load(revision_);
        const uint32_t serial=passSerial_;
        if(classifiedRevision_==revision&&stable(serial,manager,revision)) {
            if(classification_==Classification::Empty)return Decision::SkipEmpty;
            if(classification_==Classification::NativeRequired)return Decision::Native;
        }
        classification_=Classification::Unknown;
        scanning_=1;
        const Classification result=reader();
        if(passSerial_==serial)scanning_=0;
        if(!stable(serial,manager,revision))return Decision::Native;
        if(result==Classification::Empty||result==Classification::NativeRequired) {
            classification_=result;classifiedRevision_=revision;
        }
        return result==Classification::Empty?Decision::SkipEmpty:Decision::Native;
    }
};

static_assert(sizeof(long)==4&&sizeof(uintptr_t)==4,"particle gas cache targets PE32/i386");
static_assert(sizeof(Cache)==40,"particle gas cache remains a small value state");

} // namespace particle_gas
