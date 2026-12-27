#pragma once
#include <d3d9.h>
#include <atomic>
#include <cstdint>
#include <ostream>

// All IDs are borrowed numeric observations. No reference escapes a probe.
// The device epoch belongs to one wrapper, not to a guessed COM lifetime.
namespace bf2oe_scene {
inline uint64_t now(){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return t.QuadPart;}
inline uint64_t creation(){
    FILETIME a{},b{},c{},d{};
    return GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d)?
        (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime:0;
}
struct Domain {
    uintptr_t color=0,depth=0;
    D3DVIEWPORT9 vp{};
    bool full()const{return color&&depth&&vp.Width&&vp.Height;}
    bool matches(const Domain& x)const{
        return full()&&color==x.color&&depth==x.depth&&vp.X==x.vp.X&&vp.Y==x.vp.Y&&
            vp.Width==x.vp.Width&&vp.Height==x.vp.Height;
    }
    void json(std::ostream& s)const{
        s<<"{\"color\":"<<color<<",\"depth\":"<<depth<<",\"viewport\":["<<vp.X<<','<<vp.Y<<','<<vp.Width<<','<<vp.Height<<"]}";
    }
};
struct Snapshot {
    Domain bound{};
    uintptr_t back=0;
    template<class Device> static Snapshot read(Device* d,const Domain* observed=nullptr){
        Snapshot x{};
        IDirect3DSurface9 *rt=nullptr,*ds=nullptr,*bb=nullptr;
        if(SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&bb)))x.back=uintptr_t(bb);
        if(observed)x.bound=*observed;
        else if(SUCCEEDED(d->GetRenderTarget(0,&rt)))x.bound.color=uintptr_t(rt);
        if(SUCCEEDED(d->GetDepthStencilSurface(&ds)))x.bound.depth=uintptr_t(ds);
        if(!observed&&FAILED(d->GetViewport(&x.bound.vp)))x.bound.vp={};
        if(ds)ds->Release();
        if(rt)rt->Release();
        if(bb)bb->Release();
        return x;
    }
};
struct Reset {
    static unsigned next(){static std::atomic<unsigned> n{0};return ++n;}
    const unsigned device=next();
    const uint64_t created=creation();
    unsigned attempt=0,generation=0,level=0;
    bool waiting=false,resources=false,uncertain=false;
    DWORD tid=0;
    unsigned begin(){
        if(level++)uncertain=true;
        waiting=resources=false;
        return ++attempt;
    }
    void finish(HRESULT hr){
        --level;
        if(hr==S_OK){
            ++generation;
            tid=GetCurrentThreadId();
            waiting=!uncertain;
        }
        if(!level)uncertain=false;
    }
};
// Values observed inside one Present interval. No renderer pointers are
// retained for use, and a draw preparation never authorizes a composite.
struct ModelTiming {
    unsigned weapon=0,zoom=0,level=0,lod=0;
    bool conflict=false;
    uint64_t poseQpc=0,matchQpc=0,submitQpc=0;
    void note(unsigned gun,unsigned currentZoom,unsigned currentLevel,unsigned displayed){
        if(!weapon){weapon=gun;zoom=currentZoom;level=currentLevel;lod=displayed;}
        else if(weapon!=gun||zoom!=currentZoom||level!=currentLevel||lod!=displayed)conflict=true;
    }
    void json(std::ostream& s)const{
        if(!weapon){s<<"null";return;}
        s<<"{\"weapon\":"<<weapon<<",\"zoom\":"<<zoom<<",\"level\":"<<level<<",\"displayedLod\":"<<lod
         <<",\"mixed\":"<<conflict<<",\"poseQpc\":"<<poseQpc<<",\"matchQpc\":"<<matchQpc
         <<",\"submitQpc\":"<<submitQpc<<'}';
    }
};
struct LensEvidence {
    unsigned sight=0,role=0,attachmentDepth=0,candidates=0,eligibleChannels=0,limit=0;
    const char* rejection=nullptr;
    const char* summary="not_sampled";
    unsigned pixels=0,channel=0,box[4]{},slots[4]{};
    bool valid=false,fullscreen=false;
    unsigned selection=0;
    void select(unsigned channels){
        ++selection;eligibleChannels=channels;
        summary="not_sampled";valid=false;pixels=channel=0;
    }
    void reject(const char* why){if(!rejection)rejection=why;}
    void json(std::ostream& s)const{
        s<<"{\"fullscreenSuppressed\":"<<fullscreen<<",\"sight\":"<<sight<<",\"role\":"<<role<<",\"attachmentDepth\":"<<attachmentDepth
         <<",\"candidates\":"<<candidates<<",\"eligibleChannels\":"<<eligibleChannels
         <<",\"materialSlots\":[";
        for(unsigned i=0;i<4;++i){
            if(i)s<<',';
            if(eligibleChannels&(1u<<i))s<<slots[i];else s<<"null";
        }
        s<<']'
         <<",\"firstReject\":\""<<(rejection?rejection:"none")<<"\",\"extentLimit\":"<<limit
         <<",\"sample\":\""<<summary<<"\",\"channel\":"<<channel<<",\"eligiblePixels\":";
        if(valid)s<<pixels;else s<<"null";
        s<<",\"bounds\":";
        if(valid&&box[2]>box[0])s<<'['<<box[0]<<','<<box[1]<<','<<box[2]<<','<<box[3]<<']';else s<<"null";
        s<<",\"boundsCenter\":";
        if(valid&&box[2]>box[0])s<<'['<<(box[0]+box[2])*.5<<','<<(box[1]+box[3])*.5<<']';else s<<"null";
        s<<'}';
    }
};
struct Frame {
    LensEvidence lens{};
    ModelTiming modelTiming{};
    uint64_t indexedDraws=0,candidateOrdinal=0,maskOrdinal=0;
    unsigned supportDraws=0,projectionGuides=0,predictedGuides=0,originX=0,originY=0;
    const char* maskStage="none";
    uint64_t interval=0,processStart=0,qpc=0;
    uintptr_t wrapperDevice=0,device=0,nativeDevice=0,back=0;
    unsigned epoch=0,generation=0,attempt=0,tid=0;
    Domain scene{},base{},pane{},composite{},swim{};
    unsigned rejectedAfterBoundary=0;
    unsigned earlyCandidates=0,lateCandidates=0,afterFailedClear=0;
    void candidate(){
        if(!clears)++earlyCandidates;
        else if(clearHr==S_OK)++lateCandidates;
        else ++afterFailedClear;
    }
    unsigned clearTid=0;
    uint64_t clearQpc=0;
    unsigned clears=0,preFire=0,postFire=0,painted=0,tries=0,submitted=0;
    HRESULT clearHr=S_FALSE;
    const char *snapshot="not_entered",*mask="not_entered",*water="not_entered",
        *terminal="not_entered",*firstGate=nullptr,*fireGate=nullptr;
    bool sceneValid=false,baseValid=false,baseUsed=false,sceneRecorded=false;
    unsigned blend=0,test=0,zwrite=0;
    void stamp(const Reset& r,uint64_t frame,uintptr_t proxy,uintptr_t native,uintptr_t wrapper=0,bool captureTiming=true){
        wrapperDevice=wrapper;
        interval=frame;processStart=r.created;qpc=captureTiming?now():0;tid=GetCurrentThreadId();
        epoch=r.device;generation=r.generation;attempt=r.attempt;device=proxy;nativeDevice=native;
    }
    void boundary(HRESULT hr,const Snapshot& x,bool captureTiming=true){
        ++clears;clearHr=hr;
        sceneValid=clears==1&&hr==S_OK&&x.bound.full();
        if(clears==1){clearTid=GetCurrentThreadId();clearQpc=captureTiming?now():0;scene=x.bound;back=x.back;}
    }
    bool primary()const{return sceneValid&&back&&scene.color==back;}
    bool recovery(const Reset& r)const{
        return r.waiting&&!r.level&&clearTid==r.tid&&tid==r.tid&&r.tid==GetCurrentThreadId()&&epoch==r.device&&
            generation==r.generation&&attempt==r.attempt&&primary();
    }
    void json(std::ostream& s)const{
        s<<"{\"processStartFileTime\":"<<processStart<<",\"qpc\":"<<qpc<<",\"tid\":"<<tid
         <<",\"wrapperDevice\":"<<wrapperDevice<<",\"device\":"<<device<<",\"nativeDevice\":"<<nativeDevice<<",\"deviceEpoch\":"<<epoch
         <<",\"generation\":"<<generation<<",\"attempt\":"<<attempt<<",\"interval\":"<<interval
         <<",\"alphaBeforeBoundary\":"<<earlyCandidates<<",\"alphaAfterClear\":"<<lateCandidates
         <<",\"alphaAfterFailedClear\":"<<afterFailedClear
         <<",\"clearTid\":"<<clearTid<<",\"clearQpc\":"<<clearQpc
         <<",\"waterPhase\":\"unknown\",\"clearCount\":"<<clears<<",\"lastClearHr\":";
        if(clears)s<<uint32_t(clearHr);else s<<"null";
        s<<",\"back\":"<<back<<",\"target\":\""<<(!back||!scene.color?"unknown":back==scene.color?"primary":"other")
         <<"\",\"sceneValid\":"<<sceneValid<<",\"sceneColorRecorded\":"<<sceneRecorded<<",\"boundary\":";
        scene.json(s);s<<",\"lensEvidence\":";lens.json(s);s<<",\"modelTiming\":";modelTiming.json(s);
        s<<",\"snapshot\":\""<<snapshot<<"\",\"baseValid\":"<<baseValid<<",\"baseUsed\":"<<baseUsed<<",\"base\":";
        base.json(s);
        s<<",\"nearPane\":";pane.json(s);
        s<<",\"lensAttempts\":"<<tries<<",\"submitted\":"<<submitted<<",\"lastComposite\":";
        composite.json(s);
        s<<",\"maskStage\":\""<<maskStage<<"\",\"candidateOrdinal\":"<<candidateOrdinal
         <<",\"maskOrdinal\":"<<maskOrdinal<<",\"supportDraws\":"<<supportDraws
         <<",\"projectionGuides\":"<<projectionGuides<<",\"predictedGuides\":"<<predictedGuides
         <<",\"searchOrigin\":";
        if(projectionGuides)s<<'['<<originX<<','<<originY<<']';else s<<"null";
        s<<",\"nativeBlend\":"<<blend<<",\"nativeAlphaTest\":"<<test<<",\"nativeZWrite\":"<<zwrite
         <<",\"mask\":\""<<mask<<"\",\"firstGate\":\""<<(firstGate?firstGate:"none")
         <<"\",\"fireBeforeBoundary\":"<<preFire<<",\"fireAfterBoundary\":"<<postFire
         <<",\"rejectedAfterBoundary\":"<<rejectedAfterBoundary
         <<",\"firePainted\":"<<painted<<",\"firstFireGate\":\""<<(fireGate?fireGate:"none")
         <<"\",\"terminal\":\""<<terminal<<"\",\"swim\":\""<<water<<"\",\"swimDomain\":";
        swim.json(s);s<<'}';
    }
};
}
