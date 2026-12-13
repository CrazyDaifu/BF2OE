#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <iostream>
#include <fstream>
#include <string>
#include <chrono>
#include <cstring>
using Fn=uint32_t(__thiscall*)(void*,uint32_t,uint32_t,uint32_t);
int main(int argc,char**argv){
 if(argc!=3)return 2;double seconds=std::stod(argv[2]);auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,0xE0000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));if(!mem)return 3;memset(mem,0xCC,0xE0000);
 const unsigned char prolog[]={0x55,0x8B,0xEC,0x81,0xEC,0x10,0x01,0x00,0x00};memcpy(mem+0xD9370,prolog,sizeof(prolog));
 // Preserve EBX like the real function. Distribute calls across all seven native epilogues.
 const uint32_t exits[]={0xD9404,0xD94AA,0xD94C7,0xD9543,0xD95E3,0xD9617,0xD962E};
 const unsigned char body[]={0x53,0x8B,0x01,0x03,0x45,0x08,0x03,0x45,0x0C,0x03,0x45,0x10,0x8B,0x55,0x08,0x83,0xE2,0x07};
 memcpy(mem+0xD9379,body,sizeof(body));uint32_t cursor=0xD9379+sizeof(body);
 for(uint32_t i=0;i<7;++i){mem[cursor++]=0x83;mem[cursor++]=0xFA;mem[cursor++]=static_cast<unsigned char>(i);mem[cursor++]=0x0F;mem[cursor++]=0x84;uint32_t delta=exits[i]-(cursor+4);memcpy(mem+cursor,&delta,4);cursor+=4;}
 mem[cursor++]=0xE9;uint32_t delta=exits[0]-(cursor+4);memcpy(mem+cursor,&delta,4);
 const unsigned char end[]={0x5B,0x8B,0xE5,0x5D,0xC2,0x0C,0};for(auto rva:exits)memcpy(mem+rva,end,sizeof(end));FlushInstructionCache(GetCurrentProcess(),mem,0xE0000);
 FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);uint64_t ct=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ct<<",\"module_base\":"<<reinterpret_cast<uintptr_t>(mem)<<"}"<<std::endl;
 auto fn=reinterpret_cast<Fn>(mem+0xD9370);uint32_t value=7;uint64_t calls=0,bad=0;auto start=std::chrono::steady_clock::now();while(std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<seconds){for(unsigned i=0;i<100;++i){uint32_t x=static_cast<uint32_t>(calls);auto answer=fn(&value,x,11,13);if(answer!=value+x+24)++bad;++calls;}Sleep(1);}std::ofstream out(argv[1]);out<<"{\"scope\":\"SYNTHETIC_EXECUTABLE_FIXTURE\",\"calls\":"<<calls<<",\"incorrect_returns\":"<<bad<<"}\n";VirtualFree(mem,0,MEM_RELEASE);return bad?4:0;
}
