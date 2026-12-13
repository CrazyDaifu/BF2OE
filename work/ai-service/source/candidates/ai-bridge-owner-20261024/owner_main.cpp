#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <iostream>
#include <fstream>
#include <vector>
#include <string>
#include <stdexcept>
#include <filesystem>
#include <chrono>
#include <algorithm>
#include <fcntl.h>
#include <io.h>
using Bytes=std::vector<unsigned char>;
#include "publisher_wire.hpp"
#include "packet_codec.hpp"
#include "coalesced_io.hpp"
constexpr uint32_t PUBLISHER_VARIANT=PUBLISHER_VARIANT_VALUE;
static void fail(const std::string& s){throw std::runtime_error(s+" (win32="+std::to_string(GetLastError())+")");}
struct Handle { HANDLE h=nullptr; explicit Handle(HANDLE x=nullptr):h(x){} ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} Handle(const Handle&)=delete; Handle&operator=(const Handle&)=delete; };
static uint64_t number(const char*s){return std::stoull(s,nullptr,0);}
static uint32_t number32(const char*s){const auto v=number(s);if(v>UINT32_MAX)throw std::runtime_error("argument exceeds uint32");return static_cast<uint32_t>(v);}
static uint64_t creation(HANDLE h){FILETIME a,b,c,d;if(!GetProcessTimes(h,&a,&b,&c,&d))fail("GetProcessTimes");return (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;}
static HANDLE open(DWORD pid,uint64_t expected){HANDLE h=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE|SYNCHRONIZE,FALSE,pid);if(!h)fail("OpenProcess");if(creation(h)!=expected){CloseHandle(h);throw std::runtime_error("process creation identity mismatch");}return h;}
#include "bridge_transport.hpp"
static Bytes hex(const char*s){std::string v(s);if(v.size()%2||v.size()<10||v.size()>64)throw std::runtime_error("hook bytes length invalid");Bytes b;for(size_t i=0;i<v.size();i+=2){size_t used=0;auto x=std::stoul(v.substr(i,2),&used,16);if(used!=2||x>255)throw std::runtime_error("bad hex");b.push_back(static_cast<unsigned char>(x));}return b;}
static std::string hexstr(const Bytes&b){const char*s="0123456789abcdef";std::string v;for(auto x:b){v+=s[x>>4];v+=s[x&15];}return v;}
struct Patch{uintptr_t addr;Bytes original,patched;bool touched=false;};
static std::vector<std::string> split(const char*s){std::vector<std::string> result;std::string value(s);size_t begin=0;for(;;){auto end=value.find(',',begin);auto item=value.substr(begin,end==std::string::npos?end:end-begin);if(item.empty())throw std::runtime_error("empty exit hook item");result.push_back(item);if(end==std::string::npos)break;begin=end+1;}return result;}
static std::vector<Patch> patches(uintptr_t module,uintptr_t base,uintptr_t entry,const char* exits,const Bytes&a,const char* exitBytes,bool touched){
 (void)base;auto rvas=split(exits),originals=split(exitBytes);if(rvas.size()!=originals.size()||rvas.size()>8)throw std::runtime_error("exit hook count mismatch or exceeds eight");
 std::vector<Patch> result;
 auto add=[&](uintptr_t rva,const Bytes& original){
  size_t index=0;for(const auto& range:bf2_bridge::HookRanges){
   if(range.rva==rva){if(range.lane!=(PUBLISHER_VARIANT==26?1u:2u)||range.kind!=result.size()+1||range.size!=original.size()||original!=Bytes(bf2_bridge::OriginalBytes[index],bf2_bridge::OriginalBytes[index]+range.size))throw std::runtime_error("payload hook identity/lane/order mismatch");result.push_back({module+rva,original,Bytes(bf2_bridge::PatchedBytes[index],bf2_bridge::PatchedBytes[index]+range.size),touched});return;}++index;
  }throw std::runtime_error("payload hook outside native bridge ABI");
 };
 add(entry,a);for(size_t i=0;i<rvas.size();++i)add(static_cast<uintptr_t>(number(rvas[i].c_str())),hex(originals[i].c_str()));
 if(result.size()!=(PUBLISHER_VARIANT==26?9u:8u))throw std::runtime_error("lane does not provide all dispatch windows");return result;
}
struct Frozen {
 std::vector<HANDLE> threads; std::vector<DWORD> ids;
 ~Frozen(){for(auto h:threads){ResumeThread(h);CloseHandle(h);}}
 void acquire(DWORD pid){
  for(unsigned round=0;round<8;++round){bool added=false;Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));if(snap.h==INVALID_HANDLE_VALUE)fail("thread snapshot");THREADENTRY32 t{};t.dwSize=sizeof(t);if(!Thread32First(snap.h,&t))fail("Thread32First");do{if(t.th32OwnerProcessID!=pid||std::find(ids.begin(),ids.end(),t.th32ThreadID)!=ids.end())continue;HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,t.th32ThreadID);if(!h)fail("OpenThread");if(SuspendThread(h)==DWORD(-1)){CloseHandle(h);fail("SuspendThread");}threads.push_back(h);ids.push_back(t.th32ThreadID);added=true;}while(Thread32Next(snap.h,&t));if(GetLastError()!=ERROR_NO_MORE_FILES)fail("Thread32Next");if(!added){if(threads.empty())throw std::runtime_error("no target threads");return;}}
  throw std::runtime_error("target thread list did not settle");
 }
 std::vector<uintptr_t> ips(){std::vector<uintptr_t> result;for(auto h:threads){CONTEXT c{};c.ContextFlags=CONTEXT_CONTROL;if(!GetThreadContext(h,&c))fail("GetThreadContext");result.push_back(c.Eip);}return result;}
};
static void safeWindows(const std::vector<uintptr_t>&ips,const std::vector<Patch>&ps){for(auto ip:ips)for(const auto&p:ps)if(ip>p.addr&&ip<p.addr+p.original.size())throw std::runtime_error("thread inside hook instruction window; retry capture");}
static bool inBridge(const std::vector<uintptr_t>&ips){
 for(auto ip:ips)for(const auto& range:bf2_bridge::HookRanges){const auto module=sharedSession.module;if((ip>=module+range.thunk_rva&&ip<module+range.thunk_rva+range.thunk_size)||(ip>=module+range.trampoline_rva&&ip<module+range.trampoline_rva+range.trampoline_size))return true;}return false;
}
static void storeControl(HANDLE h,const bf2_bridge::Control&control){rawWrite(h,sharedSession.module+bf2_bridge::DataRva,&control,sizeof(control));}
static bool laneInactive(const bf2_bridge::Control&control){size_t index=0;for(const auto&range:bf2_bridge::HookRanges){if(range.lane==(PUBLISHER_VARIANT==26?1u:2u)&&control.dispatch[index]!=control.inactive[index])return false;++index;}return true;}
static void install(HANDLE h,DWORD pid,std::vector<Patch>&ps){
 Frozen frozen;frozen.acquire(pid);const auto ips=frozen.ips();safeWindows(ips,ps);if(inBridge(ips))throw std::runtime_error("thread in permanent bridge; retry capture");checkPermanentWindows(h,sharedSession.module);auto control=bridgeControl(h,sharedSession.module);
 const bool local=PUBLISHER_VARIANT==26;const auto base=local?control.local_base:control.cluster_base;const auto active=local?control.active_local:control.active_cluster;
 if(control.enhancement_enabled!=1||base!=sharedSession.base||active)throw std::runtime_error("parent enhancement disabled or lane is not reserved/inactive");
 size_t index=0;for(const auto&range:bf2_bridge::HookRanges){if(range.lane==(local?1u:2u)&&control.dispatch[index]!=control.inactive[index])throw std::runtime_error("lane dispatch already installed");++index;}
 index=0;for(const auto&range:bf2_bridge::HookRanges){if(range.lane==(local?1u:2u))control.dispatch[index]=static_cast<uint32_t>(sharedSession.base+0x100+(range.kind-1)*0x200);++index;}
 if(local)control.active_local=1;else control.active_cluster=1;
 // The process-wide Operation mutex remains held by our caller. Target
 // threads are frozen, so all pointers become visible before they resume.
 for(auto&p:ps)p.touched=true;storeControl(h,control);auto actual=bridgeControl(h,sharedSession.module);if(memcmp(&actual,&control,sizeof(control)))throw std::runtime_error("bridge activation readback mismatch");
}
static bool restore(HANDLE h,const std::vector<uintptr_t>&ips,std::vector<Patch>&ps,std::string&error){
 try{
  safeWindows(ips,ps);if(inBridge(ips))throw std::runtime_error("thread in permanent bridge; retry detach");checkPermanentWindows(h,sharedSession.module);auto control=bridgeControl(h,sharedSession.module);const bool local=PUBLISHER_VARIANT==26;const auto base=local?control.local_base:control.cluster_base;if(base!=sharedSession.base&&base!=0)throw std::runtime_error("lane reservation belongs to another mapping");
  size_t index=0;for(const auto&range:bf2_bridge::HookRanges){if(range.lane==(local?1u:2u)){const auto expected=static_cast<uint32_t>(sharedSession.base+0x100+(range.kind-1)*0x200);if(control.dispatch[index]!=expected&&control.dispatch[index]!=control.inactive[index])throw std::runtime_error("lane dispatch differs; refuse overwrite");control.dispatch[index]=control.inactive[index];}++index;}
  if(local){control.active_local=0;control.local_base=0;}else{control.active_cluster=0;control.cluster_base=0;}if(!control.local_base&&!control.cluster_base)control.enhancement_enabled=0;
  storeControl(h,control);const auto actual=bridgeControl(h,sharedSession.module);if(memcmp(&actual,&control,sizeof(control)))throw std::runtime_error("bridge detach readback mismatch");for(auto&p:ps)p.touched=false;return true;
 }catch(const std::exception&e){error=e.what();return false;}
}

