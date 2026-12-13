#pragma once
#include <stdint.h>

// Synchronous material scope for independently verified R6/A8 layouts.
// Each bridge binds its own physical identity before enabling this reader.
namespace r6bridge {
enum class MaterialClass : uint32_t { Unknown, KnownReject, Eligible };
enum class MaterialReason : uint32_t {
    None, NoIdentity, BadRecord, GeometryType, OldFormat, MaterialType,
    StringLayout, ReadFault, AlphaMismatch, TechniqueMismatch
};
struct MaterialSnapshot {
    MaterialClass classification;
    MaterialReason reason;
    uint32_t format, alpha;
    // Bounded owned diagnostic text; no material/string pointer escapes scope.
    uint32_t techniqueLength;
    char technique[32];
    bool eligible() const { return classification == MaterialClass::Eligible; }
};
struct Identity {
    uintptr_t rendererBase;
    bool boundExactR6;
    bool boundExactA8;
};
struct DipTuple {
    uint32_t device, type;
    int32_t base;
    uint32_t minimum, vertices, first, primitives;
};
inline bool Equal(const DipTuple& a, const DipTuple& b) {
    return a.device == b.device && a.type == b.type && a.base == b.base &&
        a.minimum == b.minimum && a.vertices == b.vertices &&
        a.first == b.first && a.primitives == b.primitives;
}
enum class DrawRole : uint32_t { Original, Auxiliary };
struct Token { uint64_t generation, epoch; };
struct Scope {
    Scope* previous;
    DipTuple tuple;
    MaterialSnapshot material;
    uint64_t generation, epoch, frame;
    uint32_t thread;
    bool consumed, active;
    uintptr_t geometry,record; // Borrowed only until this synchronous scope ends.
};
// One instance per thread. No locks, heap, OS calls, escaped object pointers,
// or cross-draw cache. An unknown inner call still masks the outer scope.
class ThreadScopes {
    Scope* top_;
    uint64_t epoch_, nextGeneration_, frame_;
    uint32_t thread_;
    bool hasFrame_, exhausted_;
    void BumpEpoch() {
        if (epoch_ == UINT64_MAX) exhausted_ = true;
        else ++epoch_;
    }
public:
    ThreadScopes() : top_(0), epoch_(1), nextGeneration_(0), frame_(0),
        thread_(0), hasFrame_(false), exhausted_(false) {}
    void NewFrame(uint32_t thread, uint64_t frame) {
        if (!thread || (thread_ && thread_ != thread)) {
            Invalidate(); return;
        }
        thread_ = thread;
        if (!hasFrame_ || frame_ != frame) {
            BumpEpoch(); frame_ = frame; hasFrame_ = true;
        }
    }
    void Invalidate() { BumpEpoch(); }
    void Begin(Scope& scope, uint32_t thread, uint64_t frame,
               const DipTuple& tuple, const MaterialSnapshot& material,uintptr_t geometry=0,uintptr_t record=0) {
        NewFrame(thread, frame);
        if (nextGeneration_ == UINT64_MAX) exhausted_ = true;
        else ++nextGeneration_;
        scope.previous = top_; scope.tuple = tuple; scope.material = material;
        scope.geometry=geometry;scope.record=record;
        scope.generation = nextGeneration_; scope.epoch = epoch_;
        scope.frame = frame; scope.thread = thread; scope.consumed = false;
        scope.active = true; top_ = &scope;
    }
    bool Current(uint32_t thread, uint64_t frame, Token& out) const {
        out.generation = 0; out.epoch = 0;
        if (exhausted_ || !top_ || !top_->active || !thread ||
            thread != thread_ || thread != top_->thread ||
            !hasFrame_ || frame != frame_ || frame != top_->frame ||
            top_->epoch != epoch_ || top_->consumed) return false;
        out.generation = top_->generation; out.epoch = top_->epoch; return true;
    }
    bool Consume(const Token& token, uint32_t thread, uint64_t frame,
                 const DipTuple& tuple, DrawRole role, MaterialSnapshot& out) {
        out = {MaterialClass::Unknown, MaterialReason::None, 0, 0};
        Token current = {};
        if (role != DrawRole::Original || !Current(thread, frame, current) ||
            token.generation != current.generation || token.epoch != current.epoch ||
            !Equal(top_->tuple, tuple)) return false;
        // Retire before invoking any consumer/GPU callback. A matched scope
        // can be Unknown or KnownReject; true never means eligible by itself.
        top_->consumed = true; out = top_->material; return true;
    }
    bool ConsumedCurrent(const Token& token,uint32_t thread,uint64_t frame) const {
        return !exhausted_&&top_&&top_->active&&top_->consumed&&thread&&
            thread==thread_&&thread==top_->thread&&hasFrame_&&frame==frame_&&frame==top_->frame&&
            top_->epoch==epoch_&&token.generation==top_->generation&&token.epoch==top_->epoch;
    }
    bool MarkerAddresses(const Token& token,uint32_t thread,uint64_t frame,uintptr_t& geometry,uintptr_t& record)const {
        geometry=record=0;if(!ConsumedCurrent(token,thread,frame))return false;
        geometry=top_->geometry;record=top_->record;return geometry&&record;
    }
    void End(Scope& scope, bool abnormal) {
        if (abnormal) Invalidate();
        // A non-LIFO owner error invalidates all tickets instead of publishing
        // a possibly dead previous pointer.
        if (top_ != &scope) { Invalidate(); top_ = 0; scope.active = false; return; }
        top_ = scope.previous; scope.active = false;
        // Restoring a pointer does not restore epoch or consumed state.
    }
    bool HasStack() const { return top_ != 0; }
};

// MSVC/x86 guarded implementation in R6MaterialRead.h.
MaterialSnapshot ReadMaterial(const Identity&, uintptr_t geometry, uintptr_t record);
}
