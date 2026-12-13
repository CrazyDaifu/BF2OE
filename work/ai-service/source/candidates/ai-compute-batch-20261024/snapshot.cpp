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
static const char* KEYS[6] = {"polygons","cluster_polygons","clusters","portals","weights","costs"};
static constexpr uint32_t STRIDES[6] = {20,4,16,20,4,4};
static constexpr uint32_t MAX_COUNTS[6] = {1000000,1000000,65535,2000000,4000000,256};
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
    if(n && (!ReadProcessMemory(p,reinterpret_cast<LPCVOID>(uintptr_t(a)),b.data(),n,&done) || done!=n)) fail(error("ReadProcessMemory"));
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

struct Spec { uint32_t tree,graph,selector,cluster_count,cluster_ptr,portal_count,portal_ptr,cost; };
static_assert(sizeof(Spec)==32,"spec size");
struct Map { Spec spec{};std::array<uint32_t,6> counts{},pointers{};std::array<Bytes,6> arrays; };
static void account(size_t& total,size_t n) { if(n>LIMIT-total) fail("snapshot exceeds 64 MiB");total+=n; }
static Map capture(HANDLE p,const Spec& s,size_t& total) {
 Map m;m.spec=s;if(s.selector>65535)fail("selector exceeds uint16");
 const Bytes q=read(p,s.tree,0x94),g=read(p,s.graph,0x30);
 if(u32(g,0xc)!=s.cluster_count || u32(g,8)!=s.cluster_ptr || u32(g,0x10)!=s.portal_count || u32(g,0x14)!=s.portal_ptr)fail("cluster graph changed since spec");
 m.counts={u32(q,0x68),u32(g,4),u32(g,0xc),u32(g,0x10),u32(g,0x28),0};
 m.pointers={u32(q,0x80),u32(g,0),u32(g,8),u32(g,0x14),u32(g,0x2c),0};
 for(size_t i=0;i<5;++i){if(m.counts[i]>MAX_COUNTS[i])fail(std::string(KEYS[i])+" count bound");const size_t n=size_t(m.counts[i])*STRIDES[i];account(total,n);m.arrays[i]=read(p,m.pointers[i],n);}
 if(!m.counts[0] || !m.counts[2])fail("empty cluster graph");
 if(s.cost){const Bytes o=read(p,s.cost,16);const uint32_t begin=u32(o,4),end=u32(o,8),cap=u32(o,12);
  if(begin<0x10000 || begin>end || end>cap || ((end-begin)&3) || ((cap-begin)&3) || uint64_t(cap)-begin>1024u*1024u)fail("cost vector bounds");
  m.counts[5]=(end-begin)/4;if(!m.counts[5] || m.counts[5]>256)fail("cost count bound");
  const Bytes ptrs=read(p,begin,size_t(m.counts[5])*4);account(total,size_t(m.counts[5])*4);m.arrays[5].resize(size_t(m.counts[5])*4);
  for(uint32_t i=0;i<m.counts[5];++i){const Bytes v=read(p,u32(ptrs,size_t(i)*4),4);memcpy(m.arrays[5].data()+size_t(i)*4,v.data(),4);}
 }
 return m;
}
static uint16_t u16(const Bytes& b,size_t o){if(o>b.size() || b.size()-o<2)fail("u16 bounds");uint16_t v;memcpy(&v,b.data()+o,2);return v;}
static void validate(const Map& m){
 for(uint32_t i=0;i<m.counts[1];++i)if(u32(m.arrays[1],size_t(i)*4)>=m.counts[0])fail("cluster polygon ID out of range");
 for(uint32_t i=0;i<m.counts[2];++i){const size_t r=size_t(i)*16;const uint32_t first=u32(m.arrays[2],r),npoly=u32(m.arrays[2],r+4);const uint32_t p=u16(m.arrays[2],r+8),n=u16(m.arrays[2],r+10),w=u16(m.arrays[2],r+12);
  if(uint64_t(first)+npoly>m.counts[1])fail("cluster polygon span");
  if(uint64_t(p)+uint64_t(n)*(m.spec.selector+1ull)>m.counts[3])fail("selector portal span");
  if(n>512)fail("cluster degree exceeds worker bound");
  if(n>=2){const uint64_t tri=uint64_t(n)*(n-1)/2;const uint64_t end=uint64_t(w)+(tri&65535)*(m.spec.selector+1ull);if(tri>65535 || end>m.counts[4])fail("selector weight span/native uint16 triangulation bound");}
  for(uint32_t k=0;k<n;++k){const size_t o=(size_t(p)+size_t(n)*m.spec.selector+k)*20;const uint16_t dst=u16(m.arrays[3],o+12);if(dst!=65535 && dst>=m.counts[2])fail("portal destination range");for(size_t xyz=0;xyz<12;xyz+=4)if(!std::isfinite(f32(m.arrays[3],o+xyz)))fail("nonfinite portal XYZ");}
 }
 for(size_t i=0;i<m.arrays[4].size();i+=4)if(!std::isfinite(f32(m.arrays[4],i)))fail("nonfinite cluster weight");
 for(size_t i=0;i<m.arrays[5].size();i+=4)if(!std::isfinite(f32(m.arrays[5],i)))fail("nonfinite material cost");
}
static void save(const std::filesystem::path& p,const Bytes& b){std::ofstream f(p,std::ios::binary|std::ios::trunc);if(!f)fail("open output");f.write(reinterpret_cast<const char*>(b.data()),std::streamsize(b.size()));if(!f)fail("write output");}
static std::vector<Spec> load_spec(const std::filesystem::path& path){std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)fail("open spec");const auto n=f.tellg();if(n<12 || n>524)fail("spec size");Bytes b(static_cast<size_t>(n));f.seekg(0);f.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size()));if(!f || memcmp(b.data(),"BF2CLSS1",8))fail("spec magic");const uint32_t count=u32(b,8);if(!count || count>16 || b.size()!=12+size_t(count)*32)fail("spec count/length");std::vector<Spec> specs(count);memcpy(specs.data(),b.data()+12,size_t(count)*32);return specs;}
static uint64_t number(const char* s){size_t n=0;const std::string a(s);if(a.empty() || a[0]=='-')fail("integer invalid");const uint64_t v=std::stoull(a,&n,10);if(n!=a.size())fail("integer invalid");return v;}
static int snapshot(int argc,char** argv){
 if(argc!=6)fail("usage: --snapshot PID creationTicks spec.bin outdir");const uint64_t pid=number(argv[2]),wanted=number(argv[3]);if(!pid || pid>0xffffffffu || pid==GetCurrentProcessId())fail("target PID invalid");const auto specs=load_spec(argv[4]);const std::filesystem::path out(argv[5]);if(std::filesystem::exists(out/"SNAPSHOT.json"))fail("snapshot output exists");
 Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,DWORD(pid)));if(!process.h)fail(error("OpenProcess"));if(ticks(process.h)!=wanted)fail("creation ticks mismatch");if(WaitForSingleObject(process.h,0)!=WAIT_TIMEOUT)fail("target exited");
 std::vector<Map> maps;maps.reserve(specs.size());size_t total=0,threads=0;LARGE_INTEGER freq{},start{},stop{};QueryPerformanceFrequency(&freq);
 {QueryPerformanceCounter(&start);Frozen frozen{DWORD(pid)};threads=frozen.held.size();if(ticks(process.h)!=wanted)fail("creation ticks changed");for(const auto& s:specs)maps.push_back(capture(process.h,s,total));if(!frozen.restore())fail("THREAD_RESTORE_UNCONFIRMED; final retry follows");QueryPerformanceCounter(&stop);}
 for(const auto& m:maps)validate(m);std::filesystem::create_directories(out);std::ostringstream j;j<<"{\"schema\":\"BF2CLUSTER_OWNED_V1\",\"pid\":"<<pid<<",\"creation_ticks\":"<<wanted<<",\"threads_resumed\":true,\"suspended_threads\":"<<threads<<",\"freeze_ms\":"<<(double(stop.QuadPart-start.QuadPart)*1000.0/double(freq.QuadPart))<<",\"owned_bytes\":"<<total<<",\"maps\":[";
 for(size_t i=0;i<maps.size();++i){const auto& m=maps[i];if(i)j<<',';j<<"{\"spec_index\":"<<i<<",\"tree\":"<<m.spec.tree<<",\"graph\":"<<m.spec.graph<<",\"selector\":"<<m.spec.selector<<",\"cost_object\":"<<m.spec.cost<<",\"counts\":{";
  for(size_t k=0;k<6;++k){if(k)j<<',';j<<'"'<<KEYS[k]<<"\":"<<m.counts[k];}j<<"},\"pointers\":{";
  for(size_t k=0;k<6;++k){if(k)j<<',';j<<'"'<<KEYS[k]<<"\":"<<m.pointers[k];}j<<"},\"files\":{";
  for(size_t k=0;k<6;++k){const std::string file="map"+std::to_string(i)+"_"+KEYS[k]+".bin";save(out/file,m.arrays[k]);if(k)j<<',';j<<'"'<<KEYS[k]<<"\":\""<<file<<'"';}j<<"}}";
 }j<<"]}";const auto js=j.str();save(out/"SNAPSHOT.json",Bytes(js.begin(),js.end()));std::cout<<"snapshot maps="<<maps.size()<<" bytes="<<total<<" threads_resumed="<<threads<<std::endl;return 0;
}
static uint32_t address(const void* p){const uintptr_t n=reinterpret_cast<uintptr_t>(p);if(n>0xffffffffu)fail("fixture needs x86");return uint32_t(n);}
static void put(Bytes& b,size_t o,uint32_t v){if(o+4>b.size())fail("fixture bounds");memcpy(b.data()+o,&v,4);}
static void put16(Bytes& b,size_t o,uint16_t v){if(o+2>b.size())fail("fixture bounds");memcpy(b.data()+o,&v,2);}
static void putf(Bytes& b,size_t o,float f){uint32_t v;memcpy(&v,&f,4);put(b,o,v);}
static int fixture(){
 Bytes q(0x94),g(0x30),polys(60),ids(12),clusters(48),portals(80),weights(8),costobj(16),costptrs(8);std::array<float,2> costs{{-1,1}};
 put(q,0x68,3);put(q,0x80,address(polys.data()));
 const uint32_t counts[4]={3,3,4,2};const uint32_t ptrs[4]={address(ids.data()),address(clusters.data()),address(portals.data()),address(weights.data())};const size_t co[4]={4,12,16,40},po[4]={0,8,20,44};for(size_t i=0;i<4;++i){put(g,co[i],counts[i]);put(g,po[i],ptrs[i]);}
 const uint16_t first[3]={0,1,3},degree[3]={1,2,1},dst[4]={1,0,2,1};const uint32_t poly[4]={0,0,1,1};
 for(size_t i=0;i<3;++i){put(ids,i*4,uint32_t(i));put(clusters,i*16,uint32_t(i));put(clusters,i*16+4,1);put16(clusters,i*16+8,first[i]);put16(clusters,i*16+10,degree[i]);put16(clusters,i*16+12,1);clusters[i*16+14]=1;polys[i*20+1]=1;put16(polys,i*20+2,uint16_t(i));}
 for(size_t i=0;i<4;++i){putf(portals,i*20,i<2?1.0f:2.0f);put16(portals,i*20+12,dst[i]);put(portals,i*20+16,poly[i]);}putf(weights,0,0);putf(weights,4,1);
 for(size_t i=0;i<2;++i)put(costptrs,i*4,address(&costs[i]));put(costobj,4,address(costptrs.data()));put(costobj,8,address(costptrs.data())+8);put(costobj,12,address(costptrs.data())+8);
 std::atomic<bool> done{false};std::atomic<uint64_t> heartbeat{0};std::thread worker([&]{while(!done.load()){++heartbeat;Sleep(1);}});
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks(GetCurrentProcess())<<",\"tree\":"<<address(q.data())<<",\"graph\":"<<address(g.data())<<",\"selector\":0,\"cluster_count\":3,\"cluster_ptr\":"<<address(clusters.data())<<",\"portal_count\":4,\"portal_ptr\":"<<address(portals.data())<<",\"cost_object\":"<<address(costobj.data())<<"}"<<std::endl;
 std::string line;while(std::getline(std::cin,line) && line!="quit"){if(line=="bad_count")put(g,0xc,0xffffffffu);else if(line=="good_count")put(g,0xc,3);else if(line=="bad_destination")put16(portals,12,99);else if(line=="good_destination")put16(portals,12,1);else if(line=="bad_weight")put(weights,0,0x7fc00000);else if(line=="good_weight")putf(weights,0,0);putf(weights,4,1);std::cout<<"{\"heartbeat\":"<<heartbeat.load()<<"}"<<std::endl;}
 done=true;worker.join();return 0;
}
int main(int argc,char** argv){try{if(argc==2 && std::string(argv[1])=="--fixture")return fixture();if(argc>1 && std::string(argv[1])=="--snapshot")return snapshot(argc,argv);fail("expected --fixture or --snapshot");}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
