#pragma once
#include "motion_palette_match.hpp"
#include "motion_action_json.hpp"
#include <locale>
#include "manual_capture.hpp"
#include "coverage.hpp"
#include <atomic>
#include <memory>
#include <sstream>
#include <vector>

namespace bf2oe_motion_schedule {
using Control=unsigned (*)(int,unsigned,unsigned,unsigned);
using coverage::Ref;
inline uint64_t clock(){ LARGE_INTEGER q{};QueryPerformanceCounter(&q);return uint64_t(q.QuadPart); }
inline std::atomic<bool> captureLease{false};
inline std::atomic<unsigned> captureNumber{0};
// A pre-DIP hierarchy sample is a time bound, never proof of palette consumption.
struct DrawSample {
    uint64_t qpc;
    unsigned subset, slots, serial, hash, dropped;
    uint64_t hierarchyQpc, probeStart;
    coverage::DrawArgs draw;
    bf2oe_motion_palette::Evidence evidence;
};
struct Row {
    unsigned clearCandidates, original, matched, hands, targetMisses, ownerMisses;
    const char* boundaryStage;
    uintptr_t device;
    DWORD thread;
    unsigned boundarySerial;
    unsigned firstSample, sampleCount;
    uint64_t begin, end, firstDraw;
    unsigned clears, draws, drawFailures, materials, tableSlots[4];
    HRESULT present;
    bool nativeRead, drawOwnerKnown;
    Snapshot native;
    Timing timing;
    PartSample parts;
    bool partsKnown;
    bool timingKnown;
};
struct Job {
    uint64_t started, frequency;
    unsigned serial;
    const char* reason;
    std::vector<Row> rows;
    std::vector<DrawSample> samples;
};
inline void pose_json(std::ostringstream& s,const Pose& p) {
    s<<"{\"serial\":"<<p.serial<<",\"qpc\":"<<((uint64_t(p.qpcHigh)<<32)|p.qpcLow)
      <<",\"actor\":"<<p.actor<<",\"weapon\":"<<p.weapon<<",\"context\":"<<p.context
      <<",\"skeleton\":"<<p.skeleton<<",\"epoch\":"<<p.epoch<<",\"thread\":"<<p.thread<<'}';
}
inline bool witnessed(const Row& r) {
    return r.present==S_OK&&r.nativeRead&&r.drawOwnerKnown&&r.clears==1&&r.draws;
}
inline std::string json_lines(const Job& job) {
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s.precision(9);
    s<<"{\"type\":\"header\",\"version\":4,\"drawSampleVersion\":1,\"paletteMatchVersion\":1,\"timingVersion\":1,\"movementVersion\":1,\"pid\":"<<GetCurrentProcessId()
        <<",\"processStartFileTime\":"<<bf2oe_scene::creation()<<",\"reason\":\""<<job.reason
        <<"\",\"qpcFrequency\":"<<job.frequency<<",\"startQpc\":"<<job.started
        <<",\"calibrationMs\":2000,\"targetMs\":14000,\"paletteConsumed\":\"unknown\"}\n";
    std::ostringstream bookmarks;
    bookmarks.imbue(std::locale::classic());
    bool anyJump=false;
    unsigned known=0,pairs=0,successful=0;
    for(size_t i=0;i<job.rows.size();++i){
        const auto& r=job.rows[i];const auto& n=r.native;
        const Row* prior=i?&job.rows[i-1]:nullptr;
        unsigned jump=0;
        const bool adjacent=prior&&prior->nativeRead&&r.nativeRead&&prior->present==S_OK&&
                            r.present==S_OK&&consecutive_pose(prior->native,n);
        if(adjacent){
            jump=jump_mask(prior->native,n);
            if(jump){
                if(anyJump)bookmarks<<',';
                anyJump=true;
                bookmarks<<(i+1);
            }
        }
        if(r.present==S_OK)++successful;
        if(witnessed(r)){
            ++known;
            if(i&&witnessed(job.rows[i-1])){
                const auto& p=job.rows[i-1].native;
                if(p.hierarchy.epoch==n.hierarchy.epoch&&p.hierarchy.actor==n.hierarchy.actor&&
                   p.hierarchy.weapon==n.hierarchy.weapon&&p.hierarchy.context==n.hierarchy.context&&
                   p.mesh==n.mesh&&p.dropped==n.dropped&&job.rows[i-1].materials==r.materials)++pairs;
            }
        }
        s<<"{\"type\":\"present\",\"attempt\":"<<i+1<<",\"beginQpc\":"<<r.begin<<",\"endQpc\":"<<r.end
         <<",\"hresult\":"<<uint32_t(r.present)<<",\"nearClears\":"<<r.clears
         <<",\"originalLocalMeshDraws\":"<<r.draws<<",\"drawFailures\":"<<r.drawFailures
         <<",\"firstDrawQpc\":"<<r.firstDraw<<",\"materialMask\":"<<r.materials
         <<",\"tableSlots\":["<<r.tableSlots[0]<<','<<r.tableSlots[1]<<','<<r.tableSlots[2]<<','<<r.tableSlots[3]<<']'
         <<",\"captureRoute\":\"" <<(r.boundaryStage?r.boundaryStage:"no_verified_boundary")<<'"'
         <<",\"fullDepthCandidates\":"<<r.clearCandidates<<",\"captureDevice\":"<<r.device
         <<",\"captureThread\":"<<r.thread<<",\"boundaryHierarchy\":"<<r.boundarySerial
         <<",\"originalCandidates\":"<<r.original<<",\"matchedTokens\":"<<r.matched
         <<",\"handMatches\":"<<r.hands<<",\"targetMisses\":"<<r.targetMisses
         <<",\"ownerMisses\":"<<r.ownerMisses<<",\"drawSamplesLost\":"<<(r.draws-r.sampleCount)
         <<",\"preDrawHierarchy\":[";
        for(unsigned j=0;j<r.sampleCount;++j){
            const auto& x=job.samples[r.firstSample+j];
            const auto& e=x.evidence;
            if(j)s<<',';
            s<<"{\"qpc\":"<<x.qpc<<",\"subset\":"<<x.subset<<",\"slots\":"<<x.slots
             <<",\"serial\":"<<x.serial<<",\"hierarchyQpc\":"<<x.hierarchyQpc<<",\"probeStart\":"<<x.probeStart
             <<",\"paletteHash\":"<<x.hash<<",\"drops\":"<<x.dropped
             <<",\"paletteMatch\":{\"status\":\""<<e.status<<"\",\"tested\":"<<e.tested
             <<",\"matches\":"<<e.matches<<",\"tableMatches\":"<<e.tableMatches<<",\"sameSlots\":"<<e.sameSlots
             <<",\"serial\":"<<e.serial<<",\"qpc\":"<<e.qpc<<",\"update\":"<<e.update
             <<",\"latestUpdate\":"<<e.latestUpdate<<",\"updateQpc\":"<<e.updateQpc
             <<",\"lod\":"<<e.lod<<",\"stamp\":"<<e.stamp<<",\"shader\":"<<e.shader<<'}'
             <<",\"dip\":["<<unsigned(x.draw.type)<<','<<x.draw.base<<','<<x.draw.minimum<<','<<x.draw.vertices
             <<','<<x.draw.first<<','<<x.draw.primitives<<"]}";
        }
        s<<']'
         <<",\"drawWitness\":"<<(witnessed(r)?"true":"false")
         <<",\"effectiveSlots\":null,\"consumedHierarchy\":null,\"reuse\":null,\"mixed\":null";
        if(r.nativeRead){
            s<<",\"native\":{\"drops\":"<<n.dropped<<",\"mesh\":"<<n.mesh<<",\"paletteHash\":"<<n.paletteHash<<",\"update\":";
            pose_json(s,n.update);s<<",\"hierarchy\":";pose_json(s,n.hierarchy);
            s<<",\"timing\":";
            if(!r.timingKnown)s<<"null";
            else{
                const auto& t=r.timing;
                s<<"{\"gateAtUpdate\":"<<t.gateAtUpdate<<",\"gateAtPresent\":"<<t.gateAtPresent
                 <<",\"entered\":"<<t.entered<<",\"local\":"<<t.local<<",\"returned\":"<<t.returned
                 <<",\"lockMiss\":"<<t.lockMiss<<",\"scopeMiss\":"<<t.scopeMiss
                 <<",\"depthMiss\":"<<t.depthMiss<<",\"proofMiss\":"<<t.proofMiss
                 <<",\"markLoss\":"<<t.markLoss<<",\"comparedHierarchy\":"<<t.comparedHierarchy
                 <<",\"paletteDifferent\":"<<t.paletteDifferent
                 <<",\"entryUpdate\":"<<t.entryUpdate<<",\"entryThread\":"<<t.entryThread
                 <<",\"entryQpc\":"<<((uint64_t(t.entryHigh)<<32)|t.entryLow)
                 <<",\"returnUpdate\":"<<t.returnUpdate<<",\"returnThread\":"<<t.returnThread
                 <<",\"returnQpc\":"<<((uint64_t(t.returnHigh)<<32)|t.returnLow)<<'}';
            }
            s<<",\"wristJumpMask\":"<<jump<<",\"action\":";
            action_json(s,n.action,adjacent?&prior->native.action:nullptr);
            s<<R"(,"gunParts":)";
            if(r.partsKnown)parts_json(s,r.parts);else s<<"null";
            s<<R"(,"lastSightSwitch":)";
            switch_json(s,n);
            s<<R"(,"movement":)";
            movement_json(s,n);
            if(n.hierarchy.serial){
                s<<",\"hierarchyMatrices7_33_54Bits\":[";
                for(unsigned k=0;k<3;++k){if(k)s<<',';s<<'[';
                    for(unsigned j=0;j<16;++j){if(j)s<<',';s<<n.matrices[k][j];}s<<']';}
                s<<']';
            }
            s<<'}';
        }else s<<",\"native\":null";
        s<<"}\n";
    }
    s<<"{\"type\":\"summary\",\"attempts\":"<<job.rows.size()<<",\"successfulPresents\":"<<successful
     <<",\"presentWithLocalMeshWitness\":"<<known<<",\"adjacentWitnessPairs\":"<<pairs
     <<",\"wristJumpAttempts\":["<<bookmarks.str()<<"]"
     <<",\"paletteReusePairs\":null,\"longestPaletteReuse\":null,\"mixed\":null"
     <<",\"unknownPaletteProvenance\":"<<job.rows.size()<<"}\n";
    return s.str();
}
inline DWORD WINAPI writer(void* data) {
    std::unique_ptr<Job> job(static_cast<Job*>(data));
    bool written=false;
    try{
        DWORD error=0;auto path=bf2oe_manual_capture::log_root();
        if(!path.empty()){
            bool okay=true;
            for(const auto* part:{L"\\BF2OE",L"\\logs",L"\\motion-schedule"}){
                path+=part;if(!bf2oe_manual_capture::directory(path,error)){okay=false;break;}
            }
            if(okay){
                const auto body=json_lines(*job);
                const auto file=path+L"\\motion-"+std::to_wstring(GetCurrentProcessId())+
                                L"-"+std::to_wstring(job->started)+L"-"+std::to_wstring(job->serial)+L".jsonl";
                written=bf2oe_manual_capture::write_file(file,body.data(),body.size(),error);
            }
        }
    }catch(...){}
    captureLease=false;
    return written?0:1;
}
class Capture {
    static constexpr size_t MaxRows=4096, MaxSamples=MaxRows*8;
    std::unique_ptr<Job> job_;
    Ref<IDirect3DSurface9> target_;
    Ref<IDirect3DVertexShader9> shader_;
    bool knownLayout_=false;
    std::unique_ptr<bf2oe_motion_palette::History> history_;
    void observePalette(IDirect3DDevice9* d,Control control,const Snapshot& n,DrawSample& x){
        using namespace bf2oe_motion_palette;
        auto& e=x.evidence;
        const auto& u=n.update;
        if(u.actor==actor_&&u.weapon==weapon_&&u.skeleton==skeleton_&&u.context==context_&&
           u.thread==n.hierarchy.thread&&u.epoch==epoch_){
            e.latestUpdate=u.serial;e.updateQpc=(uint64_t(u.qpcHigh)<<32)|u.qpcLow;
        }
        Ref<IDirect3DVertexShader9> vs;
        e.status="no_shader";
        if(d->GetVertexShader(vs.out())!=S_OK||!vs.p)return;
        e.shader=uintptr_t(vs.p);
        if(shader_.p!=vs.p){
            shader_.reset();shader_.p=vs.p;vs.p=nullptr;
            knownLayout_=shaderLayout(shader_.p);
        }
        if(!knownLayout_){e.status="layout_unverified";return;}
        Table table;
        if(!readTable(mesh_,x.subset,x.slots,table)){e.status="table_unavailable";return;}
        e.lod=table.lod;e.stamp=table.stamp;
        float constants[26*12];
        if(d->GetVertexShaderConstantF(0,constants,3*x.slots)!=S_OK){e.status="constants_unavailable";return;}
        if(control(Request,ReadHistory,reinterpret_cast<unsigned>(history_.get()),sizeof(History))!=1){
            e.status="history_unavailable";return;
        }
        Snapshot check{};
        if(control(Request,Read,reinterpret_cast<unsigned>(&check),sizeof(check))!=1||!sameOwner(check)||
           check.dropped!=n.dropped||check.hierarchy.serial!=n.hierarchy.serial||check.update.serial!=u.serial){
            e.status="snapshot_changed";return;
        }
        compare(*history_,n,table,constants,x.slots,e);
    }
    D3DVIEWPORT9 viewport_{};
    Row frame_{},present_{};
    uint32_t actor_=0,mesh_=0,palette_=0,epoch_=0,context_=0,weapon_=0,skeleton_=0;
    std::atomic<bool> active_{false},keyDown_{false};
    bool inPresent_=false;
    void clearFrame(){frame_={};target_.reset();actor_=mesh_=palette_=epoch_=context_=weapon_=skeleton_=0;}
public:
    bool active() const {return active_.load();}
    bool needsPresent(bool down) const {return down||keyDown_.load()||active();}
    void key(bool down,Control control) noexcept {
        const bool pressed=down&&!keyDown_;keyDown_=down;
        if(!pressed||job_)return;
        bool expected=false;if(!captureLease.compare_exchange_strong(expected,true))return;
        try{
            auto job=std::make_unique<Job>();job->rows.reserve(MaxRows);job->samples.reserve(MaxSamples);
            auto history=std::make_unique<bf2oe_motion_palette::History>();
            LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
            if(!f.QuadPart||control(Request,Begin,0,0)!=1){captureLease=false;return;}
            job->started=clock();job->frequency=uint64_t(f.QuadPart);job->serial=++captureNumber;
            clearFrame();history_=std::move(history);job_=std::move(job);active_=true;
        }catch(...){captureLease=false;}
    }
    void fullDepthCandidate(){if(job_)++frame_.clearCandidates;}
    // Only the verified renderer clear or the paired forwarded world clear may
    // arm this read-only path. A proxy does not grant auxiliary rendering rights.
    void boundary(IDirect3DDevice9* device,HRESULT clear,Control control,const char* route) {
        if(!job_)return;
        ++frame_.clears;target_.reset();
        frame_.thread=GetCurrentThreadId();frame_.device=uintptr_t(device);
        if(frame_.clears!=1){frame_.boundaryStage="multiple_boundaries";return;}
        if(clear!=S_OK){frame_.boundaryStage="clear_failed";return;}
        Snapshot n{};
        if(control(Request,Read,reinterpret_cast<unsigned>(&n),sizeof(n))!=1||!n.mesh||!n.hierarchy.serial){
            frame_.boundaryStage="owner_unavailable";return;
        }
        frame_.boundarySerial=n.hierarchy.serial;
        frame_.boundaryStage="target_unavailable";
        if(!device||FAILED(device->GetRenderTarget(0,target_.out()))||!target_.p||FAILED(device->GetViewport(&viewport_))||!viewport_.Width||!viewport_.Height){target_.reset();return;}
        frame_.boundaryStage=route;
        actor_=n.hierarchy.actor;mesh_=n.mesh;palette_=n.hierarchy.palette;
        epoch_=n.hierarchy.epoch;context_=n.hierarchy.context;
        weapon_=n.hierarchy.weapon;skeleton_=n.hierarchy.skeleton;
    }
    bool drawCandidate(bool matched){
        if(!job_||!target_.p)return false;
        ++frame_.original;
        if(matched)++frame_.matched;
        return matched;
    }
    bool sameOwner(const Snapshot& n) const {
        const auto& h=n.hierarchy;
        return actor_&&h.actor==actor_&&n.mesh==mesh_&&h.palette==palette_&&
               h.epoch==epoch_&&h.context==context_&&h.weapon==weapon_&&h.skeleton==skeleton_;
    }
    uint32_t actor() const{return actor_;}
    uint32_t mesh() const{return mesh_;}
    uint32_t palette() const{return palette_;}
    bool mainTarget(IDirect3DDevice9* d) const {
        Ref<IDirect3DSurface9> rt;D3DVIEWPORT9 v{};
        return SUCCEEDED(d->GetRenderTarget(0,rt.out()))&&rt.p==target_.p&&SUCCEEDED(d->GetViewport(&v))&&
               v.X==viewport_.X&&v.Y==viewport_.Y&&v.Width==viewport_.Width&&v.Height==viewport_.Height&&
               v.MinZ==viewport_.MinZ&&v.MaxZ==viewport_.MaxZ;
    }
    bool beforeDraw(IDirect3DDevice9* d,Control control,unsigned subset,unsigned slots,
                    const coverage::DrawArgs& draw,DrawSample& sample){
        ++frame_.hands;
        if(uintptr_t(d)!=frame_.device||GetCurrentThreadId()!=frame_.thread||!mainTarget(d)){
            ++frame_.targetMisses;return false;
        }
        Snapshot n{};
        if(control(Request,Read,reinterpret_cast<unsigned>(&n),sizeof(n))!=1||!sameOwner(n)||!n.hierarchy.serial){
            ++frame_.ownerMisses;return false;
        }
        const auto& h=n.hierarchy;
        sample={0,subset,slots,h.serial,n.paletteHash,n.dropped,(uint64_t(h.qpcHigh)<<32)|h.qpcLow,clock(),draw,{}};
        if(job_->samples.size()<MaxSamples)observePalette(d,control,n,sample);
        sample.qpc=clock();
        return true;
    }
    void nativeDraw(const DrawSample& sample,HRESULT out) {
        if(!job_||!target_.p)return;
        if(out!=D3D_OK){++frame_.drawFailures;return;}
        if(!frame_.draws)frame_.firstDraw=sample.qpc;
        if(job_->samples.size()<MaxSamples){
            if(!frame_.sampleCount)frame_.firstSample=unsigned(job_->samples.size());
            job_->samples.push_back(sample);
            ++frame_.sampleCount;
        }
        const auto subset=sample.subset,slots=sample.slots;
        ++frame_.draws;frame_.materials|=1u<<subset;
        frame_.tableSlots[subset]=slots;
    }
    void discardScope(){
        if(job_&&frame_.sampleCount)job_->samples.resize(frame_.firstSample);
        clearFrame();
    }
    bool before(Control control){
        if(!job_||inPresent_)return false;
        present_=frame_;present_.begin=clock();
        auto& n=present_.native;
        present_.nativeRead=control(Request,Read,reinterpret_cast<unsigned>(&n),sizeof(n))==1;
        auto& t=present_.timing;
        present_.timingKnown=present_.nativeRead&&control(Request,ReadTiming,reinterpret_cast<unsigned>(&t),sizeof(t))==1&&
                             t.update==n.update.serial&&t.hierarchy==n.hierarchy.serial&&t.dropped==n.dropped;
        present_.drawOwnerKnown=present_.nativeRead&&sameOwner(n);
        auto& parts=present_.parts;
        present_.partsKnown=present_.drawOwnerKnown&&n.action.pass&&
            control(Request,ReadParts,reinterpret_cast<unsigned>(&parts),sizeof(parts))==1&&
            parts.serial==n.hierarchy.serial&&parts.pass==n.action.pass;
        clearFrame();inPresent_=true;return true;
    }
    void after(HRESULT hr,Control control){
        if(!job_||!inPresent_)return;
        inPresent_=false;
        present_.end=clock();present_.present=hr;
        job_->rows.push_back(present_); // MaxRows was reserved on explicit start.
        if(job_->samples.size()>=MaxSamples)stop(control,"draw_capacity");
        else if(job_->rows.size()>=MaxRows||present_.end-job_->started>=14*job_->frequency)
            stop(control,job_->rows.size()>=MaxRows?"capacity":"time");
    }
    void stop(Control control,const char* reason) noexcept {
        if(!job_)return;
        active_=false;shader_.reset();history_.reset();control(Request,End,0,0);
        clearFrame();inPresent_=false;job_->reason=reason;
        // Ownership passes to the worker before it is allowed to execute.
        HMODULE pin=nullptr;
        if(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                              reinterpret_cast<LPCWSTR>(&writer),&pin)){
            Job* raw=job_.release();
            HANDLE thread=CreateThread(nullptr,0,writer,raw,0,nullptr);
            if(thread){CloseHandle(thread);return;}
            delete raw;
        }else job_.reset();
        captureLease=false;
    }
};
}
