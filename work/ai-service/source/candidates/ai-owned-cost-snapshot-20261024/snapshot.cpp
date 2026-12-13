#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using Bytes = std::vector<unsigned char>;
static constexpr size_t LIMIT = 64u * 1024u * 1024u;
static const char* KEYS[6] = {"nodes","polygons","node_polygons","vertices","vertex_indices","neighbors"};
static constexpr uint32_t STRIDES[6] = {24,20,4,12,4,4};
static constexpr uint32_t MAX_COUNTS[6] = {1000000,1000000,4000000,2000000,4000000,4000000};
static uint64_t read_calls=0,read_bytes=0;
struct Handle {
    HANDLE h = nullptr;
    explicit Handle(HANDLE p = nullptr) : h(p) {}
    ~Handle() { if(h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};
[[noreturn]] static void fail(const std::string& s) { throw std::runtime_error(s); }
static uint32_t u32(const Bytes& b,size_t o) { uint32_t v=0; if(o>b.size() || b.size()-o<4) fail("buffer bounds"); memcpy(&v,b.data()+o,4); return v; }
static float f32(const Bytes& b,size_t o) { const uint32_t v=u32(b,o); float f; memcpy(&f,&v,4); return f; }
static uint64_t ticks(HANDLE p) { FILETIME c,e,k,u; if(!GetProcessTimes(p,&c,&e,&k,&u)) fail("GetProcessTimes failed"); return (uint64_t(c.dwHighDateTime)<<32)|c.dwLowDateTime; }
static std::string error(const char* s) { return std::string(s)+" (win32="+std::to_string(GetLastError())+")"; }
static Bytes read(HANDLE p,uint32_t a,size_t n) {
    if(n>LIMIT || uint64_t(a)+n>0x100000000ull || (n && !a)) fail("remote range invalid");
    Bytes b(n); SIZE_T done=0;
    if(n){++read_calls;read_bytes+=n;if(!ReadProcessMemory(p,reinterpret_cast<LPCVOID>(uintptr_t(a)),b.data(),n,&done)||done!=n)fail(error("ReadProcessMemory"));}
    return b;
}
struct Frozen {
    DWORD pid;
    std::vector<HANDLE> held;
    std::set<DWORD> ids;
    bool resumed=false;
    explicit Frozen(DWORD p) : pid(p) {
        try {
            held.reserve(4096);
            // Once every game thread is suspended, that process cannot create another thread.
            // Re-enumerate to close ordinary creation races while the first pass was running.
            for(unsigned pass=0; pass<8; ++pass) {
                Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));
                if(snap.h==INVALID_HANDLE_VALUE) fail(error("thread snapshot"));
                THREADENTRY32 te{}; te.dwSize=sizeof(te);
                if(!Thread32First(snap.h,&te)) fail(error("Thread32First"));
                size_t added=0;
                do {
                    if(te.th32OwnerProcessID!=pid || ids.count(te.th32ThreadID)) continue;
                    if(held.size()>=4096) fail("thread count exceeds bound");
                    HANDLE t=OpenThread(THREAD_SUSPEND_RESUME|THREAD_QUERY_LIMITED_INFORMATION,FALSE,te.th32ThreadID);
                    if(!t) fail(error("OpenThread"));
                    if(GetProcessIdOfThread(t)!=pid) { CloseHandle(t); fail("thread owner changed"); }
                    if(SuspendThread(t)==DWORD(-1)) { CloseHandle(t); fail(error("SuspendThread")); }
                    // Reserve before any suspension in order to avoid allocation exceptions here.
                    held.push_back(t); ids.insert(te.th32ThreadID); ++added;
                } while(Thread32Next(snap.h,&te));
                if(GetLastError()!=ERROR_NO_MORE_FILES) fail(error("Thread32Next"));
                if(!added) { if(held.empty()) fail("no target threads"); return; }
            }
            fail("thread set did not stabilize");
        } catch(...) { if(!restore()) fail("THREAD_RESTORE_UNCONFIRMED during setup failure; exit target if it is stuck"); throw; }
    }
    bool restore() noexcept {
        size_t failed=0;
        for(size_t i=0;i<held.size();++i) {
            HANDLE h=held[i];
            if(ResumeThread(h)==DWORD(-1)) {
                DWORD code=STILL_ACTIVE;
                if(!GetExitCodeThread(h,&code) || code==STILL_ACTIVE) { held[failed++]=h; continue; }
            }
            CloseHandle(h);
        }
        held.resize(failed); resumed=held.empty(); return resumed;
    }
    ~Frozen() {
        if(!held.empty() && !restore()) std::cerr<<"THREAD_RESTORE_UNCONFIRMED after final retry; exit target if it is stuck\n";
        for(HANDLE h:held) CloseHandle(h);
    }
    Frozen(const Frozen&)=delete;
    Frozen& operator=(const Frozen&)=delete;
};
struct Spec { uint32_t tree,count,polygons,neighbors,cost; };
static_assert(sizeof(Spec)==20,"spec must be 20 bytes");
struct Map {
    Spec spec{};
    std::array<uint32_t,6> counts{};
    std::array<uint32_t,6> pointers{};
    std::array<Bytes,6> arrays;
    Bytes costs;
    uint32_t cost_begin=0,cost_end=0,cost_capacity=0;
    Bytes cost_pointers;
};
static void account(size_t& total,size_t n) { if(n>LIMIT-total) fail("snapshot exceeds 64 MiB"); total+=n; }
static Map capture(HANDLE p,const Spec& s,size_t& total) {
    Map m; m.spec=s; const Bytes head=read(p,s.tree,0x9c);
    if(u32(head,0x68)!=s.count || u32(head,0x80)!=s.polygons || u32(head,0x90)!=s.neighbors) fail("tree changed since request spec");
    for(size_t i=0;i<6;++i) {
        m.counts[i]=u32(head,0x64+4*i); m.pointers[i]=u32(head,0x7c+4*i);
        if(m.counts[i]>MAX_COUNTS[i]) fail(std::string(KEYS[i])+" count exceeds bound");
        const size_t n=size_t(m.counts[i])*STRIDES[i]; account(total,n); m.arrays[i]=read(p,m.pointers[i],n);
    }
    if(!m.counts[1] || !m.counts[3]) fail("empty navigation geometry");
    if(s.cost<0x10000||s.cost>0xfffffff0u||(s.cost&3))fail("owned cost object bounds/alignment");
    const Bytes obj=read(p,s.cost,16);
    const uint32_t begin=u32(obj,4),end=u32(obj,8),cap=u32(obj,12);
    if(begin<0x10000||cap>0xfffffffcu||begin>end || end>cap || (begin&3) || (end&3) || (cap&3) || uint64_t(cap)-begin>1024u*1024u) fail("invalid cost vector bounds");
    const uint32_t count=(end-begin)/4;
    if(!count || count>64) fail("cost count outside 1..64");
    const Bytes ptrs=read(p,begin,size_t(count)*4); account(total,size_t(count)*4);
    m.cost_begin=begin;m.cost_end=end;m.cost_capacity=cap;m.cost_pointers=ptrs;
    account(total,size_t(count)*4); // Retain both ordered pointers and owned values.
    m.costs.resize(size_t(count)*4);
    for(uint32_t i=0;i<count;++i) {
        const auto pointer=u32(ptrs,size_t(i)*4);
        if(pointer<0x10000||pointer>0xfffffffcu||(pointer&3))fail("owned cost record bounds/alignment");
        const Bytes value=read(p,pointer,4);
        if(!std::isfinite(f32(value,0))) fail("nonfinite material cost");
        memcpy(m.costs.data()+size_t(i)*4,value.data(),4);
    }
    return m;
}
static void validate(const Map& m) {
    const Bytes& rows=m.arrays[1];
    const uint32_t cost_count=uint32_t(m.costs.size()/4);
    for(uint32_t i=0;i<m.counts[1];++i) {
        const size_t o=size_t(i)*20; const uint32_t degree=rows[o],first=u32(rows,o+4);
        if(!degree || uint64_t(first)+degree>m.counts[4] || uint64_t(first)+degree>m.counts[5]) fail("polygon edge range invalid");
        if(rows[o+1]>=cost_count) fail("polygon material outside cost table");
        for(size_t k=8;k<20;k+=4) if(!std::isfinite(f32(rows,o+k))) fail("nonfinite polygon normal");
        for(uint32_t k=0;k<degree;++k) {
            const size_t edge=size_t(first+k)*4;
            const uint32_t vi=u32(m.arrays[4],edge),neighbor=u32(m.arrays[5],edge);
            if(vi>=m.counts[3]) fail("referenced vertex index invalid");
            if(neighbor!=0xffffffffu && neighbor>=m.counts[1]) fail("referenced neighbor polygon ID invalid");
            for(size_t xyz=0;xyz<12;xyz+=4) if(!std::isfinite(f32(m.arrays[3],size_t(vi)*12+xyz))) fail("nonfinite referenced vertex");
        }
    }
    // nodes/node_polygons are captured raw but not consumed by the current graph worker.
    // Do not reject unused entries or padding based on inferred query layouts.
}
static void save(const std::filesystem::path& p,const Bytes& b) {
    std::ofstream f(p,std::ios::binary|std::ios::trunc); if(!f) fail("cannot open output file");
    f.write(reinterpret_cast<const char*>(b.data()),std::streamsize(b.size())); if(!f) fail("cannot write output file");
}
static std::vector<Spec> load_spec(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary|std::ios::ate); if(!f) fail("cannot open spec");
    const auto size=f.tellg(); if(size<12 || size>332) fail("invalid spec size");
    Bytes b(static_cast<size_t>(size)); f.seekg(0); f.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size()));
    if(!f || memcmp(b.data(),"BF2NAVS1",8)) fail("invalid spec magic");
    const uint32_t n=u32(b,8); if(!n || n>16 || b.size()!=12+size_t(n)*20) fail("invalid spec count/length");
    std::vector<Spec> out(n); memcpy(out.data(),b.data()+12,size_t(n)*20); return out;
}
static uint64_t number(const char* s) { size_t n=0; const std::string a(s); if(a.empty() || a[0]=='-') fail("invalid integer"); const uint64_t v=std::stoull(a,&n,10); if(n!=a.size()) fail("invalid integer"); return v; }
static int snapshot(int argc,char** argv) {
    if(argc!=6) fail("usage: --snapshot PID creationTicks spec.bin outdir");
    const uint64_t pid64=number(argv[2]),wanted=number(argv[3]);
    if(!pid64 || pid64>0xffffffffu || pid64==GetCurrentProcessId()) fail("invalid target PID");
    const auto specs=load_spec(argv[4]); const std::filesystem::path out(argv[5]);
    if(std::filesystem::exists(out/"SNAPSHOT.json")) fail("output already contains snapshot");
    Handle p(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,DWORD(pid64)));
    if(!p.h) fail(error("OpenProcess"));
    if(ticks(p.h)!=wanted) fail("creation ticks mismatch");
    if(WaitForSingleObject(p.h,0)!=WAIT_TIMEOUT) fail("target is not running");
    std::vector<Map> maps; maps.reserve(specs.size()); size_t total=0; size_t thread_count=0;
    LARGE_INTEGER freq{},start{},stop{}; QueryPerformanceFrequency(&freq);
    {
        QueryPerformanceCounter(&start); Frozen frozen{DWORD(pid64)}; thread_count=frozen.held.size();
        if(ticks(p.h)!=wanted) fail("creation ticks changed");
        for(const Spec& s:specs) maps.push_back(capture(p.h,s,total));
        if(!frozen.restore()) fail("THREAD_RESTORE_UNCONFIRMED: at least one live thread could not be resumed; final retry follows; exit target if stuck");
        QueryPerformanceCounter(&stop);
    }
    // No graph validation, formatting or disk writes while the target is suspended.
    for(const Map& m:maps) validate(m);
    std::filesystem::create_directories(out);
    std::ostringstream j; j<<"{\n  \"schema\":\"BF2NAV_OWNED_V1\",\n  \"pid\":"<<pid64<<",\n  \"creation_ticks\":"<<wanted<<",\n  \"threads_resumed\":true,\n  \"suspended_threads\":"<<thread_count<<",\n  \"freeze_ms\":"<<(double(stop.QuadPart-start.QuadPart)*1000.0/double(freq.QuadPart))<<",\n  \"owned_bytes\":"<<total<<",\n  \"maps\":[\n";
    for(size_t i=0;i<maps.size();++i) {
        const Map& m=maps[i]; if(i) j<<",\n";
        j<<"    {\"spec_index\":"<<i<<",\"tree\":"<<m.spec.tree<<",\"cost_object\":"<<m.spec.cost<<",\"polygon_array\":"<<m.spec.polygons<<",\"neighbor_array\":"<<m.spec.neighbors<<",\"counts\":{";
        for(size_t k=0;k<6;++k) { if(k) j<<','; j<<'"'<<KEYS[k]<<"\":"<<m.counts[k]; }
        j<<"},\"pointers\":{";
        for(size_t k=0;k<6;++k) { if(k) j<<','; j<<'"'<<KEYS[k]<<"\":"<<m.pointers[k]; }
        j<<"},\"cost_count\":"<<m.costs.size()/4<<",\"owned_cost_descriptor\":{\"schema\":\"BF2_OWNED_COST_V1\",\"object\":"<<m.spec.cost<<",\"begin\":"<<m.cost_begin<<",\"end\":"<<m.cost_end<<",\"capacity\":"<<m.cost_capacity<<",\"record_pointers\":[";
        for(size_t k=0;k<m.cost_pointers.size()/4;++k){if(k)j<<',';j<<u32(m.cost_pointers,k*4);}
        j<<"]},\"files\":{";
        for(size_t k=0;k<7;++k) {
            const std::string key=k<6?KEYS[k]:"costs",file="map"+std::to_string(i)+"_"+key+".bin";
            save(out/file,k<6?m.arrays[k]:m.costs); if(k) j<<','; j<<'"'<<key<<"\":\""<<file<<'"';
        }
        j<<"}}";
    }
    j<<"\n  ],\n  \"snapshot_read_calls\":"<<read_calls<<",\n  \"snapshot_read_requested_bytes\":"<<read_bytes<<"\n}\n"; const std::string js=j.str(); save(out/"SNAPSHOT.json",Bytes(js.begin(),js.end()));
    std::cout<<"snapshot maps="<<maps.size()<<" bytes="<<total<<" threads_resumed="<<thread_count<<"\n"; return 0;
}
static uint32_t address(const void* p) { const uintptr_t n=reinterpret_cast<uintptr_t>(p); if(n>0xffffffffu) fail("fixture requires x86"); return uint32_t(n); }
static void put(Bytes& b,size_t o,uint32_t v) { if(o+4>b.size()) fail("fixture bounds"); memcpy(b.data()+o,&v,4); }
static void putf(Bytes& b,size_t o,float f) { uint32_t v=0; memcpy(&v,&f,4); put(b,o,v); }
static int fixture() {
    Bytes head(0x9c),nodes(24),polygons(40),node_polygons(8),vertices(48),indices(24),neighbors(24),costobj(16),costptrs(36);
    std::array<float,9> costs{{-1,1,1,1,1,1000,1,1000,1}};
    nodes[16]=1; nodes[17]=2; put(node_polygons,4,1);
    for(size_t i=0;i<2;++i) { polygons[i*20]=3;polygons[i*20+1]=1;put(polygons,i*20+4,uint32_t(i*3));putf(polygons,i*20+12,1); }
    const float v[12]={0,0,0, 1,0,0, 0,0,1, 1,0,1}; memcpy(vertices.data(),v,sizeof(v));
    const uint32_t vi[6]={0,1,2,1,3,2},nb[6]={0xffffffffu,1,0xffffffffu,0xffffffffu,0xffffffffu,0}; memcpy(indices.data(),vi,sizeof(vi));memcpy(neighbors.data(),nb,sizeof(nb));
    const std::array<Bytes*,6> arrays{{&nodes,&polygons,&node_polygons,&vertices,&indices,&neighbors}};
    const uint32_t counts[6]={1,2,2,4,6,6};
    for(size_t i=0;i<6;++i) { put(head,0x64+4*i,counts[i]);put(head,0x7c+4*i,address(arrays[i]->data())); }
    for(size_t i=0;i<9;++i) put(costptrs,i*4,address(&costs[i]));
    put(costobj,4,address(costptrs.data()));put(costobj,8,address(costptrs.data())+36);put(costobj,12,address(costptrs.data())+36);
    std::atomic<bool> done{false}; std::atomic<uint64_t> heartbeat{0};
    std::thread worker([&] { while(!done.load()) { ++heartbeat; Sleep(1); } });
    std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks(GetCurrentProcess())<<",\"tree\":"<<address(head.data())<<",\"expectedpolygoncount\":2,\"expectedpolyptr\":"<<address(polygons.data())<<",\"expectedneighborptr\":"<<address(neighbors.data())<<",\"costobj\":"<<address(costobj.data())<<"}"<<std::endl;
    std::string line;
    while(std::getline(std::cin,line) && line!="quit") {
        if(line=="bad_vertex") put(indices,0,999);
        else if(line=="good_vertex") put(indices,0,0);
        else if(line=="bad_count") put(head,0x70,0xffffffffu);
        else if(line=="good_count") put(head,0x70,4);
        else if(line=="bad_cost") put(costobj,8,address(costptrs.data())+37);
        else if(line=="good_cost") put(costobj,8,address(costptrs.data())+36);
        else if(line=="bad_record_alignment") put(costptrs,0,address(&costs[0])+1);
        else if(line=="good_record") put(costptrs,0,address(&costs[0]));
        else if(line=="duplicate_record") put(costptrs,4,address(&costs[2]));
        std::cout<<"{\"heartbeat\":"<<heartbeat.load()<<"}"<<std::endl;
    }
    done=true;worker.join();return 0;
}
int main(int argc,char** argv) {
    try { if(argc==2 && std::string(argv[1])=="--fixture") return fixture(); if(argc>1 && std::string(argv[1])=="--snapshot") return snapshot(argc,argv); fail("expected --fixture or --snapshot"); }
    catch(const std::exception& e) { std::cerr<<e.what()<<std::endl; return 1; }
}
