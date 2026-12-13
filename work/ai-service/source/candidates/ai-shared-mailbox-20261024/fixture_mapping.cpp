#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#pragma pack(push,4)
struct Descriptor {char magic[8];uint32_t version,ready,pid,lane,variant,formalSize,targetBase,offset,total,reserved;uint64_t ticks,nonce;};
#pragma pack(pop)
static_assert(sizeof(Descriptor)==64,"descriptor ABI");
int main(int argc,char**argv){
 if(argc!=2)return 2;const uint32_t variant=std::stoul(argv[1]);if(variant!=26&&variant!=29)return 3;
 FILETIME a,b,c,d;if(!GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d))return 4;
 const uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime,nonce=ticks^GetCurrentProcessId();
 const std::string stem="BF2AISharedFixture_"+std::to_string(GetCurrentProcessId())+"_"+std::to_string(ticks)+"_"+std::to_string(variant);
 HANDLE mapping=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_EXECUTE_READWRITE,0,0x491000,("Local\\"+stem).c_str());if(!mapping||GetLastError()==ERROR_ALREADY_EXISTS)return 5;
 unsigned char*view=nullptr;
 for(uintptr_t addr=0xEF000000;addr>=0xE0000000&&!view;addr-=0x1000000)view=static_cast<unsigned char*>(MapViewOfFileEx(mapping,FILE_MAP_ALL_ACCESS|FILE_MAP_EXECUTE,0,0,0x491000,reinterpret_cast<void*>(addr)));
 if(!view)return 6;auto*base=view+0x1000;auto*desc=reinterpret_cast<Descriptor*>(view);
 *desc={};memcpy(desc->magic,"BF2SHM01",8);desc->version=1;desc->pid=GetCurrentProcessId();desc->lane=variant==26?1:2;desc->variant=variant;desc->formalSize=0x490000;desc->targetBase=reinterpret_cast<uintptr_t>(base);desc->offset=0x1000;desc->total=0x491000;desc->ticks=ticks;desc->nonce=nonce;
 memcpy(base,"BF2HSP01",8);auto*words=reinterpret_cast<uint32_t*>(base);words[2]=1;words[3]=1;words[5]=32768;words[6]=64;words[7]=1;words[8]=variant;words[0x44/4]=2;words[0x48/4]=1;
 InterlockedExchange(reinterpret_cast<volatile LONG*>(&desc->ready),1);
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"allocation_base\":"<<reinterpret_cast<uintptr_t>(base)<<",\"variant\":"<<variant<<",\"mapping_name\":\"Local\\\\"<<stem<<"\",\"mapping_size\":4788224,\"mapping_offset\":4096,\"mapping_nonce\":"<<nonce<<"}"<<std::endl;
 std::string line;std::getline(std::cin,line);InterlockedExchange(reinterpret_cast<volatile LONG*>(&desc->ready),0);UnmapViewOfFile(view);CloseHandle(mapping);return line=="EXIT"?0:7;
}
