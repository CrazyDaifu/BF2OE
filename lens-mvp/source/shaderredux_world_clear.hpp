#pragma once

#include <d3d9.h>
#include <cstdint>

namespace bf2oe_v1_clear {
// Borrowed identities for the world view inside one forwarded Clear.
struct Domain {
    std::uintptr_t device=0, color=0, depth=0;
    D3DVIEWPORT9 viewport{};
    DWORD thread=0;

    bool matches(const Domain& other) const noexcept {
        const auto& a=viewport;
        const auto& b=other.viewport;
        return device&&color&&depth&&thread&&a.Width&&a.Height&&
            device==other.device&&color==other.color&&depth==other.depth&&thread==other.thread&&
            a.X==b.X&&a.Y==b.Y&&a.Width==b.Width&&a.Height==b.Height&&a.MinZ==b.MinZ&&a.MaxZ==b.MaxZ;
    }
};

enum class Finish {Rejected, OwnerVerified, Ready};

class State {
    enum class Step {Idle, AwaitBefore, AwaitAfter, Paired, Rejected};
    Step step_=Step::Idle;
    Domain expected_{};
    std::uint64_t localFrame_=0, lastLocalFrame_=0, lastProviderFrame_=0;
    bool haveLocalFrame_=false, seen_=false, owned_=false;

    void note_event() noexcept {
        seen_=true;
        if(!haveLocalFrame_||localFrame_>lastLocalFrame_)lastLocalFrame_=localFrame_;
        haveLocalFrame_=true;
    }

public:
    bool active() const noexcept {return step_!=Step::Idle;}
    bool seen() const noexcept {return seen_;}
    bool owned() const noexcept {return owned_;}

    bool begin(std::uint64_t localFrame,const Domain& expected) noexcept {
        if(active()){
            step_=Step::Rejected;
            return false;
        }
        step_=Step::AwaitBefore;
        seen_=false;
        localFrame_=localFrame;
        expected_=expected;
        return true;
    }

    // True permits staging the mask. An owner-acquisition pair draws nothing.
    bool before(std::uint64_t providerFrame,HRESULT result,const Domain& current) noexcept {
        if(!active())return false;
        const bool newLocalFrame=!haveLocalFrame_||localFrame_>lastLocalFrame_;
        note_event();
        if(step_!=Step::AwaitBefore||!newLocalFrame||providerFrame<=lastProviderFrame_||
           result!=S_OK||!expected_.matches(current)){
            step_=Step::Rejected;
            return false;
        }
        lastProviderFrame_=providerFrame;
        step_=Step::AwaitAfter;
        return owned_;
    }

    void after(std::uint64_t providerFrame,HRESULT result,const Domain& current) noexcept {
        if(!active())return;
        note_event();
        step_=step_==Step::AwaitAfter&&providerFrame==lastProviderFrame_&&result==S_OK&&
            expected_.matches(current)?Step::Paired:Step::Rejected;
    }

    void reject() noexcept {
        if(!active())return;
        note_event();
        step_=Step::Rejected;
    }

    Finish finish(HRESULT actual,const Domain& returned) noexcept {
        const bool valid=step_==Step::Paired&&actual==S_OK&&expected_.matches(returned);
        step_=Step::Idle;
        seen_=false;
        if(!valid)return Finish::Rejected;
        if(owned_)return Finish::Ready;
        owned_=true;
        return Finish::OwnerVerified;
    }

    void reset() noexcept {
        // The provider's frame sequence stays monotonic over a device Reset.
        step_=Step::Idle;
        seen_=owned_=haveLocalFrame_=false;
    }
};
}
