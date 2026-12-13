#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
using U=uint32_t;
static U allocate(size_t bytes) { auto p=VirtualAlloc(nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE); if (!p) throw std::runtime_error("fixture allocation failed"); return static_cast<U>(reinterpret_cast<uintptr_t>(p)); }
static void put(U address,U value) { std::memcpy(reinterpret_cast<void*>(address),&value,4); }
static void position(U address,float x,float y,float z) { float v[3]={x,y,z}; std::memcpy(reinterpret_cast<void*>(address),v,sizeof(v)); }
int main() {
    try {
        const U exe=allocate(0x500000),ai=allocate(0x170000),arena=allocate(0x10000);
        const U manager=arena,slots=arena+0x100; put(ai+0x160F0C,manager);put(manager,ai+0x13EFD0);put(manager+0x24,slots);put(manager+0x28,slots+16);
        put(exe+0x1000+0x68,exe+0x31DB10);
        for(U i=0;i<4;++i) {
            const U p=arena+0x1000+i*0x1000,holder=p,bot=p+0x100,adapter=p+0x200,player=p+0x300,controlled=p+0x400,owner=p+0x500;
            put(slots+i*4,holder);put(holder,bot);put(bot,ai+0x13D1B0);put(bot+0xB0,adapter);put(adapter+4,player);put(player,exe+0x4AC530);put(player+0xB8,100+i);put(player+0xD8,1+i%2);put(player+0x80,controlled);put(controlled+4,owner);put(owner,exe+0x1000);put(owner+4,0);position(owner+0xB8,float(i)*7.25f,2.0f,-float(i)*3.5f);
        }
        FILETIME c{},e{},k{},u{}; if(!GetProcessTimes(GetCurrentProcess(),&c,&e,&k,&u))throw std::runtime_error("fixture process times failed");
        const uint64_t creation=(uint64_t(c.dwHighDateTime)<<32)|c.dwLowDateTime;
        std::cout << "{\"scope\":\"ARTIFICIAL_CROSS_PROCESS_FIXTURE\",\"pid\":" << GetCurrentProcessId() << ",\"creation_ticks\":" << creation << ",\"exe_base\":" << exe << ",\"exe_size\":5242880,\"aidll_base\":" << ai << "}" << std::endl;
        std::string line;
        while(std::getline(std::cin,line)) {
            if(line=="exit")break;
            std::istringstream in(line);std::string op;U i;in>>op>>i;
            if(!in || i>=4)throw std::runtime_error("invalid fixture command");
            const U owner=arena+0x1500+i*0x1000;
            if(op=="flags") { U flags; if(!(in>>flags))throw std::runtime_error("bad flags");put(owner+4,flags); }
            else if(op=="move") {float x,y,z;if(!(in>>x>>y>>z))throw std::runtime_error("bad position");position(owner+0xB8,x,y,z);}
            else if(op=="getter") {U value;if(!(in>>value))throw std::runtime_error("bad getter");put(exe+0x1068,value?exe+0x31DB10:0);}
            else if(op=="manager") {put(ai+0x160F0C,i?manager:0);}
            else if(op=="guard_player") {DWORD old;if(!VirtualProtect(reinterpret_cast<void*>(arena+0x1300+i*0x1000),0x100,PAGE_NOACCESS,&old))throw std::runtime_error("protect failed");}
            else throw std::runtime_error("unknown fixture command");
            std::cout << "{\"record\":\"changed\"}" << std::endl;
        }
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<std::endl;return 1;}
}