static Bytes filebytes(const std::filesystem::path&p){std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("cannot read payload");return Bytes(std::istreambuf_iterator<char>(f),{});}
static void save(const std::filesystem::path&p,const Bytes&b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));if(!f)throw std::runtime_error("cannot write output");}
static std::string escaped(const std::string&s){std::string r;for(char c:s){if(c=='\\'||c=='\"')r+='\\';if(c=='\n')r+="\\n";else r+=c;}return r;}

// Cross-host-process serialization, not a game-thread lock. It closes
// publish/check vs cleanup/free races while publisher_pin provides lifetime.
struct Operation {
 Handle mutex;bool held=false;
 Operation(DWORD pid,uint64_t ticks,uintptr_t base):mutex(CreateMutexA(nullptr,FALSE,("Local\\BF2AIJoint_"+std::to_string(pid)+"_"+std::to_string(ticks)).c_str())) {
  (void)base;
  if(!mutex.h)fail("CreateMutex");const DWORD result=WaitForSingleObject(mutex.h,5000);
  if(result!=WAIT_OBJECT_0&&result!=WAIT_ABANDONED)throw std::runtime_error("allocation operation lock timeout");held=true;
 }
 ~Operation(){if(held)ReleaseMutex(mutex.h);}
};
constexpr size_t ALLOC_SIZE=0x490000,SLOTS=0x410000,MAILSIZE=0x10000,SLOTCOUNT=8;
constexpr uintptr_t INSTALL=0x44,PIN=0x48,STOP=0x4c,LOGGER_QUIESCENT=0x50;
static uint32_t word(HANDLE h,uintptr_t a){uint32_t v;read(h,a,&v,4);return v;}
static void put(HANDLE h,uintptr_t a,uint32_t v){write(h,a,&v,4);}
static void allocation(HANDLE h,uintptr_t base,bool identify=true){
 attachShared(h,base);const auto* descriptor=reinterpret_cast<const bf2_bridge::SharedDescriptor*>(sharedSession.view);if(!descriptorMatches(*descriptor,sharedSession.request,base))throw std::runtime_error("shared allocation descriptor changed");
 if(identify){auto header=read(h,base,0x54);if(memcmp(header.data(),"BF2HSP01",8)||packet_codec::u32(header.data()+8)!=1||packet_codec::u32(header.data()+32)!=PUBLISHER_VARIANT||packet_codec::u32(header.data()+20)!=32768||packet_codec::u32(header.data()+24)!=64)throw std::runtime_error("not this lane shared allocation");}
}
static uintptr_t slotAddress(uintptr_t base,uint32_t slot){if(slot>=SLOTCOUNT)throw std::runtime_error("slot outside 0..7");return base+SLOTS+size_t(slot)*MAILSIZE;}
static bool anyAdopted(HANDLE h,uintptr_t base){for(uint32_t i=0;i<SLOTCOUNT;++i)if(word(h,slotAddress(base,i))==3)return true;return false;}
struct PublisherLease {
 Handle mutex;bool held=false;
 PublisherLease(DWORD pid,uint64_t ticks,uintptr_t base):mutex(CreateMutexA(nullptr,FALSE,("Local\\BF2AIPublisher_"+std::to_string(pid)+"_"+std::to_string(ticks)+"_"+std::to_string(base)).c_str())){
  if(!mutex.h)fail("CreateMutex publisher lease");const DWORD r=WaitForSingleObject(mutex.h,0);if(r!=WAIT_OBJECT_0&&r!=WAIT_ABANDONED)throw std::runtime_error("another publisher client owns this allocation");held=true;
 }
 ~PublisherLease(){if(held)ReleaseMutex(mutex.h);}
};
// Keep this fresh control read after allocation identity validation. Do not
// reuse the earlier allocation header or any previous operation's snapshot.
static void publishing(HANDLE h,uintptr_t base){allocation(h,base);const auto controls=read(h,base+12,STOP+4-12);auto at=[&controls](size_t offset){return packet_codec::u32(controls.data()+offset-12);};if(at(12)!=1||at(28)!=1||at(INSTALL)!=2||at(PIN)!=1||at(STOP)!=0)throw std::runtime_error("publishing is disabled/stopping or publisher lifetime is not pinned");}
static void publish(HANDLE h,uintptr_t base,uint32_t slot,uint32_t cookie,const Bytes&packet){
 publishing(h,base);if(packet.size()!=MAILSIZE)throw std::runtime_error("packet must have 0x10000 bytes");uint32_t packetCookie=0,resource=0;memcpy(&packetCookie,packet.data()+4,4);memcpy(&resource,packet.data()+8,4);
 if(!cookie||cookie!=packetCookie||!resource)throw std::runtime_error("invalid cookie/resource or packet cookie mismatch");const uintptr_t address=slotAddress(base,slot);if(word(h,address)!=0)throw std::runtime_error("slot is not empty");
 for(uint32_t i=0;i<SLOTCOUNT;++i){const auto header=read(h,slotAddress(base,i),12);const uint32_t state=packet_codec::u32(header.data());if((state==2||state==3)&&packet_codec::u32(header.data()+8)==resource)throw std::runtime_error("same resource already READY or ADOPTED");}
 put(h,address,1);write(h,address+4,packet.data()+4,packet.size()-4);put(h,address,2);
}
static Bytes recycle(HANDLE h,uintptr_t base,uint32_t slot,uint32_t cookie){
 allocation(h,base);if(word(h,base+PIN)!=1)throw std::runtime_error("publisher lifetime is not pinned");const uintptr_t address=slotAddress(base,slot);const uint32_t state=word(h,address);
 if((state!=4&&state!=5)||!cookie||word(h,address+4)!=cookie)throw std::runtime_error("slot is not retired/rejected or cookie differs");
 auto proof=read(h,address,MAILSIZE);uint32_t captured=0,capturedCookie=0;memcpy(&captured,proof.data(),4);memcpy(&capturedCookie,proof.data()+4,4);
 if(captured!=state||capturedCookie!=cookie||word(h,address)!=state||word(h,address+4)!=cookie)throw std::runtime_error("slot changed during harvest");
 put(h,address,0);return proof;
}
static void publisherDone(HANDLE h,uintptr_t base){allocation(h,base);const uint32_t pin=word(h,base+PIN);if(pin>1)throw std::runtime_error("publisher pin corrupt");put(h,base+PIN,0);}
static bool inAllocation(const std::vector<uintptr_t>&ips,uintptr_t base){for(auto ip:ips)if(ip>=base&&ip<base+ALLOC_SIZE)return true;return false;}
static void dump(HANDLE h,uintptr_t base,const std::filesystem::path&out,uint32_t&counter){
 counter=word(h,base+16);const uint32_t capacity=32768;auto events=read(h,base+0x10000,size_t((std::min)(counter,capacity))*64);
 if(counter>capacity){const size_t split=size_t(counter%capacity)*64;std::rotate(events.begin(),events.begin()+split,events.end());}
 save(out/"events.bin",events);save(out/"header.bin",read(h,base,0x100));save(out/"paths.bin",read(h,base+0x210000,0x200000));save(out/"SLOTS.bin",read(h,base+SLOTS,MAILSIZE*SLOTCOUNT));if(PUBLISHER_VARIANT==29)save(out/"GENERATIONS.bin",read(h,base+0xB000,512*32));
}
static void stop(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,const std::filesystem::path&out){
 Operation op(pid,ticks,base);allocation(h,base);Frozen frozen;frozen.acquire(pid);
 put(h,base+12,0);put(h,base+STOP,1);put(h,base+LOGGER_QUIESCENT,0);std::ofstream f(out/"STOP_REQUESTED.json");f<<"{\"stop_requested\":true,\"publisher_pin\":"<<word(h,base+PIN)<<",\"any_adopted\":"<<(anyAdopted(h,base)?"true":"false")<<"}\n";f.flush();if(!f)throw std::runtime_error("stop record write failed");
}
static bool retire(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,std::vector<Patch>&ps,const std::filesystem::path&out,bool&restored,bool&freed,uint32_t&counter,std::string&error){
 const auto begin=std::chrono::steady_clock::now();
 for(;;){
  Operation op(pid,ticks,base);allocation(h,base);bool detached=false;
  {Frozen frozen;frozen.acquire(pid);auto ips=frozen.ips();const uint32_t pin=word(h,base+PIN);const bool adopted=anyAdopted(h,base),outside=!inAllocation(ips,base)&&!inBridge(ips);
   if(outside&&word(h,base+12)==0&&word(h,base+STOP)==1&&word(h,base+LOGGER_QUIESCENT)==0){put(h,base+LOGGER_QUIESCENT,1);const auto markerCounter=word(h,base+16);std::ofstream marker(out/"LOGGER_QUIESCENT.json");marker<<"{\"logger_quiescent\":true,\"counter\":"<<markerCounter<<",\"publisher_pin\":"<<pin<<",\"any_adopted\":"<<(adopted?"true":"false")<<"}\n";marker.flush();if(!marker)throw std::runtime_error("logger quiescence record write failed");}
   if(pin==0&&!adopted&&outside&&word(h,base+LOGGER_QUIESCENT)==1){if(restore(h,ips,ps,error)){restored=true;put(h,base+28,2);put(h,base+INSTALL,4);dump(h,base,out,counter);detached=true;}}
   if(!detached&&std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()>=10){dump(h,base,out,counter);error=pin?"publisher acknowledgement missing; dispatch and mapping retained":adopted?"some slot remains adopted; release dispatch and mapping retained":"bridge/cave not quiescent or detach failed; mapping retained";return false;}
  }
  if(detached){closeShared(h);freed=true;error.clear();return true;}
  // Never create the target cold-control thread while target threads are
  // frozen. Release op as well between retries, allowing publisher DONE.
  if(!detached)Sleep(10);
 }
}
int main(int argc,char**argv){try{
 if(argc<5)throw std::runtime_error("usage: --allocate pid ticks size module | --capture pid ticks module base entry exits entryHEX exitHEX payload out seconds | --publish pid ticks base slot packet | --recycle pid ticks base slot cookie | --publisher-service pid ticks base | --publisher-done pid ticks base | --recover ...");
 const std::string command=argv[1];const DWORD pid=static_cast<DWORD>(number(argv[2]));const uint64_t ticks=number(argv[3]);targetPid=pid;targetTicks=ticks;Handle h(open(pid,ticks));
 if(command=="--allocate"){
  if(argc!=6||number(argv[4])!=ALLOC_SIZE)throw std::runtime_error("allocate requires 0x490000 and module base");const uintptr_t module=static_cast<uintptr_t>(number(argv[5]));Operation operation(pid,ticks,0);checkPermanentWindows(h.h,module);auto control=bridgeControl(h.h,module);const bool local=PUBLISHER_VARIANT==26;
  if((local?control.local_base:control.cluster_base)||(local?control.active_local:control.active_cluster)||!laneInactive(control))throw std::runtime_error("lane already reserved, active or dispatch is not inactive");
  createShared(h.h,pid,ticks,module);const auto base=sharedSession.base;
  bool reservationAttempted=false;
  try{
   Frozen frozen;frozen.acquire(pid);if(inBridge(frozen.ips()))throw std::runtime_error("thread in permanent bridge; retry allocation");control=bridgeControl(h.h,module);if((local?control.local_base:control.cluster_base)||(local?control.active_local:control.active_cluster)||!laneInactive(control))throw std::runtime_error("lane reservation changed");control.enhancement_enabled=1;if(local)control.local_base=static_cast<uint32_t>(base);else control.cluster_base=static_cast<uint32_t>(base);reservationAttempted=true;storeControl(h.h,control);const auto actual=bridgeControl(h.h,module);if(memcmp(&actual,&control,sizeof(control)))throw std::runtime_error("bridge reservation readback mismatch");
  }catch(...){
   // No dispatch/base has ever referenced our map before this point. A
   // known pre-reservation failure can close it, after Frozen has resumed
   // every target thread. Partial/unknown Control writes retain the map.
   if(!reservationAttempted){try{closeShared(h.h);}catch(const std::exception&e){std::cerr<<"unreserved mapping cleanup failed: "<<e.what()<<'\n';}}
   if(sharedSession.view){const auto&r=sharedSession.request;std::cerr<<"BRIDGE_MAPPING_RETAINED {\"allocation_base\":"<<base<<",\"module_base\":"<<module<<",\"mapping_name\":\""<<escaped(r.mapping_name)<<"\",\"mapping_nonce\":"<<r.session_nonce<<",\"lane\":"<<r.lane<<",\"variant\":"<<PUBLISHER_VARIANT<<",\"reservation_write_attempted\":"<<(reservationAttempted?"true":"false")<<"}\n";}
   throw;
  }
  const auto&r=sharedSession.request;std::cout<<"{\"scope\":\"NATIVE_AIDLL_SHARED_MAPPING\",\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<",\"allocation_base\":"<<base<<",\"allocation_size\":"<<ALLOC_SIZE<<",\"mapping_name\":\""<<escaped(r.mapping_name)<<"\",\"mapping_size\":"<<bf2_bridge::MAPPING_SIZE<<",\"mapping_offset\":"<<bf2_bridge::MAPPING_OFFSET<<",\"mapping_nonce\":"<<r.session_nonce<<",\"variant\":"<<PUBLISHER_VARIANT<<",\"lane\":"<<r.lane<<"}\n";return 0;
 }

 #include "batch_service.inc"
 if(command=="--publisher-service"||command=="--publisher-binary"){
  const bool binary=command=="--publisher-binary";
  if(argc!=5)throw std::runtime_error("publisher-service argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));PublisherLease lease(pid,ticks,base);
  {Operation operation(pid,ticks,base);allocation(h.h,base);if(word(h.h,base+PIN)!=1)throw std::runtime_error("publisher lifetime is not pinned");}
  if(_setmode(_fileno(stdin),_O_BINARY)==-1)throw std::runtime_error("binary stdin mode failed");
  if(binary&&_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("binary stdout mode failed");
  publisher_wire::send("{\"ready\":true,\"variant\":"+std::to_string(PUBLISHER_VARIANT)+",\"slots\":8}",{},binary);
  for(;;){
   uint32_t size=0;std::cin.read(reinterpret_cast<char*>(&size),4);
   if(std::cin.gcount()!=4)throw std::runtime_error("publisher EOF/truncated frame before DONE; pin retained");
   if((binary?(size<12||size>12+MAILSIZE):(size!=12&&size!=12+MAILSIZE)))throw std::runtime_error("publisher invalid frame length; pin retained");
   Bytes frame(size);if(!std::cin.read(reinterpret_cast<char*>(frame.data()),size))throw std::runtime_error("publisher truncated frame; pin retained");
   uint32_t opcode=0,slot=0,cookie=0;memcpy(&opcode,frame.data(),4);memcpy(&slot,frame.data()+4,4);memcpy(&cookie,frame.data()+8,4);
   uint32_t before=UINT32_MAX,after=UINT32_MAX;bool done=false;Bytes proof;std::string opError;
   {
    Operation operation(pid,ticks,base);
    try{
     allocation(h.h,base);if(slot<SLOTCOUNT)before=word(h.h,slotAddress(base,slot));
     if(opcode==1){if(!binary&&size!=12+MAILSIZE)throw std::runtime_error("publish frame requires packet");Bytes packet(frame.begin()+12,frame.end());packet.resize(MAILSIZE,0);publish(h.h,base,slot,cookie,packet);}
     else if(opcode==2){if(size!=12)throw std::runtime_error("harvest frame size");proof=recycle(h.h,base,slot,cookie);}
     else if(opcode==3){if(size!=12||slot||cookie)throw std::runtime_error("DONE requires zero slot/cookie");publisherDone(h.h,base);done=true;}
     else throw std::runtime_error("unknown publisher opcode");
    }catch(const std::exception&e){opError=e.what();}
    try{if(slot<SLOTCOUNT)after=word(h.h,slotAddress(base,slot));}catch(...){}
   }
   std::ostringstream response;
   response<<"{\"ok\":"<<(opError.empty()?"true":"false")<<",\"op\":"<<opcode<<",\"slot\":"<<slot<<",\"cookie\":"<<cookie<<",\"state_before\":";
   if(before==UINT32_MAX)response<<"null";else response<<before;
   response<<",\"state_after\":";if(after==UINT32_MAX)response<<"null";else response<<after;
   response<<",\"state_changed\":";if(before==UINT32_MAX||after==UINT32_MAX)response<<"null";else response<<(before!=after?"true":"false");
   if(!opError.empty())response<<",\"error\":\""<<escaped(opError)<<'"';
   if(!binary&&!proof.empty())response<<",\"proof_hex\":\""<<hexstr(proof)<<'"';
   if(done)response<<",\"publisher_done\":true";
   response<<"}";publisher_wire::send(response.str(),proof,binary);if(done)return 0;
  }
 }
 if(command=="--publish"){
  if(argc!=7)throw std::runtime_error("publish requires pid ticks base slot packet.bin");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));const uint32_t slot=number32(argv[5]);Bytes packet=filebytes(argv[6]);
  if(packet.size()!=MAILSIZE)throw std::runtime_error("mailbox packet must be 0x10000 bytes");uint32_t cookie=0;memcpy(&cookie,packet.data()+4,4);PublisherLease lease(pid,ticks,base);Operation operation(pid,ticks,base);publish(h.h,base,slot,cookie,packet);
  std::cout<<"{\"published\":true,\"slot\":"<<slot<<",\"cookie\":"<<cookie<<"}\n";return 0;
 }
 if(command=="--recycle"){
  if(argc!=7)throw std::runtime_error("recycle requires pid ticks base slot cookie");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));const uint32_t slot=number32(argv[5]),cookie=number32(argv[6]);
  PublisherLease lease(pid,ticks,base);Operation operation(pid,ticks,base);auto proof=recycle(h.h,base,slot,cookie);
  std::cout<<"{\"recycled\":true,\"slot\":"<<slot<<",\"cookie\":"<<cookie<<",\"proof_hex\":\""<<hexstr(proof)<<"\"}\n";return 0;
 }
 if(command=="--start"){
  if(argc!=6)throw std::runtime_error("start argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));Operation operation(pid,ticks,base);allocation(h.h,base);
  if(word(h.h,base+0x58)!=1||word(h.h,base+INSTALL)!=2)throw std::runtime_error("joint owner is not armed");const uint64_t target=number(argv[5]);write(h.h,base+0xE0,&target,8);put(h.h,base+0x5C,1);std::cout<<"{\"armed\":true}\n";return 0;
 }
 if(command=="--request-stop"){
  if(argc!=5)throw std::runtime_error("request-stop argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));Operation operation(pid,ticks,base);allocation(h.h,base);put(h.h,base+0x54,1);
  std::cout<<"{\"stop_requested\":true}\n";return 0;
 }
 if(command=="--publisher-done"){
  if(argc!=5)throw std::runtime_error("publisher-done argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));PublisherLease lease(pid,ticks,base);Operation operation(pid,ticks,base);publisherDone(h.h,base);
  std::cout<<"{\"publisher_done\":true}\n";return 0;
 }
 if(command=="--free"){
  if(argc!=5)throw std::runtime_error("free argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));Operation op(pid,ticks,base);allocation(h.h,base,false);
  {Frozen frozen;frozen.acquire(pid);const auto ips=frozen.ips();const uint32_t installed=word(h.h,base+INSTALL);const auto control=bridgeControl(h.h,sharedSession.module);const bool local=PUBLISHER_VARIANT==26;
   if(word(h.h,base+28)==1||installed==2||word(h.h,base+PIN)!=0||anyAdopted(h.h,base)||inAllocation(ips,base)||inBridge(ips)||(installed!=0&&word(h.h,base+LOGGER_QUIESCENT)!=1)||(local?control.active_local:control.active_cluster))throw std::runtime_error("shared mapping still installed/pinned/adopted/executing or logger quiescence missing; use recovery");
   std::vector<Patch> empty;std::string error;if(!restore(h.h,ips,empty,error))throw std::runtime_error(error);
  }
  closeShared(h.h);std::cout<<"{\"freed\":true,\"static_dispatch_inactive\":true,\"mapping_unmapped\":true,\"remote_io\":"<<ioJson(nativeIo)<<",\"shared_io\":"<<sharedJson(sharedIo)<<"}\n";return 0;
 }
 const bool recovering=command=="--recover";
 if((recovering&&argc!=11)||(!recovering&&(command!="--capture"||argc!=13)))throw std::runtime_error("capture/recover argument count");
 const uintptr_t module=static_cast<uintptr_t>(number(argv[4])),base=static_cast<uintptr_t>(number(argv[5])),entry=static_cast<uintptr_t>(number(argv[6]));const Bytes original=hex(argv[8]);auto ps=patches(module,base,entry,argv[7],original,argv[9],recovering);
 const std::filesystem::path out(argv[recovering?10:11]);std::filesystem::create_directories(out);
 bool restored=false,freed=false,exited=false;std::string error,cleanupError;uint32_t counter=0;double seconds=0;auto begin=std::chrono::steady_clock::now();
 if(!recovering){
  seconds=std::stod(argv[12]);if(!(seconds>0&&seconds<=120))throw std::runtime_error("seconds outside (0,120]");Bytes payload=filebytes(argv[10]);if(payload.size()!=ALLOC_SIZE)throw std::runtime_error("lane payload size must be 0x490000");
  auto value=[&](size_t offset){uint32_t x;memcpy(&x,payload.data()+offset,4);return x;};
  if(memcmp(payload.data(),"BF2HSP01",8)||value(8)!=1||value(12)!=0||value(20)!=32768||value(24)!=64||value(28)!=0||value(32)!=PUBLISHER_VARIANT||value(STOP)!=0)throw std::runtime_error("lane payload header mismatch");
  uint32_t one=1,zero=0;memcpy(payload.data()+PIN,&one,4);memcpy(payload.data()+INSTALL,&zero,4);memcpy(payload.data()+LOGGER_QUIESCENT,&zero,4);
  {std::ofstream rec(out/"recovery.json");rec<<"{\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<",\"allocation_base\":"<<base<<",\"entry_address\":"<<ps[0].addr<<",\"exit_address\":"<<ps[1].addr<<",\"entry_original_hex\":\""<<hexstr(ps[0].original)<<"\",\"exit_original_hex\":\""<<hexstr(ps[1].original)<<"\",\"entry_patch_hex\":\""<<hexstr(ps[0].patched)<<"\",\"exit_patch_hex\":\""<<hexstr(ps[1].patched)<<"\",\"patches\":[";for(size_t i=0;i<ps.size();++i){if(i)rec<<',';rec<<"{\"address\":"<<ps[i].addr<<",\"original_hex\":\""<<hexstr(ps[i].original)<<"\",\"patch_hex\":\""<<hexstr(ps[i].patched)<<"\"}";}rec<<"]}\n";rec.flush();if(!rec)throw std::runtime_error("recovery record write failed");}
  try{
   {Operation op(pid,ticks,base);allocation(h.h,base,false);write(h.h,base,payload.data(),payload.size());if(!FlushInstructionCache(h.h,reinterpret_cast<void*>(base),payload.size()))fail("payload cache flush");put(h.h,base+28,1);install(h.h,pid,ps);put(h.h,base+INSTALL,2);if(word(h.h,base+0x58)!=1)put(h.h,base+12,1);}
   if(word(h.h,base+0x58)==1){
    {std::ofstream f(out/"JOINT_ARMED.json");f<<"{\"armed\":true}\n";}
    const auto armBegin=std::chrono::steady_clock::now();uint64_t target=0;LARGE_INTEGER now{},freq{};QueryPerformanceFrequency(&freq);
    for(;;){if(word(h.h,base+0x54))throw std::runtime_error("joint capture cancelled before start");if(word(h.h,base+0x5C)==1){read(h.h,base+0xE0,&target,8);QueryPerformanceCounter(&now);if(uint64_t(now.QuadPart)>=target)break;}
     if(std::chrono::duration<double>(std::chrono::steady_clock::now()-armBegin).count()>30)throw std::runtime_error("joint start barrier timeout");Sleep(1);}
    {Operation op(pid,ticks,base);put(h.h,base+12,1);QueryPerformanceCounter(&now);begin=std::chrono::steady_clock::now();}
    std::ofstream f(out/"JOINT_START.json");f<<"{\"qpc\":"<<now.QuadPart<<",\"target\":"<<target<<",\"frequency\":"<<freq.QuadPart<<"}\n";
   }
   for(;;){if(WaitForSingleObject(h.h,10)==WAIT_OBJECT_0){exited=true;break;}counter=word(h.h,base+16);if(word(h.h,base+0x54)!=0)break;if(std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()>=seconds)break;}
   {LARGE_INTEGER now{};QueryPerformanceCounter(&now);std::ofstream f(out/"JOINT_END.json");f<<"{\"qpc\":"<<now.QuadPart<<"}\n";}
  }catch(const std::exception&e){error=e.what();}
 }
 if(!exited&&WaitForSingleObject(h.h,0)!=WAIT_OBJECT_0){
  try{stop(h.h,pid,ticks,base,out);retire(h.h,pid,ticks,base,ps,out,restored,freed,counter,cleanupError);}
  catch(const std::exception&e){cleanupError=e.what();try{Operation op(pid,ticks,base);allocation(h.h,base);Frozen frozen;frozen.acquire(pid);dump(h.h,base,out,counter);}catch(...){}}
 }else exited=true;
 const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
 const std::string status=exited?"process_exited":freed?"restored_and_freed":restored?"restored_allocation_retained":"HOOKS_AND_ALLOCATION_RETAINED";
 std::ofstream result(out/(recovering?"RECOVERY.json":"CAPTURE.json"));result<<"{\"capture_mode\":\"TIMED_SHARED_BRIDGE_CONSUMER_PINNED\",\"requested_seconds\":"<<seconds<<",\"scope\":\"NATIVE_AIDLL_SHARED_PATH_CONSUMER\",\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"counter\":"<<counter<<",\"captured\":"<<(std::min)(counter,uint32_t(32768))<<",\"capacity\":32768,\"overwritten_slots\":"<<(counter>32768?counter-32768:0)<<",\"elapsed_seconds\":"<<elapsed<<",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")<<",\"static_dispatch_inactive\":"<<(restored?"true":"false")<<",\"mapping_unmapped\":"<<(freed?"true":"false")<<",\"remote_io\":"<<ioJson(nativeIo)<<",\"shared_io\":"<<sharedJson(sharedIo)<<",\"cleanup_status\":\""<<status<<"\",\"error\":\""<<escaped(error)<<"\",\"cleanup_error\":\""<<escaped(cleanupError)<<"\"}\n";result.close();std::cout<<"{\"cleanup_status\":\""<<status<<"\",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")<<"}\n";
 return (!error.empty()||!cleanupError.empty()||(!freed&&!exited))?2:0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
