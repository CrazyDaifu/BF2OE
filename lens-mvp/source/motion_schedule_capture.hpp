#pragma once
#include "motion_schedule_protocol.hpp"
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
struct Row {
    uint64_t begin, end, firstDraw;
    unsigned clears, draws, drawFailures, materials, tableSlots[4];
    HRESULT present;
    bool nativeRead, drawOwnerKnown;
    Snapshot native;
};
struct Job {
    uint64_t started, frequency;
    unsigned serial;
    const char* reason;
    std::vector<Row> rows;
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
    s<<"{\"type\":\"header\",\"version\":4,\"reason\":\""<<job.reason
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
         <<",\"drawWitness\":"<<(witnessed(r)?"true":"false")
         <<",\"effectiveSlots\":null,\"consumedHierarchy\":null,\"reuse\":null,\"mixed\":null";
        if(r.nativeRead){
            s<<",\"native\":{\"drops\":"<<n.dropped<<",\"mesh\":"<<n.mesh<<",\"paletteHash\":"<<n.paletteHash<<",\"update\":";
            pose_json(s,n.update);s<<",\"hierarchy\":";pose_json(s,n.hierarchy);
            s<<",\"wristJumpMask\":"<<jump<<",\"action\":";
            action_json(s,n.action,adjacent?&prior->native.action:nullptr);
            s<<R"(,"lastSightSwitch":)";
            switch_json(s,n);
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
    static constexpr size_t MaxRows=4096;
    std::unique_ptr<Job> job_;
    Ref<IDirect3DSurface9> target_;
    D3DVIEWPORT9 viewport_{};
    Row frame_{},present_{};
    uint32_t actor_=0,mesh_=0,palette_=0,epoch_=0,context_=0;
    std::atomic<bool> active_{false},keyDown_{false};
    bool inPresent_=false;
    void clearFrame(){frame_={};target_.reset();actor_=mesh_=palette_=epoch_=context_=0;}
public:
    bool active() const {return active_.load();}
    bool needsPresent(bool down) const {return down||keyDown_.load()||active();}
    void key(bool down,Control control) noexcept {
        const bool pressed=down&&!keyDown_;keyDown_=down;
        if(!pressed||job_)return;
        bool expected=false;if(!captureLease.compare_exchange_strong(expected,true))return;
        try{
            auto job=std::make_unique<Job>();job->rows.reserve(MaxRows);
            LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
            if(!f.QuadPart||control(Request,Begin,0,0)!=1){captureLease=false;return;}
            job->started=clock();job->frequency=uint64_t(f.QuadPart);job->serial=++captureNumber;
            clearFrame();job_=std::move(job);active_=true;
        }catch(...){captureLease=false;}
    }
    void boundary(IDirect3DDevice9* device,HRESULT clear,Control control) {
        if(!job_)return;
        ++frame_.clears;target_.reset();
        if(frame_.clears!=1||clear!=S_OK)return;
        Snapshot n{};
        if(control(Request,Read,reinterpret_cast<unsigned>(&n),sizeof(n))!=1||!n.mesh)return;
        if(FAILED(device->GetRenderTarget(0,target_.out()))||FAILED(device->GetViewport(&viewport_))){target_.reset();return;}
        actor_=n.hierarchy.actor;mesh_=n.mesh;palette_=n.hierarchy.palette;
        epoch_=n.hierarchy.epoch;context_=n.hierarchy.context;
    }
    bool drawCandidate() const {return job_&&target_.p;}
    uint32_t actor() const{return actor_;}
    uint32_t mesh() const{return mesh_;}
    uint32_t palette() const{return palette_;}
    bool mainTarget(IDirect3DDevice9* d) const {
        Ref<IDirect3DSurface9> rt;D3DVIEWPORT9 v{};
        return SUCCEEDED(d->GetRenderTarget(0,rt.out()))&&rt.p==target_.p&&SUCCEEDED(d->GetViewport(&v))&&
               v.X==viewport_.X&&v.Y==viewport_.Y&&v.Width==viewport_.Width&&v.Height==viewport_.Height&&
               v.MinZ==viewport_.MinZ&&v.MaxZ==viewport_.MaxZ;
    }
    void nativeDraw(unsigned subset,unsigned slots,uint64_t at,HRESULT out) {
        if(!job_||!target_.p)return;
        if(out!=D3D_OK){++frame_.drawFailures;return;}
        if(!frame_.draws)frame_.firstDraw=at;
        ++frame_.draws;frame_.materials|=1u<<subset;
        frame_.tableSlots[subset]=slots;
    }
    void discardScope(){clearFrame();}
    bool before(Control control){
        if(!job_||inPresent_)return false;
        present_=frame_;present_.begin=clock();
        auto& n=present_.native;
        present_.nativeRead=control(Request,Read,reinterpret_cast<unsigned>(&n),sizeof(n))==1;
        present_.drawOwnerKnown=present_.nativeRead&&actor_&&n.hierarchy.actor==actor_&&n.mesh==mesh_&&
          n.hierarchy.palette==palette_&&n.hierarchy.epoch==epoch_&&n.hierarchy.context==context_;
        clearFrame();inPresent_=true;return true;
    }
    void after(HRESULT hr,Control control){
        if(!job_||!inPresent_)return;
        inPresent_=false;
        present_.end=clock();present_.present=hr;
        job_->rows.push_back(present_); // MaxRows was reserved on explicit start.
        if(job_->rows.size()>=MaxRows||present_.end-job_->started>=14*job_->frequency)
            stop(control,job_->rows.size()>=MaxRows?"capacity":"time");
    }
    void stop(Control control,const char* reason) noexcept {
        if(!job_)return;
        active_=false;control(Request,End,0,0);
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
