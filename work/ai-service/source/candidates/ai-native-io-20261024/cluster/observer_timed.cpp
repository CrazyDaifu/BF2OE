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
#include "../publisher_wire.hpp"
#include "../packet_codec.hpp"
#include "../coalesced_io.hpp"
constexpr uint32_t PUBLISHER_VARIANT=29;
static void fail(const std::string& s){throw std::runtime_error(s+" (win32="+std::to_string(GetLastError())+")");}
struct Handle { HANDLE h=nullptr; explicit Handle(HANDLE x=nullptr):h(x){} ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} Handle(const Handle&)=delete; Handle&operator=(const Handle&)=delete; };
static uint64_t number(const char*s){return std::stoull(s,nullptr,0);}
static uint32_t number32(const char*s){const auto v=number(s);if(v>UINT32_MAX)throw std::runtime_error("argument exceeds uint32");return static_cast<uint32_t>(v);}
static uint64_t creation(HANDLE h){FILETIME a,b,c,d;if(!GetProcessTimes(h,&a,&b,&c,&d))fail("GetProcessTimes");return (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;}
static HANDLE open(DWORD pid,uint64_t expected){HANDLE h=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE|SYNCHRONIZE,FALSE,pid);if(!h)fail("OpenProcess");if(creation(h)!=expected){CloseHandle(h);throw std::runtime_error("process creation identity mismatch");}return h;}
static void read(HANDLE h,uintptr_t addr,void*p,size_t n){++nativeIo.read_calls;nativeIo.read_requested_bytes+=n;SIZE_T got=0;if(!ReadProcessMemory(h,reinterpret_cast<void*>(addr),p,n,&got)||got!=n)fail("ReadProcessMemory");}
static Bytes read(HANDLE h,uintptr_t addr,size_t n){Bytes b(n);read(h,addr,b.data(),n);return b;}
static void write(HANDLE h,uintptr_t addr,const void*p,size_t n){++nativeIo.write_calls;nativeIo.write_requested_bytes+=n;SIZE_T got=0;if(!WriteProcessMemory(h,reinterpret_cast<void*>(addr),p,n,&got)||got!=n)fail("WriteProcessMemory");}
static Bytes hex(const char*s){std::string v(s);if(v.size()%2||v.size()<10||v.size()>64)throw std::runtime_error("hook bytes length invalid");Bytes b;for(size_t i=0;i<v.size();i+=2){size_t used=0;auto x=std::stoul(v.substr(i,2),&used,16);if(used!=2||x>255)throw std::runtime_error("bad hex");b.push_back(static_cast<unsigned char>(x));}return b;}
static std::string hexstr(const Bytes&b){const char*s="0123456789abcdef";std::string v;for(auto x:b){v+=s[x>>4];v+=s[x&15];}return v;}
struct Patch{uintptr_t addr;Bytes original,patched;bool touched=false;};
static Bytes jump(uintptr_t from,uintptr_t to,size_t n){Bytes b(n,0x90);b[0]=0xE9;uint32_t rel=uint32_t(to-from-5);memcpy(b.data()+1,&rel,4);return b;}
static std::vector<std::string> split(const char*s){std::vector<std::string> result;std::string value(s);size_t begin=0;for(;;){auto end=value.find(',',begin);auto item=value.substr(begin,end==std::string::npos?end:end-begin);if(item.empty())throw std::runtime_error("empty exit hook item");result.push_back(item);if(end==std::string::npos)break;begin=end+1;}return result;}
static std::vector<Patch> patches(uintptr_t module,uintptr_t base,uintptr_t entry,const char* exits,const Bytes&a,const char* exitBytes,bool touched){
 auto rvas=split(exits),originals=split(exitBytes);if(rvas.size()!=originals.size()||rvas.size()>8)throw std::runtime_error("exit hook count mismatch or exceeds eight");
 std::vector<Patch> result{{module+entry,a,jump(module+entry,base+0x100,a.size()),touched}};
 for(size_t i=0;i<rvas.size();++i){auto rva=static_cast<uintptr_t>(number(rvas[i].c_str()));auto b=hex(originals[i].c_str());result.push_back({module+rva,b,jump(module+rva,base+0x300+i*0x200,b.size()),touched});}
 std::vector<const Patch*> ordered;for(const auto&p:result)ordered.push_back(&p);std::sort(ordered.begin(),ordered.end(),[](const Patch*l,const Patch*r){return l->addr<r->addr;});for(size_t i=1;i<ordered.size();++i)if(ordered[i-1]->addr+ordered[i-1]->original.size()>ordered[i]->addr)throw std::runtime_error("overlapping hook windows");return result;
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
static void codewrite(HANDLE h,uintptr_t addr,const Bytes&b){DWORD old=0;if(!VirtualProtectEx(h,reinterpret_cast<void*>(addr),b.size(),PAGE_EXECUTE_READWRITE,&old))fail("VirtualProtectEx");try{write(h,addr,b.data(),b.size());if(!FlushInstructionCache(h,reinterpret_cast<void*>(addr),b.size()))fail("FlushInstructionCache");}catch(...){DWORD ignored;VirtualProtectEx(h,reinterpret_cast<void*>(addr),b.size(),old,&ignored);throw;}DWORD ignored;if(!VirtualProtectEx(h,reinterpret_cast<void*>(addr),b.size(),old,&ignored))fail("restore protection");}
static void install(HANDLE h,DWORD pid,std::vector<Patch>&ps){Frozen f;f.acquire(pid);safeWindows(f.ips(),ps);for(auto&p:ps)if(read(h,p.addr,p.original.size())!=p.original)throw std::runtime_error("original hook bytes mismatch");try{for(auto&p:ps){p.touched=true;codewrite(h,p.addr,p.patched);if(read(h,p.addr,p.patched.size())!=p.patched)throw std::runtime_error("hook readback failed");}}catch(...){for(auto&p:ps)if(p.touched){try{codewrite(h,p.addr,p.original);p.touched=false;}catch(...){}}throw;}}
static bool restore(HANDLE h,const std::vector<uintptr_t>&ips,std::vector<Patch>&ps,std::string&error){try{safeWindows(ips,ps);for(auto&p:ps)if(p.touched){auto now=read(h,p.addr,p.patched.size());if(now==p.original)p.touched=false;else if(now!=p.patched)throw std::runtime_error("installed hook differs; refuse overwrite");}for(auto&p:ps)if(p.touched){codewrite(h,p.addr,p.original);if(read(h,p.addr,p.original.size())!=p.original)throw std::runtime_error("restore readback mismatch");p.touched=false;}return true;}catch(const std::exception&e){error=e.what();return false;}}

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
 MEMORY_BASIC_INFORMATION m{};if(!VirtualQueryEx(h,reinterpret_cast<void*>(base),&m,sizeof(m))||reinterpret_cast<uintptr_t>(m.AllocationBase)!=base||m.State!=MEM_COMMIT||m.RegionSize!=ALLOC_SIZE||m.Type!=MEM_PRIVATE)throw std::runtime_error("private allocation identity/extent mismatch");
 if(identify){auto header=read(h,base,0x54);if(memcmp(header.data(),"BF2HSP01",8)||packet_codec::u32(header.data()+8)!=1||packet_codec::u32(header.data()+32)!=29||packet_codec::u32(header.data()+20)!=32768||packet_codec::u32(header.data()+24)!=64)throw std::runtime_error("not this variant29 private allocation");}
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
 save(out/"events.bin",events);save(out/"header.bin",read(h,base,0x100));save(out/"paths.bin",read(h,base+0x210000,0x200000));save(out/"SLOTS.bin",read(h,base+SLOTS,MAILSIZE*SLOTCOUNT));save(out/"GENERATIONS.bin",read(h,base+0xB000,512*32));
}
static void stop(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,const std::filesystem::path&out){
 Operation op(pid,ticks,base);allocation(h,base);Frozen frozen;frozen.acquire(pid);
 put(h,base+12,0);put(h,base+STOP,1);put(h,base+LOGGER_QUIESCENT,0);std::ofstream f(out/"STOP_REQUESTED.json");f<<"{\"stop_requested\":true,\"publisher_pin\":"<<word(h,base+PIN)<<",\"any_adopted\":"<<(anyAdopted(h,base)?"true":"false")<<"}\n";f.flush();if(!f)throw std::runtime_error("stop record write failed");
}
static bool retire(HANDLE h,DWORD pid,uint64_t ticks,uintptr_t base,std::vector<Patch>&ps,const std::filesystem::path&out,bool&restored,bool&freed,uint32_t&counter,std::string&error){
 const auto begin=std::chrono::steady_clock::now();
 for(;;){
  {Operation op(pid,ticks,base);allocation(h,base);Frozen frozen;frozen.acquire(pid);auto ips=frozen.ips();
   const uint32_t pin=word(h,base+PIN);const bool adopted=anyAdopted(h,base),outside=!inAllocation(ips,base);
   // enabled=0 gates every future logger entry. Once every old cave has left
   // under this same Frozen snapshot, no previous logger can publish another
   // event. Release/proof maintenance may still run; slot3 remains a free pin.
   if(outside&&word(h,base+12)==0&&word(h,base+STOP)==1&&word(h,base+LOGGER_QUIESCENT)==0){
    put(h,base+LOGGER_QUIESCENT,1);const auto markerCounter=word(h,base+16);std::ofstream marker(out/"LOGGER_QUIESCENT.json");
    marker<<"{\"logger_quiescent\":true,\"counter\":"<<markerCounter<<",\"publisher_pin\":"<<pin<<",\"any_adopted\":"<<(adopted?"true":"false")<<"}\n";marker.flush();if(!marker)throw std::runtime_error("logger quiescence record write failed");
   }
   if(pin==0&&!adopted&&outside&&word(h,base+LOGGER_QUIESCENT)==1){
    if(restore(h,ips,ps,error)){restored=true;put(h,base+28,2);put(h,base+INSTALL,4);dump(h,base,out,counter);
     if(!VirtualFreeEx(h,reinterpret_cast<void*>(base),0,MEM_RELEASE))fail("VirtualFreeEx");freed=true;error.clear();return true;}
   }
   if(std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()>=10){
    dump(h,base,out,counter);error=pin?"publisher acknowledgement missing; hooks and allocation retained":adopted?"some slot remains adopted; release hook and allocation retained":"hook/cave not quiescent or restore failed; allocation retained";return false;
   }
  }
  Sleep(10);
 }
}
int main(int argc,char**argv){try{
 if(argc<5)throw std::runtime_error("usage: --allocate pid ticks size | --capture pid ticks module base entry exits entryHEX exitHEX payload out seconds | --publish pid ticks base slot packet | --recycle pid ticks base slot cookie | --publisher-service pid ticks base | --publisher-done pid ticks base | --recover ...");
 const std::string command=argv[1];const DWORD pid=static_cast<DWORD>(number(argv[2]));const uint64_t ticks=number(argv[3]);Handle h(open(pid,ticks));
 if(command=="--allocate"){
  if(argc!=5||number(argv[4])!=ALLOC_SIZE)throw std::runtime_error("allocation size must be 0x490000");void*p=VirtualAllocEx(h.h,nullptr,ALLOC_SIZE,MEM_RESERVE|MEM_COMMIT|MEM_TOP_DOWN,PAGE_EXECUTE_READWRITE);if(!p)fail("VirtualAllocEx");
  std::cout<<"{\"scope\":\"TEMPORARY_RUNTIME_OBSERVER_ALLOCATION\",\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"allocation_base\":"<<reinterpret_cast<uintptr_t>(p)<<",\"allocation_size\":"<<ALLOC_SIZE<<"}\n";return 0;
 }

 #include "../batch_service.inc"
 if(command=="--publisher-service"||command=="--publisher-binary"){
  const bool binary=command=="--publisher-binary";
  if(argc!=5)throw std::runtime_error("publisher-service argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));PublisherLease lease(pid,ticks,base);
  {Operation operation(pid,ticks,base);allocation(h.h,base);if(word(h.h,base+PIN)!=1)throw std::runtime_error("publisher lifetime is not pinned");}
  if(_setmode(_fileno(stdin),_O_BINARY)==-1)throw std::runtime_error("binary stdin mode failed");
  if(binary&&_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("binary stdout mode failed");
  publisher_wire::send("{\"ready\":true,\"variant\":29,\"slots\":8}",{},binary);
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
     else if(opcode==4){if(size!=12||slot||cookie)throw std::runtime_error("STOP requires zero slot/cookie");put(h.h,base+0x54,1);}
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
  if(argc!=5)throw std::runtime_error("free argc");const uintptr_t base=static_cast<uintptr_t>(number(argv[4]));Operation op(pid,ticks,base);allocation(h.h,base,false);Frozen frozen;frozen.acquire(pid);
  const uint32_t installed=word(h.h,base+INSTALL);
  if(word(h.h,base+28)==1||installed==2||word(h.h,base+PIN)!=0||anyAdopted(h.h,base)||inAllocation(frozen.ips(),base)||(installed!=0&&word(h.h,base+LOGGER_QUIESCENT)!=1))throw std::runtime_error("private allocation still installed/pinned/adopted/executing or logger quiescence missing; use recovery");
  if(!VirtualFreeEx(h.h,reinterpret_cast<void*>(base),0,MEM_RELEASE))fail("VirtualFreeEx");std::cout<<"{\"freed\":true}\n";return 0;
 }
 const bool recovering=command=="--recover";
 if((recovering&&argc!=11)||(!recovering&&(command!="--capture"||argc!=13)))throw std::runtime_error("capture/recover argument count");
 const uintptr_t module=static_cast<uintptr_t>(number(argv[4])),base=static_cast<uintptr_t>(number(argv[5])),entry=static_cast<uintptr_t>(number(argv[6]));const Bytes original=hex(argv[8]);auto ps=patches(module,base,entry,argv[7],original,argv[9],recovering);
 const std::filesystem::path out(argv[recovering?10:11]);std::filesystem::create_directories(out);
 bool restored=false,freed=false,exited=false;std::string error,cleanupError;uint32_t counter=0;double seconds=0;auto begin=std::chrono::steady_clock::now();
 if(!recovering){
  seconds=std::stod(argv[12]);if(!(seconds>0&&seconds<=120))throw std::runtime_error("seconds outside (0,120]");Bytes payload=filebytes(argv[10]);if(payload.size()!=ALLOC_SIZE)throw std::runtime_error("variant29 payload size must be 0x490000");
  auto value=[&](size_t offset){uint32_t x;memcpy(&x,payload.data()+offset,4);return x;};
  if(memcmp(payload.data(),"BF2HSP01",8)||value(8)!=1||value(12)!=0||value(20)!=32768||value(24)!=64||value(28)!=0||value(32)!=29||value(STOP)!=0)throw std::runtime_error("variant29 payload header mismatch");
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
 std::ofstream result(out/(recovering?"RECOVERY.json":"CAPTURE.json"));result<<"{\"capture_mode\":\"TIMED_RING_CONSUMER_PINNED\",\"requested_seconds\":"<<seconds<<",\"scope\":\"TEMPORARY_RUNTIME_PATH_CONSUMER\",\"pid\":"<<pid<<",\"creation_ticks\":"<<ticks<<",\"counter\":"<<counter<<",\"captured\":"<<(std::min)(counter,uint32_t(32768))<<",\"capacity\":32768,\"overwritten_slots\":"<<(counter>32768?counter-32768:0)<<",\"elapsed_seconds\":"<<elapsed<<",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")<<",\"cleanup_status\":\""<<status<<"\",\"error\":\""<<escaped(error)<<"\",\"cleanup_error\":\""<<escaped(cleanupError)<<"\"}\n";result.close();std::cout<<"{\"cleanup_status\":\""<<status<<"\",\"restored\":"<<(restored?"true":"false")<<",\"freed\":"<<(freed?"true":"false")<<"}\n";
 return (!error.empty()||!cleanupError.empty()||(!freed&&!exited))?2:0;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
