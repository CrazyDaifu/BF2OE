#pragma once
#include "apply/apply_manager.hpp"

namespace hudreport {
// Render-thread observations only. No COM ownership and no draw authority.
// A pointer or viewport transition alone cannot identify a native Reset.
struct DeviceTrace {
    uint32_t device=0,thread=0,width=0,height=0;
    uint64_t target=0,losses=0,attemptedDrains=0,observation=0;
    bool ready=false,submitted=false;

    bool availability(uint32_t tid,uint32_t address,bool available,const hudmon::ManagerStats& stats)noexcept {
        if(observation&&thread==tid&&device==address&&ready==available&&
           losses==stats.lostObserved&&attemptedDrains==stats.beforeResetCalls)return false;
        thread=tid;device=address;ready=available;
        losses=stats.lostObserved;attemptedDrains=stats.beforeResetCalls;
        ++observation;submitted=false;target=0;width=height=0;
        return true;
    }

    bool firstDraw(uint32_t tid,uint32_t address,const hudbatchmath::DrawEvidence& view,
                   const hudapply::Outcome& result,const hudapply::Manager& manager)noexcept {
        const auto& stats=manager.monitorStats();
        if(!ready||!device||address!=device||tid!=thread||stats.lost||losses!=stats.lostObserved||
           attemptedDrains!=stats.beforeResetCalls||!manager.nativeFallbackSafe()||
           !view.viewportObserved||view.x||view.y||!view.target||view.target!=result.primaryTarget||!view.width||!view.height||
           view.width!=view.targetWidth||view.height!=view.targetHeight||
           result.protection!=hudapply::ProtectionReason::Admitted||
           result.disposition!=hudapply::Disposition::Submitted||!result.submitted||!result.applied||
           result.draw!=D3D_OK||result.restore!=D3D_OK)return false;
        if(submitted&&target==view.target&&width==view.width&&height==view.height)return false;
        if(submitted)++observation;
        submitted=true;target=view.target;width=view.width;height=view.height;
        return true;
    }
};
}
