#define WIN32_LEAN_AND_MEAN
#ifndef BF2OE_MAILBOX_ALLOC_SIZE
#define BF2OE_MAILBOX_ALLOC_SIZE 0x490000
#endif
#ifndef BF2OE_MAILBOX_SLOT_STRIDE
#define BF2OE_MAILBOX_SLOT_STRIDE 0x10000
#endif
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
#include <memory>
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
// Independent process-object guards. They do not detect an alive but hung host.
struct HostGuard {
 Handle process;DWORD pid;uint64_t ticks;std::string role;
 HostGuard(DWORD p,uint64_t expected,const char* name,DWORD target):process(OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,p)),pid(p),ticks(expected),role(name){
  if(!p||p==GetCurrentProcessId()||p==target)throw std::runtime_error("invalid watched host PID");
  if(!process.h)fail("OpenProcess watched "+role);
  if(creation(process.h)!=expected)throw std::runtime_error("watched "+role+" process creation identity mismatch");
  if(!alive())throw std::runtime_error("watched "+role+" has already exited");
 }
 bool alive()const{const DWORD result=WaitForSingleObject(process.h,0);if(result==WAIT_FAILED)fail("WaitForSingleObject watched "+role);if(result!=WAIT_OBJECT_0&&result!=WAIT_TIMEOUT)throw std::runtime_error("unexpected watched process wait result");return result==WAIT_TIMEOUT;}
};
#include "product-binding/product_parent_adapter.hpp"
#include "bridge_transport.hpp"
#include "session_mode.hpp"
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
static std::string freezeFailure(const char* operation,const char* stage,DWORD tid,DWORD owner,DWORD pid,uint64_t ticks,DWORD error,const char* state,DWORD waitError=0){
 std::ostringstream s;s<<operation<<" failed (stage="<<stage<<", thread_id="<<tid<<", thread_owner_pid="<<owner<<", target_pid="<<pid<<", target_creation_ticks="<<ticks<<", requested_access=THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION|SYNCHRONIZE, thread_state="<<state<<", win32="<<error;
 if(waitError)s<<", wait_win32="<<waitError;s<<")";return s.str();
}
#ifdef BF2OE_TEST_HOOKS
static bool testSuspendDenied(const char* stage,DWORD tid,HANDLE thread){
 static bool used=false;static unsigned attempts=0;
 if(used)return false;
 char value[32]{};const DWORD count=GetEnvironmentVariableA("BF2OE_TEST_FAIL_SUSPEND_STAGE",value,static_cast<DWORD>(sizeof(value)));
 if(!count||count>=sizeof(value)||std::string(value)!=stage)return false;
 char target[32]{};const DWORD targetCount=GetEnvironmentVariableA("BF2OE_TEST_FAIL_SUSPEND_TID",target,static_cast<DWORD>(sizeof(target)));
 if(targetCount){
  if(targetCount>=sizeof(target)||std::stoul(target)!=tid)return false;
  char eventName[256]{};const DWORD eventCount=GetEnvironmentVariableA("BF2OE_TEST_EXIT_THREAD_EVENT",eventName,static_cast<DWORD>(sizeof(eventName)));
  if(!eventCount||eventCount>=sizeof(eventName))throw std::runtime_error("test exit-thread event missing");
  Handle signal(OpenEventA(EVENT_MODIFY_STATE,FALSE,eventName));if(!signal.h)fail("test exit-thread event open");
  if(!SetEvent(signal.h))fail("test exit-thread event signal");
  const DWORD waited=WaitForSingleObject(thread,5000);
  if(waited!=WAIT_OBJECT_0){const DWORD error=waited==WAIT_FAILED?GetLastError():ERROR_TIMEOUT;used=true;SetLastError(error);return true;}
  used=true;SetLastError(ERROR_ACCESS_DENIED);return true;
 }
 char afterText[32]{};const DWORD afterCount=GetEnvironmentVariableA("BF2OE_TEST_FAIL_SUSPEND_AFTER",afterText,static_cast<DWORD>(sizeof(afterText)));
 unsigned after=0;if(afterCount){if(afterCount>=sizeof(afterText))throw std::runtime_error("test suspend-after value too long");after=static_cast<unsigned>(std::stoul(afterText));}
 if(attempts++<after)return false;used=true;SetLastError(ERROR_ACCESS_DENIED);return true;
}
static void testJointActivationBarrier(){
 char readyName[256]{},resumeName[256]{};
 const DWORD readyCount=GetEnvironmentVariableA("BF2OE_TEST_JOINT_ACTIVATION_READY",readyName,static_cast<DWORD>(sizeof(readyName)));
 if(!readyCount)return;
 const DWORD resumeCount=GetEnvironmentVariableA("BF2OE_TEST_JOINT_ACTIVATION_RESUME",resumeName,static_cast<DWORD>(sizeof(resumeName)));
 if(readyCount>=sizeof(readyName)||!resumeCount||resumeCount>=sizeof(resumeName))throw std::runtime_error("test joint activation event name invalid");
 Handle ready(OpenEventA(EVENT_MODIFY_STATE,FALSE,readyName)),resume(OpenEventA(SYNCHRONIZE,FALSE,resumeName));
 if(!ready.h||!resume.h)fail("test joint activation event open");
 if(!SetEvent(ready.h))fail("test joint activation ready");
 if(WaitForSingleObject(resume.h,5000)!=WAIT_OBJECT_0)throw std::runtime_error("test joint activation resume timeout");
}
#endif
struct Frozen {
 std::vector<HANDLE> threads; std::vector<DWORD> ids;
 ~Frozen(){for(auto h:threads){ResumeThread(h);CloseHandle(h);}}
 void acquire(HANDLE target,DWORD pid,uint64_t ticks,const char* stage){
  if(!target||GetProcessId(target)!=pid||creation(target)!=ticks)throw std::runtime_error("target process identity mismatch before thread freeze");
  constexpr DWORD access=THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION|SYNCHRONIZE;
  for(unsigned round=0;round<8;++round){
   const DWORD processWait=WaitForSingleObject(target,0);if(processWait==WAIT_OBJECT_0)throw std::runtime_error("target process exited during thread freeze");if(processWait!=WAIT_TIMEOUT)fail("WaitForSingleObject target before thread freeze");
   bool added=false;Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0));if(snap.h==INVALID_HANDLE_VALUE)fail("thread snapshot");THREADENTRY32 t{};t.dwSize=sizeof(t);if(!Thread32First(snap.h,&t))fail("Thread32First");
   do{
    const DWORD tid=t.th32ThreadID;if(t.th32OwnerProcessID!=pid||std::find(ids.begin(),ids.end(),tid)!=ids.end())continue;
    HANDLE thread=OpenThread(access,FALSE,tid);
    if(!thread){const DWORD error=GetLastError();if(WaitForSingleObject(target,0)==WAIT_OBJECT_0)throw std::runtime_error("target process exited while opening target thread");if(error==ERROR_INVALID_PARAMETER)continue;throw std::runtime_error(freezeFailure("OpenThread",stage,tid,pid,pid,ticks,error,"no_handle"));}
    const DWORD owner=GetProcessIdOfThread(thread);
    if(!owner){const DWORD error=GetLastError();const DWORD state=WaitForSingleObject(thread,0);const DWORD waitError=state==WAIT_FAILED?GetLastError():0;if(state==WAIT_OBJECT_0){CloseHandle(thread);continue;}CloseHandle(thread);throw std::runtime_error(freezeFailure("GetProcessIdOfThread",stage,tid,0,pid,ticks,error,state==WAIT_TIMEOUT?"running":"wait_failed",waitError));}
    if(owner!=pid){CloseHandle(thread);continue;}
    DWORD previous=DWORD(-1);
#ifdef BF2OE_TEST_HOOKS
    if(testSuspendDenied(stage,tid,thread))previous=DWORD(-1);else
#endif
    previous=SuspendThread(thread);
    if(previous==DWORD(-1)){
     const DWORD error=GetLastError();const DWORD state=WaitForSingleObject(thread,0);const DWORD waitError=state==WAIT_FAILED?GetLastError():0;
     if(state==WAIT_OBJECT_0){CloseHandle(thread);continue;}
     CloseHandle(thread);throw std::runtime_error(freezeFailure("SuspendThread",stage,tid,owner,pid,ticks,error,state==WAIT_TIMEOUT?"running":"wait_failed",waitError));
    }
    threads.push_back(thread);ids.push_back(tid);added=true;
   }while(Thread32Next(snap.h,&t));
   if(GetLastError()!=ERROR_NO_MORE_FILES)fail("Thread32Next");if(!added){if(threads.empty())throw std::runtime_error("no target threads");return;}
  }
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
static void requireSessionMode(HANDLE h,DWORD pid,const bf2_session_mode::Contract& contract){
 const auto mode=read(h,sharedSession.base+bf2_product_receipt::ModeOffset,32);
 const auto settings=requireLoadedSettings(h,pid,targetTicks,sharedSession.module);
 contract.validate(mode.data(),settings.debug,sharedSession.request.session_nonce);
}
static void install(HANDLE h,DWORD pid,std::vector<Patch>&ps,const bf2_session_mode::Contract& contract){
 const auto parentProof=prepareLoadedParent(h,pid,targetTicks,sharedSession.module);requireSessionMode(h,pid,contract);
 Frozen frozen;frozen.acquire(h,pid,targetTicks,"install");FrozenLoadedParentScope frozenParent(parentProof);
 requireLoadedParent(h,pid,targetTicks,sharedSession.module);requireSessionMode(h,pid,contract);const auto ips=frozen.ips();safeWindows(ips,ps);if(inBridge(ips))throw std::runtime_error("thread in permanent bridge; retry capture");checkPermanentWindows(h,sharedSession.module);auto control=bridgeControl(h,sharedSession.module);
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
 void unlock(){
  if(held&&!ReleaseMutex(mutex.h))fail("release allocation lock");
  held=false;
 }
 ~Operation(){if(held)ReleaseMutex(mutex.h);}
};
#if defined(BF2OE_AI_BINDING_HEADER)
// Only the authenticated supervisor can close admission. The marker asks
// it to do so; the marker alone is never evidence of a stopped session.
static void signalAllocationFailure(){
 const wchar_t* key=L"BF2OE_AIL2_STOP_PATH";
 const DWORD length=GetEnvironmentVariableW(key,nullptr,0);
 if(!length||length>32768)throw std::runtime_error("missing session STOP path");
 std::wstring path(length,L'\0');
 if(GetEnvironmentVariableW(key,path.data(),length)!=length-1)throw std::runtime_error("changed session STOP path");
 Handle marker(CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
 if(marker.h==INVALID_HANDLE_VALUE&&GetLastError()!=ERROR_FILE_EXISTS)fail("request session STOP");
}
static bf2oe_owner_snapshot::Authority awaitAllocationStop(HANDLE target,
 const bf2oe_owner_snapshot::Expected& expected,uintptr_t module){
 auto authority=bf2oe_owner_snapshot::snapshot(target,expected,module,false);
 if(authority.snapshot.w[7]==4&&!authority.snapshot.w[14]){
  signalAllocationFailure();
  const ULONGLONG deadline=GetTickCount64()+10000;
  do{
   Sleep(20);
   authority=bf2oe_owner_snapshot::snapshot(target,expected,module,false);
  }while(authority.snapshot.w[7]==4&&!authority.snapshot.w[14]&&GetTickCount64()<deadline);
 }
 const auto& s=authority.snapshot;
 if(s.w[7]!=5||s.w[14]!=1||!(s.w[22]||s.w[23]))
  throw std::runtime_error("allocation failure: native STOP unconfirmed");
 return authority;
}
#endif
constexpr size_t ALLOC_SIZE=BF2OE_MAILBOX_ALLOC_SIZE,SLOTS=0x410000,MAILSIZE=BF2OE_MAILBOX_SLOT_STRIDE,SLOTCOUNT=8;
static_assert(SLOTS+MAILSIZE*SLOTCOUNT==ALLOC_SIZE,"publisher allocation geometry");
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
 if(word(h,base+bf2_product_receipt::ModeOffset)==bf2_product_receipt::ModeMagic&&word(h,base+bf2_product_receipt::ModeOffset+8)==0)throw std::runtime_error("normal harvest requires bounded shared receipt API");
 auto proof=read(h,address,MAILSIZE);uint32_t captured=0,capturedCookie=0;memcpy(&captured,proof.data(),4);memcpy(&capturedCookie,proof.data()+4,4);
 if(captured!=state||capturedCookie!=cookie||word(h,address)!=state||word(h,address+4)!=cookie)throw std::runtime_error("slot changed during harvest");
 put(h,address,0);return proof;
}
static void publisherDone(HANDLE h,uintptr_t base){allocation(h,base);const uint32_t pin=word(h,base+PIN);if(pin>1)throw std::runtime_error("publisher pin corrupt");put(h,base+PIN,0);}
static bool inAllocation(const std::vector<uintptr_t>&ips,uintptr_t base){for(auto ip:ips)if(ip>=base&&ip<base+ALLOC_SIZE)return true;return false;}
static void dump(HANDLE h,uintptr_t base,const std::filesystem::path&out,uint32_t&counter){
 counter=word(h,base+16);
 if(word(h,base+bf2_product_receipt::ModeOffset)==bf2_product_receipt::ModeMagic&&word(h,base+bf2_product_receipt::ModeOffset+8)==0){
  if(word(h,base+0x60)==0){const auto capacity=uint32_t(32768);auto events=read(h,base+0x10000,size_t((std::min)(counter,capacity))*64);if(counter>capacity){const size_t split=size_t(counter%capacity)*64;std::rotate(events.begin(),events.begin()+split,events.end());}save(out/"events.bin",events);}
  save(out/"header.bin",read(h,base,0x100));Bytes receipts(SLOTCOUNT*bf2_product_receipt::Size);
  for(uint32_t slot=0;slot<SLOTCOUNT;++slot){const auto address=slotAddress(base,slot);const auto cookie=word(h,address+4);
   const bool ok=bf2_product_receipt::collect(receipts.data()+slot*bf2_product_receipt::Size,PUBLISHER_VARIANT,slot,cookie,sharedSession.request.session_nonce,
    [&](void*to,uint32_t offset,uint32_t size){read(h,address+offset,to,size);return true;});
   if(!ok)throw std::runtime_error("compact final receipt collection failed");
  }save(out/"RECEIPTS.bin",receipts);return;
 }
 const uint32_t capacity=32768;auto events=read(h,base+0x10000,size_t((std::min)(counter,capacity))*64);
 if(counter>capacity){const size_t split=size_t(counter%capacity)*64;std::rotate(events.begin(),events.begin()+split,events.end());}
 save(out/"events.bin",events);save(out/"header.bin",read(h,base,0x100));save(out/"paths.bin",read(h,base+0x210000,0x200000));save(out/"SLOTS.bin",read(h,base+SLOTS,MAILSIZE*SLOTCOUNT));if constexpr(PUBLISHER_VARIANT==30)save(out/"GENERATIONS.bin",read(h,base+0xB000,512*32));
}
static void stop(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,const std::filesystem::path&out){
 Operation op(pid,ticks,base);allocation(h,base);Frozen frozen;frozen.acquire(h,pid,ticks,"stop");
 put(h,base+12,0);put(h,base+STOP,1);put(h,base+LOGGER_QUIESCENT,0);std::ofstream f(out/"STOP_REQUESTED.json");f<<"{\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"allocation_base\":"<<base<<",\"stop_requested\":true,\"publisher_pin\":"<<word(h,base+PIN)<<",\"any_adopted\":"<<(anyAdopted(h,base)?"true":"false")<<"}\n";f.flush();if(!f)throw std::runtime_error("stop record write failed");
}
static bool retire(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,std::vector<Patch>&ps,const std::filesystem::path&out,bool&restored,bool&freed,uint32_t&counter,std::string&error){
 const auto begin=std::chrono::steady_clock::now();
 for(;;){
  Operation op(pid,ticks,base);allocation(h,base);bool detached=false;
  {Frozen frozen;frozen.acquire(h,pid,ticks,"retire");auto ips=frozen.ips();const uint32_t pin=word(h,base+PIN);const bool adopted=anyAdopted(h,base),outside=!inAllocation(ips,base)&&!inBridge(ips);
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
  if(argc!=6||number(argv[4])!=ALLOC_SIZE)throw std::runtime_error("allocate size/module mismatch");const uintptr_t module=static_cast<uintptr_t>(number(argv[5]));Operation operation(pid,ticks,0);checkPermanentWindows(h.h,module);auto control=bridgeControl(h.h,module);const bool local=PUBLISHER_VARIANT==26;
  if((local?control.local_base:control.cluster_base)||(local?control.active_local:control.active_cluster)||!laneInactive(control))throw std::runtime_error("lane already reserved, active or dispatch is not inactive");
  bool createInvoked=false;
  try{createShared(h.h,pid,ticks,module,&createInvoked);}
  catch(const std::exception& original){
#if defined(BF2OE_AI_BINDING_HEADER)
   // Never wait for STOP while holding the cross-lane operation mutex.
   // A failed/unknown cold call or any existing reservation stays unresolved.
   if(!createInvoked&&!sharedSession.view){
    try{
     const auto expected=bf2oe_owner_snapshot::expected(pid,ticks,local?0u:1u);
     operation.unlock();
     const auto stopped=awaitAllocationStop(h.h,expected,module);
     Operation recheck(pid,ticks,0);
     const auto authority=bf2oe_owner_snapshot::snapshot(h.h,expected,module,false);
     const auto current=bridgeControl(h.h,module);
     checkPermanentWindows(h.h,module);
     if(authority.snapshot.w[7]!=5||authority.snapshot.w[14]!=1||
        authority.snapshot.w[22]!=stopped.snapshot.w[22]||authority.snapshot.w[23]!=stopped.snapshot.w[23]||
        (local?current.local_base:current.cluster_base)||(local?current.active_local:current.active_cluster)||!laneInactive(current))
      throw std::runtime_error("cancelled allocation still has admission or lane references");
     std::ostringstream receipt;
     receipt<<"{\"scope\":\"NATIVE_AIDLL_ALLOCATION_CANCELLED\",\"schemaVersion\":1,\"state\":\"stopped_before_create\",\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks
      <<",\"module_base\":"<<module<<",\"allocation_base\":0,\"variant\":"<<PUBLISHER_VARIANT<<",\"lane\":"<<(local?1:2)
      <<",\"owner_pid\":"<<expected.ownerPid<<",\"owner_creation_ticks\":"<<expected.ownerCreation<<",\"session\":[";
     for(unsigned i=0;i<4;++i){if(i)receipt<<',';receipt<<expected.session[i];}
     receipt<<"],\"lease\":[";for(unsigned i=0;i<2;++i){if(i)receipt<<',';receipt<<expected.lease[i];}
     receipt<<"],\"stop_request\":["<<authority.snapshot.w[22]<<','<<authority.snapshot.w[23]<<"],\"phase\":"<<authority.snapshot.w[7]
      <<",\"stopping\":true,\"create_mapping_invoked\":false,\"reservation_write_attempted\":false,\"allocation_created\":false,\"static_dispatch_inactive\":true,\"future_allocation_blocked\":true,\"error\":\""<<escaped(original.what())<<"\"}\n";
     std::cout<<receipt.str();return 0;
    }catch(const std::exception& proof){std::cerr<<"unallocated cancellation proof unavailable: "<<proof.what()<<'\n';}
   }
#endif
   throw;
  }
  const auto base=sharedSession.base;
  bool reservationAttempted=false;
  try{
   const auto parentProof=prepareLoadedParent(h.h,pid,ticks,module);
   Frozen frozen;frozen.acquire(h.h,pid,ticks,"allocate");FrozenLoadedParentScope frozenParent(parentProof);if(inBridge(frozen.ips()))throw std::runtime_error("thread in permanent bridge; retry allocation");control=bridgeControl(h.h,module);if((local?control.local_base:control.cluster_base)||(local?control.active_local:control.active_cluster)||!laneInactive(control))throw std::runtime_error("lane reservation changed");control.enhancement_enabled=requireLoadedParent(h.h,pid,ticks,module);if(local)control.local_base=static_cast<uint32_t>(base);else control.cluster_base=static_cast<uint32_t>(base);reservationAttempted=true;storeControl(h.h,control);const auto actual=bridgeControl(h.h,module);if(memcmp(&actual,&control,sizeof(control)))throw std::runtime_error("bridge reservation readback mismatch");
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
  {Frozen frozen;frozen.acquire(h.h,pid,ticks,"free");const auto ips=frozen.ips();const uint32_t installed=word(h.h,base+INSTALL);const auto control=bridgeControl(h.h,sharedSession.module);const bool local=PUBLISHER_VARIANT==26;
   if(word(h.h,base+28)==1||installed==2||word(h.h,base+PIN)!=0||anyAdopted(h.h,base)||inAllocation(ips,base)||inBridge(ips)||(installed!=0&&word(h.h,base+LOGGER_QUIESCENT)!=1)||(local?control.active_local:control.active_cluster))throw std::runtime_error("shared mapping still installed/pinned/adopted/executing or logger quiescence missing; use recovery");
   std::vector<Patch> empty;std::string error;if(!restore(h.h,ips,empty,error))throw std::runtime_error(error);
  }
  closeShared(h.h);std::cout<<"{\"freed\":true,\"static_dispatch_inactive\":true,\"mapping_unmapped\":true,\"remote_io\":"<<ioJson(nativeIo)<<",\"shared_io\":"<<sharedJson(sharedIo)<<"}\n";return 0;
 }
 const bool recovering=command=="--recover",resident=command=="--capture-resident";
 if((recovering&&argc!=11)||(resident&&argc!=16)||(!recovering&&!resident&&(command!="--capture"||argc!=13)))throw std::runtime_error("capture/resident/recover argument count");
 std::unique_ptr<HostGuard> supervisor,publisher;
 if(resident){supervisor=std::make_unique<HostGuard>(number32(argv[12]),number(argv[13]),"supervisor",pid);publisher=std::make_unique<HostGuard>(number32(argv[14]),number(argv[15]),"publisher",pid);}
 auto watchedStop=[&](){if(supervisor&&!supervisor->alive())return std::string("supervisor_exited");if(publisher&&!publisher->alive())return std::string("publisher_exited");return std::string();};
 const uintptr_t module=static_cast<uintptr_t>(number(argv[4])),base=static_cast<uintptr_t>(number(argv[5])),entry=static_cast<uintptr_t>(number(argv[6]));const Bytes original=hex(argv[8]);auto ps=patches(module,base,entry,argv[7],original,argv[9],recovering);
 const std::filesystem::path out(argv[recovering?10:11]);std::filesystem::create_directories(out);
 bool restored=false,freed=false,exited=false,installationAttempted=false,installationConfirmed=false,cancelledBeforeStart=false;std::string error,cleanupError,stopReason=recovering?"recovery":"";uint32_t counter=0;double seconds=0;auto begin=std::chrono::steady_clock::now();
 if(!recovering){
  if(!resident){seconds=std::stod(argv[12]);if(!(seconds>0&&seconds<=120))throw std::runtime_error("seconds outside (0,120]");}Bytes payload=filebytes(argv[10]);if(payload.size()!=ALLOC_SIZE)throw std::runtime_error("lane payload size differs from selected ABI");
  auto value=[&](size_t offset){uint32_t x;memcpy(&x,payload.data()+offset,4);return x;};
  if(memcmp(payload.data(),"BF2HSP01",8)||value(8)!=1||value(12)!=0||value(20)!=32768||value(24)!=64||value(28)!=0||value(32)!=PUBLISHER_VARIANT||value(STOP)!=0)throw std::runtime_error("lane payload header mismatch");
  const auto settings=requireLoadedSettings(h.h,pid,ticks,module);
  const bf2_session_mode::Contract modeContract{resident};
  allocation(h.h,base,false);modeContract.seal(payload.data()+bf2_product_receipt::ModeOffset,settings.debug,sharedSession.request.session_nonce);
  uint32_t one=1,zero=0;memcpy(payload.data()+PIN,&one,4);memcpy(payload.data()+INSTALL,&zero,4);memcpy(payload.data()+LOGGER_QUIESCENT,&zero,4);
  {std::ofstream rec(out/"recovery.json");rec<<"{\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"module_base\":"<<module<<",\"allocation_base\":"<<base<<",\"entry_address\":"<<ps[0].addr<<",\"exit_address\":"<<ps[1].addr<<",\"entry_original_hex\":\""<<hexstr(ps[0].original)<<"\",\"exit_original_hex\":\""<<hexstr(ps[1].original)<<"\",\"entry_patch_hex\":\""<<hexstr(ps[0].patched)<<"\",\"exit_patch_hex\":\""<<hexstr(ps[1].patched)<<"\",\"patches\":[";for(size_t i=0;i<ps.size();++i){if(i)rec<<',';rec<<"{\"address\":"<<ps[i].addr<<",\"original_hex\":\""<<hexstr(ps[i].original)<<"\",\"patch_hex\":\""<<hexstr(ps[i].patched)<<"\"}";}rec<<"]}\n";rec.flush();if(!rec)throw std::runtime_error("recovery record write failed");}
  try{
   {Operation op(pid,ticks,base);allocation(h.h,base,false);write(h.h,base,payload.data(),payload.size());if(!FlushInstructionCache(h.h,reinterpret_cast<void*>(base),payload.size()))fail("payload cache flush");put(h.h,base+28,1);installationAttempted=true;install(h.h,pid,ps,modeContract);installationConfirmed=true;put(h.h,base+INSTALL,2);if(word(h.h,base+0x58)!=1)put(h.h,base+12,1);}
   if(word(h.h,base+0x58)==1){
    {std::ofstream f(out/"JOINT_ARMED.json");f<<"{\"armed\":true}\n";}
    const auto armBegin=std::chrono::steady_clock::now();uint64_t target=0;LARGE_INTEGER now{},freq{};QueryPerformanceFrequency(&freq);
    for(;;){const auto cause=watchedStop();if(!cause.empty()){stopReason=cause;throw std::runtime_error(cause+" before joint start");}if(WaitForSingleObject(h.h,0)==WAIT_OBJECT_0){stopReason="target_exited";throw std::runtime_error("target process exited before joint start");}if(word(h.h,base+0x54)){stopReason="explicit_stop";cancelledBeforeStart=true;break;}if(word(h.h,base+0x5C)==1){read(h.h,base+0xE0,&target,8);QueryPerformanceCounter(&now);if(uint64_t(now.QuadPart)>=target)break;}
     if(std::chrono::duration<double>(std::chrono::steady_clock::now()-armBegin).count()>30)throw std::runtime_error("joint start barrier timeout");Sleep(1);}
    if(!cancelledBeforeStart){
#ifdef BF2OE_TEST_HOOKS
     testJointActivationBarrier();
#endif
     Operation op(pid,ticks,base);
     const auto cause=watchedStop();if(!cause.empty()){stopReason=cause;throw std::runtime_error(cause+" before joint start");}
     if(WaitForSingleObject(h.h,0)==WAIT_OBJECT_0){stopReason="target_exited";throw std::runtime_error("target process exited before joint start");}
     // --request-stop uses the same Operation mutex: a STOP committed before
     // activation must cancel, including after the start deadline was seen.
     if(word(h.h,base+0x54)){stopReason="explicit_stop";cancelledBeforeStart=true;}
     else{put(h.h,base+12,1);QueryPerformanceCounter(&now);begin=std::chrono::steady_clock::now();
      std::ofstream f(out/"JOINT_START.json");f<<"{\"qpc\":"<<now.QuadPart<<",\"target\":"<<target<<",\"frequency\":"<<freq.QuadPart<<"}\n";}
    }
   }
   if(!cancelledBeforeStart){
    for(;;){if(WaitForSingleObject(h.h,10)==WAIT_OBJECT_0){exited=true;stopReason="target_exited";break;}counter=word(h.h,base+16);if(word(h.h,base+0x54)!=0){stopReason="explicit_stop";break;}const auto cause=watchedStop();if(!cause.empty()){stopReason=cause;error=cause;break;}if(!resident&&std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()>=seconds){stopReason="duration_elapsed";break;}}
    {LARGE_INTEGER now{};QueryPerformanceCounter(&now);std::ofstream f(out/"JOINT_END.json");f<<"{\"qpc\":"<<now.QuadPart<<"}\n";}
   }
  }catch(const std::exception&e){error=e.what();}
 }
 if(!exited&&WaitForSingleObject(h.h,0)!=WAIT_OBJECT_0){
  try{stop(h.h,pid,ticks,base,out);retire(h.h,pid,ticks,base,ps,out,restored,freed,counter,cleanupError);}
  catch(const std::exception&e){cleanupError=e.what();try{Operation op(pid,ticks,base);allocation(h.h,base);Frozen frozen;frozen.acquire(h.h,pid,ticks,"diagnostic-dump");dump(h.h,base,out,counter);}catch(...){}}
 }else exited=true;
 const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count();
 const std::string status=exited?"process_exited":freed?"restored_and_freed":restored?"restored_allocation_retained":"HOOKS_AND_ALLOCATION_RETAINED";
 const std::string installationState=exited?"target_exited":freed?"retired":!installationAttempted?"not_installed":installationConfirmed?"installed_cleanup_failed":"partial_install_unverified";
 // recovery.json is the patch description; case-only names collide on Windows.
 std::ofstream result(out/(recovering?"RECOVERY_RESULT.json":"CAPTURE.json"));
 result<<"{\"capture_mode\":\""<<(resident?"RESIDENT_SHARED_BRIDGE_CONSUMER_PINNED":"TIMED_SHARED_BRIDGE_CONSUMER_PINNED")
  <<"\",\"resident\":"<<(resident?"true":"false")<<",\"cancelled_before_start\":"<<(cancelledBeforeStart?"true":"false")<<",\"stop_reason\":\""<<escaped(stopReason)
  <<"\",\"supervisor_pid\":"<<(supervisor?supervisor->pid:0)<<",\"supervisor_creation_ticks\":"<<(supervisor?supervisor->ticks:0)
  <<",\"publisher_pid\":"<<(publisher?publisher->pid:0)<<",\"publisher_creation_ticks\":"<<(publisher?publisher->ticks:0)
  <<",\"requested_seconds\":"<<seconds<<",\"scope\":\"NATIVE_AIDLL_SHARED_PATH_CONSUMER\",\"pid\":"<<pid
  <<",\"creation_ticks\":"<<ticks<<",\"allocation_base\":"<<base<<",\"installation_state\":\""<<installationState
  <<"\",\"target_exited_confirmed\":"<<(exited?"true":"false")<<",\"install_attempted\":"<<(installationAttempted?"true":"false")
  <<",\"install_confirmed\":"<<(installationConfirmed?"true":"false")<<",\"counter\":"<<counter
  <<",\"captured\":"<<(std::min)(counter,uint32_t(32768))<<",\"capacity\":32768,\"overwritten_slots\":"<<(counter>32768?counter-32768:0)
  <<",\"elapsed_seconds\":"<<elapsed<<",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")
  <<",\"static_dispatch_inactive\":"<<(restored?"true":"false")<<",\"mapping_unmapped\":"<<(freed?"true":"false")
  <<",\"remote_io\":"<<ioJson(nativeIo)<<",\"shared_io\":"<<sharedJson(sharedIo)
  <<",\"cleanup_status\":\""<<status<<"\",\"error\":\""<<escaped(error)<<"\",\"cleanup_error\":\""<<escaped(cleanupError)<<"\"}\n";
 result.close();std::cout<<"{\"cleanup_status\":\""<<status<<"\",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")<<"}\n";
 return (!error.empty()||!cleanupError.empty()||(!freed&&!exited))?2:0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
