#pragma once
#include "scene_receipt.hpp"
#include "mark_notice.hpp"
#include <array>
#include <atomic>
#include <memory>
#include <new>
#include <tuple>
#include <sstream>
#include <cstring>

// F6 takes a bounded CPU-only history. It never asks the device to draw, flush,
// query GPU time or read an image. Timings include CPU waits, not GPU durations.
namespace bf2oe_perf {
inline std::uint64_t clock(){LARGE_INTEGER n{};QueryPerformanceCounter(&n);return std::uint64_t(n.QuadPart);}
enum Stage {LegacyRaster,Summary,FullReadback,RawRaster,VisibleRaster,RawReadback,VisibleReadback,Select,Rim,Upload,Composite,SelectedNativeDraw,DetailRedraw,F7Capture,Overlay,LiveMaskRaster,LiveBoundsReduction,InitialCertificate,InitialCertificateReadback,LegacyCropReadback,StageCount};
inline const char* stage_name(unsigned i){static const char* names[]={"legacyRaster","gpuSummaryIncludingReadback","legacyFullReadback","newRawRaster","newVisibleRaster","newRawReadback","newVisibleReadback","cpuSelect","cpuRim","maskCacheUpload","composite","selectedNativeDraw","detailRedraw","F7Capture","markerOverlay","liveMaskRaster","liveBoundsReduction","initialCertificateIncludingReadback","initialCertificateReadback","legacyCropReadback"};return names[i];}
enum EarlyGate {EarlyAlphaState,EarlyShaderFamily,EarlyMaterial,EarlyPosition,EarlyDeclaration,EarlyProjection,EarlyStream,EarlyViewport,EarlyMaterialToken,EarlyNativeDepth,EarlyFovOwner,EarlyOther,EarlyGateCount};
inline const char* early_gate_name(unsigned i){static const char* n[]={"alpha_state","shader_family","material","position_program","declaration","projection","stream","viewport","material_token_expired","native_depth_unproven","fov_owner_unavailable","other"};return n[i];}
inline unsigned early_gate_index(const char* reason){
    if(!reason)return EarlyOther;
    static const char* reasons[]={"reject_alpha_state","reject_supported_vertex_family","reject_material_double_alpha","reject_current_1P_position_program_unknown","reject_packed_declaration","reject_supported_1P_projection","reject_stream","reject_viewport"};
    if(!std::strcmp(reason,"reject_material_unproven"))return EarlyMaterial;
    for(unsigned i=0;i<8;++i)if(!std::strcmp(reason,reasons[i]))return i;
    return EarlyOther;
}
enum Counter {Candidates,SelectedLegacy,SelectedNew,CacheReuse,CacheRefresh,LegacyProbe,NewProbe,FullReads,SummaryAttempts,NewReads,RetrySkipped,SelectedCandidateDeferred,LegacyRejected,NewRejected,LegacyCropReads,CounterCount};
inline const char* counter_name(unsigned i){static const char* names[]={"candidates","selectedLegacy","selectedNew","maskCacheReuse","maskCacheRefresh","legacyProbe","newProbe","legacyFullReadbacks","summaryAttempts","newFullReadbacks","retrySkipped","otherCandidateDeferred","legacyRegionRejected","newRegionRejected","legacyCroppedReadbacks"};return names[i];}
struct Cost {std::uint64_t ticks=0;std::uint32_t calls=0;};
// Separate diagnostics: legacy stage/counter indices are unchanged.
struct DiagnosticCost {std::uint64_t ticks=0;std::uint32_t calls=0,sampledCalls=0;};
// One bounded last-attempt record per Present interval. The native owner probe
// was already read before region work; copying it does not refresh or join the
// independently sampled camera/receiver traces. No borrowed pointer is followed.
struct CompositeAttempt {
    unsigned attempts=0,mode=0;
    std::uint64_t rendererInterval=0;
    std::array<std::uint32_t,37> maskKey{};
    std::array<std::uint32_t,29> candidateProbeWords{};
    bool returned=false,drawApiAccepted=false,stateRestored=false,nativeReturned=false;
    std::uint32_t resultHr=0,nativeHr=0;
    const char* stage="not_attempted";
    const char* maskPath=nullptr;
    float edgeReserve=0.f,largeReserve=0.f;
    int regionPercent=0;
    template<class Sample> void begin(std::uint64_t interval,unsigned selectedMode,
                                     const std::array<std::uint32_t,37>& key,const Sample& sample) {
        static_assert(sizeof(Sample)==116,"diagnostic copies the unchanged Sample116");
        ++attempts;mode=selectedMode;rendererInterval=interval;maskKey=key;
        std::memcpy(candidateProbeWords.data(),&sample,sizeof(sample));
        returned=drawApiAccepted=stateRestored=nativeReturned=false;resultHr=nativeHr=0;
        maskPath=nullptr;edgeReserve=largeReserve=0.f;regionPercent=0;
        stage="attempt_started_no_result";
    }
    void complete(bool accepted,bool restored,std::uint32_t hr,const char* reason) {
        returned=true;drawApiAccepted=accepted;stateRestored=restored;resultHr=hr;
        stage=reason?reason:"result_stage_unknown";
    }
    void native_returned(unsigned expectedAttempt,std::uint64_t expectedInterval,std::uint32_t hr) {
        // A reentrant native draw/Present may have published a newer record.
        // Never attach the outer wrapper's HRESULT to that inner attempt.
        if(expectedAttempt&&expectedAttempt==attempts&&expectedInterval==rendererInterval){
            nativeReturned=true;nativeHr=hr;
        }
    }
};
// Requests22..26 return zero when their individual lock/read is unavailable.
// Native publication already rejects zero FOV/scale inputs and outputs. Equal
// request27 brackets alone cannot make an intervening zero a coherent sample.
inline bool complete_camera_words(unsigned before,unsigned after,const unsigned (&values)[5]) {
    if(!before||before!=after)return false;
    for(const auto word:values)if(!word)return false;
    return true;
}
struct Diagnostic {
    bool enabled=true;
    CompositeAttempt lastComposite{};
    struct Thermal {
        unsigned nativePostFlags=0, sameTargetRestores=0, finalTargetRestores=0, unprotectedFinalDraws=0;
        unsigned worldSoldierQueued=0, worldSoldierRejected=0;
        unsigned ordinaryQueued=0,wornSeen=0,wornQueued=0,vehicleQueued=0;
        unsigned worldWornRejected=0,worldVehicleRejected=0;
        // Static stage labels only. Frames can outlive their source draw and device.
        const char* boundarySource="none";
        const char* boundaryOutcome="not_entered";
        const char* maskState="none";
        const char* firstQueueRejection=nullptr;
        const char* replayFailure=nullptr;
        const char* consumerDenial=nullptr;
        // A confirmed mask can be empty; this flag describes its trust, not pixels.
        bool highlightRequested=false,highlightSubmitted=false,maskReady=false;
        bool requested=false, compositeSubmitted=false, postCopyFailed=false, postRestoreFailed=false;
        bool worldMaskSubmitted=false,paletteOnlySubmitted=false;
        void note_queue_rejection(const char* stage) noexcept {
            if(!firstQueueRejection)firstQueueRejection=stage;
        }
        void note_consumer_denial(const char* stage) noexcept {
            if(!consumerDenial)consumerDenial=stage;
        }
        void note_submission(bool thermal,bool highlight,bool palette) noexcept {
            compositeSubmitted|=thermal;
            highlightSubmitted|=highlight;
            worldMaskSubmitted|=(thermal&&!palette)||highlight;
            paletteOnlySubmitted|=thermal&&palette;
        }
    } thermal;
    unsigned mcxOpticState=0,mcxLensRole=0,mcxSelectedRole=0,mcxSelectionRetirements=0,mcxRoleDeferrals=0;
    unsigned mcxDrawVertices=0,mcxDrawPrimitives=0,mcxRoleMatches=0,mcxUnknownShapes=0,mcxUnknownVertices=0,mcxUnknownPrimitives=0;
    const char* mcxSelectionReason="not_evaluated";
    unsigned mcxCoverageReads=0,mcxCoverageSkipped=0,mcxCoverageEmpty=0,mcxCoverageErrors=0;
    std::uint64_t mcxCoverageReadTicks=0;
    bool proofRequiresMarker=false;unsigned manualMarkerReads=0,markerProofRevalidations=0,markerTimeoutRecoveries=0;
    unsigned markerSeedRetries=0,markerSeedRetryArmed=0;const char* markerRecoveryReason="not_evaluated";
    std::uint64_t markerSamplerColdReads=0,markerSamplerBudgetSkips=0;const char* samplerResolution="not_evaluated";
    unsigned markerNameReads=0,markerSeen=0,markerHipSeen=0,markerHintReused=0,markerSelected=0,markerRejected=0,markerDeferred=0,markerUnsupported=0;
    const char* markerReason="not_evaluated";char markerName[512]{};
    unsigned nativeFovPhase=0,nativeFovReason=0,nativeTransitionMs=0,nativeMappedPermille=0;
    std::uint64_t staticShaderHits=0,staticDeclarationHits=0,staticPrewarmAttempts=0;
    unsigned maximumExtentPercent=80,extentRejected=0;
    std::uint64_t staticPixelCurrentHits=0,staticPixelCurrentMisses=0;
    std::uint64_t staticPixelHits=0,staticPixelMisses=0,staticPixelApiFailures=0,staticPrewarmOrdinalSkips=0;
    bool sampled=false,searchTimedOut=false,hadAds=false,acceptedEver=false;
    unsigned divisor=0,spatialPercent=0,refreshFrames=0;
    float configuredLensRatio=0,configuredMinimumMagnification=0,submittedLensRatio=0;
    bool distanceActive=false; // D2 compatibility field; D3 always false.
    bool adsIdentityLocked=false,currentMaskReady=false,liveFollowBlocked=false;std::uint64_t currentMaskFrame=0;
    unsigned actualMaskDivisor=0,liveMaskDraws=0,liveBoundsBuilds=0,liveComposites=0,lockAcquires=0;
    bool seedIdentityLocked=false,pendingIdentity=false,pendingRows=false;const char* seedProofReason="not_evaluated";
    const char* regionRejectReason="not_evaluated";const char* normalAdmission="not_evaluated";const char* finalFov="not_evaluated";
    unsigned retryCooldown=0,frameProbeBudget=0;
    unsigned poseSeedRecoveryAttempts=0,poseSeedRecoveryRemaining=0;bool poseSeedRecoveryQualified=false;
    const char* probeDecision="not_evaluated";const char* probeFailure="not_evaluated";
    unsigned probeAgeMs=0,probeEntryRemaining=0,probeSeedRemaining=0,probeVariantRemaining=0,probeKeyHash=0,probeBase=0,probeFirst=0;
    std::uint64_t overlayRaster=0,overlayCreate=0,overlayUpload=0,overlayDraw=0;
    unsigned hudPublished=0,hudScoped=0,hudNoMask=0,hudOwnerMismatch=0,hudIndexMismatch=0,hudSubmitted=0,hudBypass=0,hudFailed=0;
    unsigned pairedLodCandidates=0,pairedLodAttempts=0,independentCandidates=0,independentAttempts=0;
    unsigned summaryRowReadbacks=0,gpuGlassDecisions=0,k1GpuRetries=0;
    std::uint64_t summarySubmitTicks=0,summaryReadTicks=0,summaryCopyTicks=0,summaryCpuTicks=0;
    unsigned summaryLive=0,summaryPrior=0,summaryTracking=0,summaryWindow=0,summaryDirect=0,summaryGpuFallback=0;
    bool actualInitialGpuSupported=false;unsigned initialGpuAttempts=0,initialGpuAccepted=0,initialGpuFallbacks=0,initialGpuRejects=0,initialCompactReads=0;
    std::uint64_t initialCompactReadBytes=0,initialAxisUploadBytes=0,initialAxisUploadTicks=0;
    unsigned provenIdentityCount=0,provenIdentityRestores=0;
    unsigned historicalHintCount=0,historicalHintMatches=0,historicalHintDeferrals=0;
    unsigned preparationRevision=0,preparationIndex=0,preparationStatus=0,preparationRawBits=0,preparationGainBits=0;
    unsigned referenceStatus=0,referenceAnimation=0,referenceAttempts=0,referenceSuccesses=0;
    std::array<unsigned,EarlyGateCount> earlyGateCounts{};unsigned alphaCandidatePassed=0;
    // Geometry tuple only, before shader/material/owner proof. Never used for selection.
    // One actual rejected matrix per interval. Preserve raw bits, even for NaN.
    std::array<std::uint32_t,8> rejectedRows{};
    std::array<std::uint32_t,5> rejectedDraw{};
    unsigned priorRangeChecks=0,priorRangePasses=0,priorRangeAlternateFirst=0;
    std::array<unsigned,EarlyGateCount> priorRangeRejects{};
    unsigned episodeStatus=0,qualificationLearned=0,pendingMissingReleased=0;
    unsigned actualCameraAttempt=0,actualCameraCurrentBits=0,actualCameraTargetBits=0,actualCameraDefaultBits=0,actualCameraScaleBits=0,actualCameraOutputBits=0;
    const char* initialGpuReason="not_evaluated";
    unsigned seedProofAttempts=0,seedProofAccepted=0,seedFollowSubmissions=0,seedVisibleCaptures=0,seedRowBuilds=0,seedCompositeSubmissions=0;
    bool radialShaderActive=false;std::array<float,4> radialBounds{};
    bool radialValid=false;const char* radialReason="unknown";
    std::uint32_t timeoutReturns=0,nonAdsReturns=0,compositedReturns=0,searchStarts=0;
    std::uint32_t adsTrue=0,adsFalse=0,adsErrors=0;
    // clearEffect, adsQuery, tryHeadInclusive, nonAdsClearProbe, wrapperPrefixInclusive
    std::array<DiagnosticCost,5> cost{};
};
struct DiagnosticTimer {
    DiagnosticCost* cost=nullptr;bool sampled=false;std::uint64_t start=0;
    DiagnosticTimer(Diagnostic& d,unsigned index){
        if(!d.enabled)return;
        cost=&d.cost[index];sampled=d.sampled;
        ++cost->calls;if(sampled){++cost->sampledCalls;start=clock();}
    }
    void stop(){if(cost&&sampled)cost->ticks+=clock()-start;cost=nullptr;}
    ~DiagnosticTimer(){stop();}
};
// Store scalar observations only. The first few candidates require no allocation;
// overflow rows are shared by the immutable completed frame and F6 history.
struct Candidate {
    std::uint64_t ordinal=0;
    std::uint32_t vb=0,ib=0,vs=0,ps=0,offset=0,minimum=0,vertices=0,first=0,primitives=0,weapon=0;
    std::uint32_t colorTarget=0,depthTarget=0;
    int base=0;
    bool k1=false,marked=false,regionSelected=false;
    const char *camera="not_checked",*probe="not_reached",*region="not_reached",*outcome="interrupted";
    unsigned fullReads=0,occurrences=1;
    auto signature() const {
        return std::tie(vb,ib,vs,ps,offset,base,minimum,vertices,first,primitives,weapon,colorTarget,depthTarget,k1,marked,
                        camera,probe,region,regionSelected,outcome,fullReads);
    }
};
struct CandidateLog {
    std::array<Candidate,4> local{};
    unsigned count=0,lost=0;
    std::shared_ptr<std::vector<Candidate>> extra;
    void append(const Candidate& row) noexcept {
        if(count){
            Candidate& last=count<=local.size()?local[count-1]:(*extra)[count-1-local.size()];
            if(last.ordinal+last.occurrences==row.ordinal&&last.signature()==row.signature()){
                ++last.occurrences;return;
            }
        }
        if(count<local.size())local[count]=row;
        else try{
            if(!extra)extra=std::make_shared<std::vector<Candidate>>();
            extra->push_back(row);
        }catch(...){++lost;return;}
        ++count;
    }
    const Candidate& at(unsigned i)const{return i<local.size()?local[i]:(*extra)[i-local.size()];}
};
struct Frame {
    bf2oe_scene::Frame sceneReceipt{};
    std::uint64_t serial=0,intervalTicks=0,previousPresentTicks=0;
    CandidateLog candidates;
    unsigned mode=0;bool f7Active=false;Diagnostic diagnostic{};
    std::array<Cost,StageCount> cost{};
    std::array<std::uint32_t,CounterCount> count{};
    std::array<std::uint32_t,37> selectedKey{};
};
struct CandidateTrace {
    Frame* frame;
    Candidate row;
    unsigned readsBefore;
    explicit CandidateTrace(Frame* f):frame(f),readsBefore(f?f->count[FullReads]+f->count[NewReads]:0){}
    ~CandidateTrace(){
        if(frame){
            row.fullReads=frame->count[FullReads]+frame->count[NewReads]-readsBefore;
            frame->candidates.append(row);
        }
    }
};
inline void write_candidates(std::ostringstream& s,const CandidateLog& log){
    s<<"\"normalCandidatesLost\":"<<log.lost<<",\"normalCandidates\":[";
    for(unsigned i=0;i<log.count;++i){
        const auto& c=log.at(i);if(i)s<<',';
        s<<"{\"ordinal\":"<<c.ordinal<<",\"occurrences\":"<<c.occurrences<<",\"k1\":"<<int(c.k1)<<",\"marked\":"<<int(c.marked)
         <<",\"weapon\":"<<c.weapon<<",\"vb\":"<<c.vb<<",\"ib\":"<<c.ib<<",\"vs\":"<<c.vs<<",\"ps\":"<<c.ps
         <<",\"colorTarget\":"<<c.colorTarget<<",\"depthTarget\":"<<c.depthTarget
         <<",\"streamOffset\":"<<c.offset<<",\"draw\":["<<c.base<<','<<c.minimum<<','<<c.vertices<<','<<c.first<<','<<c.primitives<<']';
        s<<",\"camera\":";bf2oe_manual_capture::quoted(s,c.camera);
        s<<",\"probe\":";bf2oe_manual_capture::quoted(s,c.probe);
        s<<",\"region\":";bf2oe_manual_capture::quoted(s,c.region);
        s<<",\"outcome\":";bf2oe_manual_capture::quoted(s,c.outcome);
        s<<",\"regionSelected\":"<<int(c.regionSelected)<<",\"fullReadAttempts\":"<<c.fullReads<<'}';
    }
    s<<']';
}
struct Timer {
    Frame* frame;Stage stage;std::uint64_t start;
    Timer(Frame& f,Stage s):frame(f.diagnostic.enabled?&f:nullptr),stage(s),start(frame?clock():0){}
    ~Timer(){if(frame){frame->cost[stage].ticks+=clock()-start;++frame->cost[stage].calls;}}
};
inline std::atomic<bool>& lease(){static std::atomic<bool> flag{false};return flag;}
inline std::atomic<bool>& physical_down(){static std::atomic<bool> flag{false};return flag;}
inline std::atomic<unsigned>& serial(){static std::atomic<unsigned> value{0};return value;}
struct Job {
    unsigned number=0,notice=0;DWORD pid=0,requested=0;SYSTEMTIME time{};
    std::uint64_t qpc=0,frequency=0;size_t before=0,after=0;
    bool thermalGap=false;
    std::string completion="window_complete";
    std::vector<Frame> frames;
    bf2oe_scene::LensEvidence* pending_sample(uint64_t id){
        if(thermalGap||!id||frames.empty()||id>frames.back().serial)return nullptr;
        const auto offset=frames.back().serial-id;
        if(offset>=after||offset>=frames.size())return nullptr;
        auto& row=frames[frames.size()-1-offset];
        return row.serial==id?&row.sceneReceipt.lens:nullptr;
    }
};
inline std::string json(const Job& j){
    std::ostringstream s;s<<"{\"stage\":\"N28_D63_F6_marker_recovery_diagnostics\",\"markKind\":\"performance\",\"hotkey\":"
     <<(j.thermalGap?"null":"\"F6\"")<<",\"trigger\":"<<(j.thermalGap?"\"thermal_gap\"":"\"manual\"")
     <<",\"pid\":"<<j.pid<<",\"session\":"<<j.number<<",\"requestTick\":"<<j.requested<<",\"requestQPC\":"<<j.qpc<<",\"qpcFrequency\":"<<j.frequency<<",\"beforeFrames\":"<<j.before<<",\"afterFrames\":"<<j.after<<",\"completion\":";
    bf2oe_manual_capture::quoted(s,j.completion);s<<",\"timingMeaning\":\"CPU elapsed ticks including API waits; not GPU execution time; Present intervals are not proven world-frame identities\",\"imageReadbacksByF6\":0,\"maskSummary\":\"manual_after_key_nonblocking_2x1\",\"imagesRequested\":false,\"evidenceSemantics\":{\"version\":1,\"submittedLensRatio\":\"CPU_compositor_attempt_input_not_draw_success\",\"actualCamera\":\"last_verified_CPU_camera_at_finish_frame_not_selected_draw\",\"candidateProbeWords\":\"Sample116_owner_read_before_region_work_independent_camera_and_receiver_traces\",\"receiverIdentity\":\"borrowed_address_tuple_not_dereferenced_or_content_hashed\",\"firstLatchSeed\":\"not_instrumented\",\"finalVisiblePixels\":\"not_read_back\",\"commonRenderFrameKnown\":false,\"angleUnitKnown\":false,\"projectionAxisKnown\":false},\"stageNames\":[";
    for(unsigned i=0;i<StageCount;++i){if(i)s<<',';bf2oe_manual_capture::quoted(s,stage_name(i));}s<<"],\"counterNames\":[";
    for(unsigned i=0;i<CounterCount;++i){if(i)s<<',';bf2oe_manual_capture::quoted(s,counter_name(i));}s<<"],\"frames\":[";
    uint64_t elapsed=0;bool observedEntry=false,seenValid=false;
    unsigned weapon=0,zoom=0,sight=0;
    for(size_t i=0;i<j.frames.size();++i){if(i)s<<',';const auto& f=j.frames[i];
        if(!f.diagnostic.hadAds){elapsed=0;observedEntry=seenValid=false;weapon=zoom=sight=0;}
        else if(i&&!j.frames[i-1].diagnostic.hadAds){observedEntry=true;elapsed=0;}
        else if(observedEntry)elapsed+=f.intervalTicks;
        const auto& lens=f.sceneReceipt.lens;
        const auto& pose=f.sceneReceipt.modelTiming;
        const unsigned gun=f.selectedKey[2]?f.selectedKey[2]:pose.weapon;
        const unsigned scope=f.selectedKey[3]?f.selectedKey[3]:pose.zoom;
        if(pose.conflict||(gun&&weapon&&gun!=weapon)||(scope&&zoom&&scope!=zoom)||
           (sight&&lens.sight&&sight!=lens.sight)){
            observedEntry=false;seenValid=false;
        }
        if(f.diagnostic.hadAds){
            if(gun)weapon=gun;
            if(scope)zoom=scope;
            if(lens.sight)sight=lens.sight;
        }
        const bool first=!seenValid&&lens.valid&&lens.pixels&&f.diagnostic.hadAds;
        seenValid|=first;
        s<<"{\"firstObservedValid\":"<<(first?"true":"false")<<",\"firstObservedValidMs\":";
        if(first&&observedEntry&&j.frequency)s<<1000.*double(elapsed)/double(j.frequency);else s<<"null";
        s<<",\"adsElapsedTicks\":";
        if(observedEntry)s<<elapsed;else s<<"null";
        s<<",\"serial\":"<<f.serial<<",\"sceneReceipt\":";f.sceneReceipt.json(s);s<<",\"intervalTicks\":"<<f.intervalTicks<<",\"previousPresentTicks\":"<<f.previousPresentTicks<<",\"mode\":"<<f.mode<<",\"f7Active\":"<<(f.f7Active?"true":"false")<<",\"cost\":[";
        for(unsigned n=0;n<StageCount;++n){if(n)s<<',';s<<'['<<f.cost[n].calls<<','<<f.cost[n].ticks<<']';}s<<"],\"counts\":[";
        for(unsigned n=0;n<CounterCount;++n){if(n)s<<',';s<<f.count[n];}s<<"],\"selectedMaskKey\":[";
        for(size_t n=0;n<f.selectedKey.size();++n){if(n)s<<',';s<<f.selectedKey[n];}
        s<<"],";write_candidates(s,f.candidates);
        const auto& d=f.diagnostic;
        s<<",\"diagnostic\":{\"version\":63,\"frameStride\":64,\"sampled\":"<<(d.sampled?"true":"false")
         <<",\"searchTimedOut\":"<<(d.searchTimedOut?"true":"false")<<",\"hadAds\":"<<(d.hadAds?"true":"false")
         <<",\"acceptedEver\":"<<(d.acceptedEver?"true":"false")<<",\"displayDivisor\":"<<d.divisor
         <<",\"spatialPercent\":"<<d.spatialPercent<<",\"refreshFrames\":"<<d.refreshFrames
         <<",\"distanceActive\":"<<(d.distanceActive?"true":"false")<<",\"radialValid\":"<<(d.radialValid?"true":"false")<<",\"radialReason\":";
        bf2oe_manual_capture::quoted(s,d.radialReason?d.radialReason:"unknown");
        s<<",\"radialShaderActive\":"<<(d.radialShaderActive?"true":"false")
         <<",\"radialSearchSteps\":8,\"maskProbeBudget\":14,\"radialBounds\":[";
        for(unsigned n=0;n<4;++n){if(n)s<<',';s<<d.radialBounds[n];}
        s<<"],\"gpuGuardStatus\":\"per_pixel_not_read_back\",\"transitionCPUFieldBuild\":false";
        s<<",\"adsIdentityLocked\":"<<(d.adsIdentityLocked?"true":"false")
         <<",\"liveFollowBlocked\":"<<(d.liveFollowBlocked?"true":"false")<<",\"liveBoundsValidity\":\""<<(d.mcxCoverageReads?"scoped_mcx_bounds_read_attempted":"gpu_only_not_read_back")<<"\""
         <<",\"currentMaskReady\":"<<(d.currentMaskReady?"true":"false")<<",\"currentMaskFrame\":"<<d.currentMaskFrame
         <<",\"actualMaskDivisor\":"<<d.actualMaskDivisor<<",\"liveMaskDraws\":"<<d.liveMaskDraws
         <<",\"liveBoundsBuilds\":"<<d.liveBoundsBuilds<<",\"liveComposites\":"<<d.liveComposites<<",\"lockAcquires\":"<<d.lockAcquires;
        s<<",\"mcxSelectionReason\":";bf2oe_manual_capture::quoted(s,d.mcxSelectionReason);
        s<<",\"mcxOpticState\":"<<d.mcxOpticState<<",\"mcxLensRole\":"<<d.mcxLensRole
         <<",\"mcxSelectedRole\":"<<d.mcxSelectedRole<<",\"mcxDrawVertices\":"<<d.mcxDrawVertices<<",\"mcxDrawPrimitives\":"<<d.mcxDrawPrimitives
         <<",\"mcxRoleMatches\":"<<d.mcxRoleMatches<<",\"mcxUnknownShapes\":"<<d.mcxUnknownShapes
         <<",\"mcxUnknownVertices\":"<<d.mcxUnknownVertices<<",\"mcxUnknownPrimitives\":"<<d.mcxUnknownPrimitives
         <<",\"mcxSelectionRetirements\":"<<d.mcxSelectionRetirements<<",\"mcxRoleDeferrals\":"<<d.mcxRoleDeferrals
         <<",\"mcxCoverageReads\":"<<d.mcxCoverageReads<<",\"mcxCoverageSkipped\":"<<d.mcxCoverageSkipped<<",\"mcxCoverageEmpty\":"<<d.mcxCoverageEmpty
         <<",\"mcxCoverageErrors\":"<<d.mcxCoverageErrors<<",\"mcxCoverageReadTicks\":"<<d.mcxCoverageReadTicks;
        s<<",\"probeDecision\":";bf2oe_manual_capture::quoted(s,d.probeDecision);
        s<<",\"probeFailure\":";bf2oe_manual_capture::quoted(s,d.probeFailure);
        s<<",\"poseSeedRecoveryAttempts\":"<<d.poseSeedRecoveryAttempts<<",\"poseSeedRecoveryRemaining\":"<<d.poseSeedRecoveryRemaining
         <<",\"poseSeedRecoveryQualified\":"<<(d.poseSeedRecoveryQualified?"true":"false");
        s<<",\"probeAgeMs\":"<<d.probeAgeMs<<",\"probeEntryRemaining\":"<<d.probeEntryRemaining
         <<",\"probeSeedRemaining\":"<<d.probeSeedRemaining<<",\"probeVariantRemaining\":"<<d.probeVariantRemaining
         <<",\"probeKeyHash\":"<<d.probeKeyHash<<",\"probeBase\":"<<d.probeBase<<",\"probeFirst\":"<<d.probeFirst;
        s<<",\"actualInitialGpuSupported\":"<<(d.actualInitialGpuSupported?"true":"false")
         <<",\"initialGpuAttempts\":"<<d.initialGpuAttempts<<",\"initialGpuAccepted\":"<<d.initialGpuAccepted
         <<",\"initialGpuFallbacks\":"<<d.initialGpuFallbacks<<",\"initialGpuRejects\":"<<d.initialGpuRejects
         <<",\"nativeFovPhase\":"<<d.nativeFovPhase<<",\"nativeFovReason\":"<<d.nativeFovReason
         <<",\"nativeTransitionMs\":"<<d.nativeTransitionMs<<",\"nativeMappedPermille\":"<<d.nativeMappedPermille
         <<",\"staticShaderHits\":"<<d.staticShaderHits<<",\"staticDeclarationHits\":"<<d.staticDeclarationHits<<",\"staticPrewarmAttempts\":"<<d.staticPrewarmAttempts
         <<",\"proofRequiresMarker\":"<<(d.proofRequiresMarker?"true":"false")<<",\"manualMarkerReads\":"<<d.manualMarkerReads<<",\"markerProofRevalidations\":"<<d.markerProofRevalidations<<",\"markerTimeoutRecoveries\":"<<d.markerTimeoutRecoveries
         <<",\"markerSeedRetries\":"<<d.markerSeedRetries<<",\"markerSeedRetryArmed\":"<<d.markerSeedRetryArmed
         <<",\"markerSamplerColdReads\":"<<d.markerSamplerColdReads<<",\"markerSamplerBudgetSkips\":"<<d.markerSamplerBudgetSkips
         <<",\"markerNameReads\":"<<d.markerNameReads<<",\"markerSeen\":"<<d.markerSeen<<",\"markerHipSeen\":"<<d.markerHipSeen<<",\"markerHintReused\":"<<d.markerHintReused<<",\"markerSelected\":"<<d.markerSelected<<",\"markerRejected\":"<<d.markerRejected<<",\"markerDeferred\":"<<d.markerDeferred<<",\"markerUnsupported\":"<<d.markerUnsupported
         <<",\"staticPixelHits\":"<<d.staticPixelHits<<",\"staticPixelMisses\":"<<d.staticPixelMisses<<",\"staticPixelCurrentHits\":"<<d.staticPixelCurrentHits<<",\"staticPixelCurrentMisses\":"<<d.staticPixelCurrentMisses<<",\"maximumExtentPercent\":"<<d.maximumExtentPercent<<",\"extentRejected\":"<<d.extentRejected
         <<",\"staticPixelApiFailures\":"<<d.staticPixelApiFailures<<",\"staticPrewarmOrdinalSkips\":"<<d.staticPrewarmOrdinalSkips
         <<",\"pendingMissingReleased\":"<<d.pendingMissingReleased<<",\"episodeStatus\":"<<d.episodeStatus<<",\"qualificationLearned\":"<<d.qualificationLearned
         <<",\"actualCameraAttempt\":"<<d.actualCameraAttempt<<",\"actualCameraCurrentBits\":"<<d.actualCameraCurrentBits
         <<",\"actualCameraTargetBits\":"<<d.actualCameraTargetBits<<",\"actualCameraDefaultBits\":"<<d.actualCameraDefaultBits
         <<",\"actualCameraScaleBits\":"<<d.actualCameraScaleBits<<",\"actualCameraOutputBits\":"<<d.actualCameraOutputBits
         <<",\"preparationRevision\":"<<d.preparationRevision<<",\"preparationIndex\":"<<d.preparationIndex<<",\"preparationStatus\":"<<d.preparationStatus
         <<",\"preparationRawBits\":"<<d.preparationRawBits<<",\"preparationGainBits\":"<<d.preparationGainBits
         <<",\"referenceStatus\":"<<d.referenceStatus<<",\"referenceAnimation\":"<<d.referenceAnimation
         <<",\"referenceAttempts\":"<<d.referenceAttempts<<",\"referenceSuccesses\":"<<d.referenceSuccesses
         <<",\"historicalHintCount\":"<<d.historicalHintCount<<",\"historicalHintMatches\":"<<d.historicalHintMatches<<",\"historicalHintDeferrals\":"<<d.historicalHintDeferrals
         <<",\"provenIdentityCount\":"<<d.provenIdentityCount<<",\"provenIdentityRestores\":"<<d.provenIdentityRestores
         <<",\"initialCompactReadBytes\":"<<d.initialCompactReadBytes<<",\"initialAxisUploadBytes\":"<<d.initialAxisUploadBytes<<",\"initialAxisUploadTicks\":"<<d.initialAxisUploadTicks
         <<",\"summaryRowReadbacks\":"<<d.summaryRowReadbacks<<",\"gpuGlassDecisions\":"<<d.gpuGlassDecisions
         <<",\"overlayTicks\":{\"raster\":"<<d.overlayRaster<<",\"create\":"<<d.overlayCreate
         <<",\"upload\":"<<d.overlayUpload<<",\"draw\":"<<d.overlayDraw<<"}"
         <<",\"k1GpuRetries\":"<<d.k1GpuRetries<<",\"wholeGlassDiscs\":"<<0 // Retired disc exception; retain the F6 field for older readers.
         <<",\"independentCandidates\":"<<d.independentCandidates<<",\"independentAttempts\":"<<d.independentAttempts
         <<",\"pairedLodCandidates\":"<<d.pairedLodCandidates<<",\"pairedLodAttempts\":"<<d.pairedLodAttempts
         <<",\"hudClip\":{\"published\":"<<d.hudPublished<<",\"scoped\":"<<d.hudScoped
         <<",\"noMask\":"<<d.hudNoMask<<",\"ownerMismatch\":"<<d.hudOwnerMismatch
         <<",\"indexMismatch\":"<<d.hudIndexMismatch<<",\"submitted\":"<<d.hudSubmitted
         <<",\"bypass\":"<<d.hudBypass<<",\"failed\":"<<d.hudFailed<<"}"
         <<",\"summaryPath\":{\"live\":"<<d.summaryLive<<",\"prior\":"<<d.summaryPrior
         <<",\"previousSeed\":"<<d.summaryTracking<<",\"searchWindow\":"<<d.summaryWindow
         <<",\"direct\":"<<d.summaryDirect<<",\"gpuFallback\":"<<d.summaryGpuFallback<<"}"
         <<",\"summaryTicks\":{\"submit\":"<<d.summarySubmitTicks<<",\"read\":"<<d.summaryReadTicks
         <<",\"lockCopy\":"<<d.summaryCopyTicks<<",\"cpuProof\":"<<d.summaryCpuTicks<<"}"
         <<",\"initialCompactReads\":"<<d.initialCompactReads<<",\"initialGpuReason\":";
        bf2oe_manual_capture::quoted(s,d.initialGpuReason?d.initialGpuReason:"unknown");
        s<<",\"configuredLensRatio\":"<<d.configuredLensRatio<<",\"configuredMinimumMagnification\":"<<d.configuredMinimumMagnification<<",\"submittedLensRatio\":"<<d.submittedLensRatio;
        const auto& heat=d.thermal;
        s<<",\"thermal\":{\"requested\":"<<(heat.requested?"true":"false")
         <<",\"compositeSubmitted\":"<<(heat.compositeSubmitted?"true":"false")
         <<",\"worldMaskSubmitted\":"<<(heat.worldMaskSubmitted?"true":"false")
         <<",\"paletteOnlySubmitted\":"<<(heat.paletteOnlySubmitted?"true":"false")
         <<",\"nativePostFlags\":"<<heat.nativePostFlags
         <<",\"sameTargetRestores\":"<<heat.sameTargetRestores
         <<",\"finalTargetRestores\":"<<heat.finalTargetRestores
         <<",\"unprotectedFinalDraws\":"<<heat.unprotectedFinalDraws
         <<",\"highlightRequested\":"<<(heat.highlightRequested?"true":"false")
         <<",\"highlightSubmitted\":"<<(heat.highlightSubmitted?"true":"false")
         <<",\"maskReady\":"<<(heat.maskReady?"true":"false")
         <<",\"worldWornQueued\":"<<heat.wornQueued<<",\"worldVehicleQueued\":"<<heat.vehicleQueued
         <<",\"worldSoldierQueued\":"<<heat.worldSoldierQueued
         <<",\"worldSoldierRejected\":"<<heat.worldSoldierRejected
         <<",\"worldWornRejected\":"<<heat.worldWornRejected
         <<",\"worldVehicleRejected\":"<<heat.worldVehicleRejected
         <<",\"postCopyFailed\":"<<(heat.postCopyFailed?"true":"false")
         <<",\"postRestoreFailed\":"<<(heat.postRestoreFailed?"true":"false")
         <<",\"boundarySource\":";
        bf2oe_manual_capture::quoted(s,heat.boundarySource);
        s<<",\"boundaryOutcome\":";bf2oe_manual_capture::quoted(s,heat.boundaryOutcome);
        s<<",\"maskState\":";bf2oe_manual_capture::quoted(s,heat.maskState);
        s<<",\"firstQueueRejection\":";
        if(heat.firstQueueRejection)bf2oe_manual_capture::quoted(s,heat.firstQueueRejection);else s<<"null";
        s<<",\"replayFailure\":";
        if(heat.replayFailure)bf2oe_manual_capture::quoted(s,heat.replayFailure);else s<<"null";
        s<<",\"consumerDenial\":";
        if(heat.consumerDenial)bf2oe_manual_capture::quoted(s,heat.consumerDenial);else s<<"null";
        s<<'}';
        const auto& c=d.lastComposite;
        s<<",\"lastComposite\":{\"version\":1,\"attempts\":"<<c.attempts;
        if(c.attempts){
            s<<",\"mode\":"<<c.mode<<",\"rendererPresentInterval\":"<<c.rendererInterval
             <<",\"returned\":"<<(c.returned?"true":"false")<<",\"drawApiAccepted\":";
            if(c.returned)s<<(c.drawApiAccepted?"true":"false");else s<<"null";
            s<<",\"stateRestored\":";if(c.returned)s<<(c.stateRestored?"true":"false");else s<<"null";
            s<<",\"resultHRESULT\":";if(c.returned)s<<c.resultHr;else s<<"null";
            s<<",\"nativeDrawHRESULT\":";if(c.nativeReturned)s<<c.nativeHr;else s<<"null";
            s<<",\"stage\":";bf2oe_manual_capture::quoted(s,c.stage);
            if(c.drawApiAccepted&&c.maskPath){
                s<<",\"maskPath\":";bf2oe_manual_capture::quoted(s,c.maskPath);
                s<<",\"regionScalePercent\":"<<c.regionPercent<<",\"edgeReserveFraction\":"<<c.edgeReserve<<",\"largeEdgeReserveFraction\":"<<c.largeReserve;
            }
            s<<",\"maskKey\":[";for(size_t n=0;n<c.maskKey.size();++n){if(n)s<<',';s<<c.maskKey[n];}
            s<<"],\"candidateProbeWords\":[";for(size_t n=0;n<c.candidateProbeWords.size();++n){if(n)s<<',';s<<c.candidateProbeWords[n];}s<<']';
        }
        s<<'}';
        s<<",\"retryCooldown\":"<<d.retryCooldown<<",\"frameProbeBudget\":"<<d.frameProbeBudget<<",\"regionRejectReason\":";
        bf2oe_manual_capture::quoted(s,d.regionRejectReason?d.regionRejectReason:"unknown");
        s<<",\"normalAdmission\":";bf2oe_manual_capture::quoted(s,d.normalAdmission?d.normalAdmission:"unknown");
        s<<",\"finalFov\":";bf2oe_manual_capture::quoted(s,d.finalFov?d.finalFov:"unknown");
        s<<",\"alphaCandidatePassed\":"<<d.alphaCandidatePassed<<",\"earlyGateCounts\":{";
        for(unsigned i=0;i<EarlyGateCount;++i){if(i)s<<',';bf2oe_manual_capture::quoted(s,early_gate_name(i));s<<':'<<d.earlyGateCounts[i];}s<<'}';
        if(d.rejectedDraw[2]){
            s<<",\"firstProjectionReject\":{\"draw\":[";
            for(unsigned i=0;i<5;++i){if(i)s<<',';s<<d.rejectedDraw[i];}
            s<<"],\"projectionWords\":[";
            for(unsigned i=0;i<8;++i){if(i)s<<',';s<<d.rejectedRows[i];}
            s<<"]}";
        }
        s<<",\"priorDrawRange\":{\"testedDraws\":"<<d.priorRangeChecks
         <<",\"passed\":"<<d.priorRangePasses<<",\"alternateFirst\":"<<d.priorRangeAlternateFirst<<",\"rejected\":{";
        for(unsigned i=0;i<EarlyGateCount;++i){if(i)s<<',';bf2oe_manual_capture::quoted(s,early_gate_name(i));s<<':'<<d.priorRangeRejects[i];}s<<"}}";
        s<<",\"pendingIdentity\":"<<(d.pendingIdentity?"true":"false")<<",\"pendingRows\":"<<(d.pendingRows?"true":"false");
        s<<",\"seedIdentityLocked\":"<<(d.seedIdentityLocked?"true":"false")<<",\"seedCoverageStatus\":\""<<(d.mcxCoverageReads?"scoped_mcx_bounds_read_attempted":"gpu_only_not_read_back")<<"\",\"seedProofReason\":";
        bf2oe_manual_capture::quoted(s,d.seedProofReason?d.seedProofReason:"unknown");
        s<<",\"samplerResolution\":";bf2oe_manual_capture::quoted(s,d.samplerResolution?d.samplerResolution:"unknown");
        s<<",\"markerRecoveryReason\":";bf2oe_manual_capture::quoted(s,d.markerRecoveryReason?d.markerRecoveryReason:"unknown");
        s<<",\"textureMarkerReason\":";bf2oe_manual_capture::quoted(s,d.markerReason?d.markerReason:"unknown");
        s<<",\"textureMarkerNameBytes\":\"";
        for(unsigned i=0;i<sizeof(d.markerName)&&d.markerName[i];++i){const unsigned char c=static_cast<unsigned char>(d.markerName[i]);if(c=='"'||c=='\\')s<<'\\'<<char(c);else if(c<32||c>=127)s<<"\\u00"<<"0123456789abcdef"[c>>4]<<"0123456789abcdef"[c&15];else s<<char(c);}s<<'"';
        s<<",\"seedProofAttempts\":"<<d.seedProofAttempts<<",\"seedProofAccepted\":"<<d.seedProofAccepted
         <<",\"seedFollowSubmissions\":"<<d.seedFollowSubmissions<<",\"seedVisibleCaptures\":"<<d.seedVisibleCaptures
         <<",\"seedRowBuilds\":"<<d.seedRowBuilds<<",\"seedCompositeSubmissions\":"<<d.seedCompositeSubmissions;
        s<<",\"timeoutReturns\":"<<d.timeoutReturns<<",\"nonAdsReturns\":"<<d.nonAdsReturns
         <<",\"compositedReturns\":"<<d.compositedReturns<<",\"searchStarts\":"<<d.searchStarts
         <<",\"adsTrue\":"<<d.adsTrue<<",\"adsFalse\":"<<d.adsFalse<<",\"adsErrors\":"<<d.adsErrors
         <<",\"costNames\":[\"clearEffect\",\"adsQuery\",\"tryHeadInclusive\",\"nonAdsClearProbe\",\"wrapperPrefixInclusive\"],\"cost\":[";
        for(unsigned n=0;n<d.cost.size();++n){if(n)s<<',';s<<'['<<d.cost[n].calls<<','<<d.cost[n].sampledCalls<<','<<d.cost[n].ticks<<']';}
        s<<"]}}";
    }s<<"]}\n";return s.str();
}
inline DWORD WINAPI writer(void* data){
    std::unique_ptr<Job> job(static_cast<Job*>(data));bool saved=false;DWORD error=0;
    const unsigned notice=job->notice;
    try{
        std::wstring path=bf2oe_manual_capture::log_root(),root=path;
        if(!path.empty()){
            for(const auto* part:{L"\\BF2OE",L"\\logs",L"\\lens-performance"}){path+=part;if(!bf2oe_manual_capture::directory(path,error))throw error;}
            wchar_t name[160];const auto& v=job->time;
            _snwprintf_s(name,_countof(name),_TRUNCATE,L"\\%04u%02u%02u-%02u%02u%02u-%03u-pid%lu-%u",v.wYear,v.wMonth,v.wDay,v.wHour,v.wMinute,v.wSecond,v.wMilliseconds,job->pid,job->number);path+=name;
            if(!bf2oe_manual_capture::directory(path,error))throw error;
            const auto body=json(*job);saved=bf2oe_manual_capture::write_file(path+L"\\summary.json",body.data(),body.size(),error);
            char line[192];_snprintf_s(line,sizeof(line),_TRUNCATE,"PID=%lu stage=%s_%s session=%u error=%lu\r\n",
                job->pid,job->thermalGap?"thermal_gap":"N27_F6",saved?"saved":"write_failed",job->number,error);
            HANDLE log=CreateFileW((root+L"\\BF2OE\\logs\\BF2OE.LensMVP.log").c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(log!=INVALID_HANDLE_VALUE){DWORD n=0;WriteFile(log,line,DWORD(strlen(line)),&n,nullptr);CloseHandle(log);}
        }
    }catch(...){OutputDebugStringA("BF2OE F6 performance marker write failed\n");}
    job.reset();bf2oe_notice::finish(notice,saved);lease()=false;return saved?0:1;
}
class Capture {
    static constexpr size_t History=120,Post=60;
    static constexpr unsigned ThermalGapLimit=3,ThermalGapSpacingMs=20000,ThermalStableFrames=4;
    std::unique_ptr<Frame[]> ring_;size_t next_=0,size_=0;
    Frame frame_{};std::uint64_t last_=0,present_=0,sequence_=0;
    std::unique_ptr<Job> job_;
    std::array<std::uint32_t,4> thermalOwner_{};
    unsigned thermalStable_=0,thermalGaps_=0;
    DWORD lastThermalGap_=0;
    bool start(bool thermalGap,DWORD tick) noexcept {
        bool expected=false;
        if(!lease().compare_exchange_strong(expected,true)){
            if(!thermalGap)bf2oe_notice::busy(6);
            return false;
        }
        const auto notice=thermalGap?0u:bf2oe_notice::begin(6);
        try{
            job_.reset(new Job);job_->notice=notice;job_->number=++serial();
            job_->thermalGap=thermalGap;job_->pid=GetCurrentProcessId();job_->requested=tick;job_->qpc=clock();
            LARGE_INTEGER f{};QueryPerformanceFrequency(&f);job_->frequency=std::uint64_t(f.QuadPart);GetLocalTime(&job_->time);
            job_->frames.reserve(History+Post);job_->before=size_;
            const size_t oldest=(next_+History-size_)%History;
            for(size_t n=0;n<size_;++n)job_->frames.push_back(ring_[(oldest+n)%History]);
            return true;
        }catch(...){job_.reset();lease()=false;bf2oe_notice::finish(notice,false);return false;}
    }
    bool thermal_missed() const {
        const auto& d=frame_.diagnostic;
        const auto& h=d.thermal;
        return !h.compositeSubmitted||h.postCopyFailed||h.postRestoreFailed||h.unprotectedFinalDraws||
            (d.lastComposite.nativeReturned&&FAILED(static_cast<HRESULT>(d.lastComposite.nativeHr)));
    }
    void seal(const char* reason) noexcept {
        if(!job_)return;const unsigned notice=job_->notice;
        try{
            job_->completion=reason;HMODULE pin=nullptr;
            if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&writer),&pin))throw 1;
            HANDLE thread=CreateThread(nullptr,0,writer,job_.get(),0,nullptr);
            if(!thread)throw 1;job_.release();CloseHandle(thread);return;
        }catch(...){job_.reset();lease()=false;bf2oe_notice::finish(notice,false);}
    }
