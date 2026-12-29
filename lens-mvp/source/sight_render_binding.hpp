#pragma once
#include "sight_probe_service.hpp"
#include "sight_mesh_acquisition.hpp"
#include "sight_pose_source.hpp"

namespace bf2oe_sight_render {
using bf2oe_ads_sight::Owner;
using bf2oe_sight_pose::Projection;
struct View {
    Owner owner;
    Projection projection;
    unsigned thread,generation,revision,ownerId,proof,at,partCount,resumeEpoch,resumeProof;
    bool ordinary,submitted;
};
static SRWLOCK lock=SRWLOCK_INIT;
static View view{};
static unsigned sequence=0;
// A ticket can outlive a reload, but lens suppression requires a fresh
// first-person draw in this scene. No second worker request or wait.
static thread_local uintptr_t sceneDevice=0;
static thread_local unsigned drawnView=0;
static void begin_scene(uintptr_t device){sceneDevice=device;drawnView=0;}
struct OverlayView {unsigned instance=0,mesh=0,lod=0,revision=0;};
static OverlayView fullscreen(uintptr_t device,unsigned actor,unsigned weapon,unsigned zoom,unsigned level){
    OverlayView result{};
    if(!drawnView||sceneDevice!=device||!TryAcquireSRWLockShared(&lock))return result;
    const auto& o=view.owner;
    if(view.ownerId==drawnView&&view.proof&&view.thread==GetCurrentThreadId()&&
       o.actor==actor&&o.weapon==weapon&&o.zoom==zoom&&o.level==level&&!o.branch&&
       view.generation==bf2oe_sight::Generation()&&view.revision==bf2oe_sight::Revision(o.meshTemplate))
        result={o.renderer,o.meshTemplate,o.lod,view.revision};
    ReleaseSRWLockShared(&lock);
    return result;
}
static HMODULE retainedRenderer;
static bool installed;

static bool same(const Owner& a,const Owner& b) {
    return std::memcmp(&a,&b,sizeof(a))==0;
}
static bool sameResourceOwner(const Owner& old,const Owner& current) {
    if(old.aimEpoch==current.aimEpoch)return same(old,current);
    Owner expected=old;
    expected.aimEpoch=current.aimEpoch;
    return same(expected,current);
}
static bool same(const Projection& a,const Projection& b) {
    return a.id==b.id&&a.slopeX==b.slopeX&&a.slopeY==b.slopeY&&a.nearZ==b.nearZ;
}
static unsigned next() {return sequence>=bf2oe_ads_sight::ResumeRequest-1u?0u:++sequence;}

static bf2oe_sight::Sight sightKey() {
    const auto& o=view.owner;
    const auto& p=view.projection;
    return {o.meshTemplate,view.ownerId,o.lod,o.branch,o.level,p.id,p.slopeX,p.slopeY,p.nearZ};
}

static void __cdecl capture(const Owner& owner,const Projection& projection,
                             const bf2oe_sight_pose::Matrix (&matrices)[16],unsigned partCount,bool checkOnly) {
    drawnView=0;
    if(!TryAcquireSRWLockExclusive(&lock))return;
    const unsigned generation=bf2oe_sight::Generation(),revision=bf2oe_sight::Revision(owner.meshTemplate);
    const unsigned thread=GetCurrentThreadId();
    if(!generation||!revision) {
        view={};
        ReleaseSRWLockExclusive(&lock);
        return;
    }
    // Liveness and permission to sample geometry are independent. Every
    // validated draw refreshes the former, even during movement or playback.
    const bool sameResource=view.ownerId && sameResourceOwner(view.owner,owner) && same(view.projection,projection) &&
        view.thread==thread && view.generation==generation && view.revision==revision && view.partCount==partCount;
    if(!sameResource){
        view={owner,projection,thread,generation,revision,next(),0,0,partCount,0,0,false,false};
    } else if(view.owner.aimEpoch!=owner.aimEpoch){
        // A new ADS epoch needs a fresh ticket. Only a validated draw of
        // the same resource can promote the provisional reentry ticket.
        view.owner=owner;
        if(view.proof)view.proof=view.resumeEpoch==owner.aimEpoch&&view.resumeProof?view.resumeProof:next();
        view.resumeEpoch=view.resumeProof=0;
    }
    if(view.ownerId){
        view.at=GetTickCount();
        if(view.proof)drawnView=view.ownerId;
        if(!view.proof&&!view.ordinary){
            int result=bf2oe_sight::Unknown;
            if(owner.idleBundle && owner.lod && partCount==1){
                bf2oe_sight::Matrix basis;
                static_assert(sizeof(basis)==sizeof(owner.idleBasis),"ADS reference layout");
                std::memcpy(&basis,owner.idleBasis,sizeof(basis));
                view.submitted=true;
                result=bf2oe_sight::Observe(sightKey(),&basis,1);
            } else if(!checkOnly&&owner.idleBundle){
                bf2oe_sight::Matrix parts[16];
                static_assert(sizeof(parts)==sizeof(matrices),"Sight matrix handoff");
                std::memcpy(parts,matrices,partCount*sizeof(parts[0]));
                view.submitted=true;
                result=bf2oe_sight::Observe(sightKey(),parts,partCount);
            } else if(view.submitted){
                // A settled idle submission can finish during a dynamic draw.
                result=bf2oe_sight::Collect(sightKey(),partCount);
            }
            if(result==bf2oe_sight::Overlay){view.proof=next();drawnView=view.ownerId;}
            if(result==bf2oe_sight::Normal)view.ordinary=true;
        }
    }
    ReleaseSRWLockExclusive(&lock);
}

static int resolve(const Owner& owner,unsigned& proof) {
    using namespace bf2oe_ads_sight;
    if(!view.ownerId)return bf2oe_sight::Revision(owner.meshTemplate)?NoDraw:NoRevision;
    if(view.thread!=GetCurrentThreadId())return WrongThread;
    // An idle classification belongs to the model, not to the current
    // reload pose. Reissue only after an explicit new ADS edge. No change
    // to the original draw timestamp, projection, owner or worker cache key.
    if(proof==ResumeRequest&&same(view.owner,owner))proof=0;
    if(proof==ResumeRequest||(proof&&proof==view.resumeProof)){
        if(!owner.aimEpoch||owner.aimEpoch==view.owner.aimEpoch||!sameResourceOwner(view.owner,owner))return ChangedView;
        if(view.generation!=bf2oe_sight::Generation()||
           view.revision!=bf2oe_sight::Revision(owner.meshTemplate))return NoRevision;
        if(!view.proof)return proof==ResumeRequest?NoDraw:LostProof;
        if(proof==ResumeRequest){
            // The native member and its carried display can overlap in the
            // same hierarchy. They must share one ticket for this ADS edge.
            if(view.resumeEpoch!=owner.aimEpoch||!view.resumeProof){
                view.resumeEpoch=owner.aimEpoch;
                view.resumeProof=next();
            }
            if(!view.resumeProof)return LostProof;
            proof=view.resumeProof;
        }
        return view.resumeEpoch==owner.aimEpoch?Fullscreen:LostProof;
    }
    if(!same(view.owner,owner))return ChangedView;
    if(proof&&proof!=view.proof)return LostProof;
    if(!proof&&DWORD(GetTickCount()-view.at)>250u)return StaleDraw;
    // The near view is shared across passes. Only the actual ADS draw owns
    // its projection. capture() changes ownerId on a new projection, and
    // sightKey() binds collection to the last validated draw.
    // The worker cache is short-lived. A confirmed decision belongs to the
    // displayed resource until its identity, projection or revision changes.
    const int result=view.proof?bf2oe_sight::Overlay:
        view.ordinary?bf2oe_sight::Normal:bf2oe_sight::Collect(sightKey(),view.partCount);
    if(view.generation!=bf2oe_sight::Generation()||view.revision!=bf2oe_sight::Revision(owner.meshTemplate))
        return NoRevision;
    if(result==bf2oe_sight::Pending)return ProbePending;
    if(result==bf2oe_sight::NoPacket)return GeometryUnavailable;
    if(result==bf2oe_sight::Normal){view.ordinary=true;return Ordinary;}
    if(result!=bf2oe_sight::Overlay)return Unresolved;
    if(!view.proof)view.proof=next();
    proof=view.proof;
    return proof?Fullscreen:LostProof;
}

static int __cdecl lookup(Owner* owner,unsigned* proof) {
    if(!owner||owner->size!=sizeof(*owner)||!proof)return bf2oe_ads_sight::InvalidOwner;
    if(owner->verifiedParts==bf2oe_ads_sight::PartQuery&&!*proof){
        return bf2oe_sight_mesh::splitParts(owner->meshTemplate,owner->lod,owner->verifiedParts)
            ?bf2oe_ads_sight::PartReply:bf2oe_ads_sight::NoRevision;
    }
    if(!TryAcquireSRWLockExclusive(&lock))return bf2oe_ads_sight::Busy;
    owner->verifiedParts=0;
    const int status=resolve(*owner,*proof);
    if(status==bf2oe_ads_sight::Fullscreen)owner->verifiedParts=view.partCount;
    ReleaseSRWLockExclusive(&lock);
    return status;
}

static bf2oe_ads_sight::Lookup bind(HMODULE renderer,bf2oe_ads_sight::Read read,const char*& stage) {
    stage="ads_sight_renderer_unavailable";
    if(retainedRenderer)return installed&&retainedRenderer==renderer?&lookup:nullptr;
    if(!renderer||!read||GetModuleHandleW(L"RendDX9.dll")!=renderer)return nullptr;
    HMODULE retained=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
        reinterpret_cast<LPCWSTR>(renderer),&retained))return nullptr;
    stage="ads_sight_worker_failed";
    if(!bf2oe_sight::Start()) {FreeLibrary(retained);return nullptr;}
    stage="ads_sight_mesh_unavailable";
    if(!bf2oe_sight_mesh::Install(renderer)) {bf2oe_sight::Stop();FreeLibrary(retained);return nullptr;}
    // The renderer and the DLL owning its published hooks stay resident.
    retainedRenderer=retained;
    stage="ads_sight_projection_unavailable";
    installed=bf2oe_sight_pose::install(renderer,read,&capture);
    if(!installed) {bf2oe_sight_mesh::Disable();bf2oe_sight::Stop();}
    return installed?&lookup:nullptr;
}
}