public:
    explicit Capture(bool enabled):ring_(enabled?new(std::nothrow) Frame[History]:nullptr){
        frame_.diagnostic.enabled=this->enabled();
    }
    Frame& frame(){return frame_;}
    bool enabled()const{return bool(ring_);}
    bool recording()const{return bool(job_);}
    bool manual_window()const{return job_&&!job_->thermalGap;}
    uint64_t sample_serial()const{return sequence_+1;}
    bf2oe_scene::LensEvidence* pending_sample(uint64_t serial){
        return job_?job_->pending_sample(serial):nullptr;
    }
    void present_return(std::uint64_t ticks){present_=ticks;}
    bool check_thermal_gap() const {
        return enabled()&&thermalStable_>=ThermalStableFrames&&thermalGaps_<ThermalGapLimit&&
            thermal_missed()&&!job_&&!lease().load();
    }
    void thermal_gap(const std::array<std::uint32_t,4>& currentOwner) noexcept {
        if(currentOwner!=thermalOwner_||!check_thermal_gap())return;
        const DWORD now=GetTickCount();
        if(thermalGaps_&&DWORD(now-lastThermalGap_)<ThermalGapSpacingMs)return;
        if(start(true,now)){++thermalGaps_;lastThermalGap_=now;}
    }
    void end_frame(unsigned mode){
        if(!enabled()){reset_interval();return;}
        const auto now=clock();frame_.serial=++sequence_;frame_.mode=mode;
        frame_.intervalTicks=last_?now-last_:0;last_=now;
        frame_.previousPresentTicks=present_;present_=0;
        ring_[next_]=frame_;next_=(next_+1)%History;if(size_<History)++size_;
        if(job_){job_->frames.push_back(frame_);++job_->after;
            if(job_->after>=Post||DWORD(GetTickCount()-job_->requested)>=1000u)seal("window_complete");}
        if(!thermal_missed()){
            const std::array<std::uint32_t,4> owner{
                frame_.selectedKey[0],frame_.selectedKey[1],frame_.selectedKey[2],frame_.selectedKey[3]};
            if(owner!=thermalOwner_){thermalOwner_=owner;thermalStable_=0;}
            if(owner[0]&&owner[1]&&owner[2]&&owner[3]&&thermalStable_<ThermalStableFrames)++thermalStable_;
        }else thermalStable_=0;
        frame_=Frame{};
    }
    void key(bool down,bool foreground=true,bool allowed=true) noexcept {
        if(!enabled())return;
        const bool prior=physical_down().exchange(down);
        if(!foreground||!down||prior)return;
        if(!allowed){bf2oe_notice::require_force(6);return;}
        start(false,GetTickCount());
    }
    void reset_interval(){frame_=Frame{};frame_.diagnostic.enabled=enabled();last_=present_=0;}
    void cancel(const char* reason="device_reset"){thermalStable_=0;seal(reason);}
    ~Capture(){cancel("device_destroy");}
};
}
