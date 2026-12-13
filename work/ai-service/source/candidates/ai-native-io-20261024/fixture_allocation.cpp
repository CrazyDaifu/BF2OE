#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
int main(int argc,char**argv){
 if(argc!=2)return 2;const auto variant=std::stoul(argv[1]);
 auto* base=static_cast<unsigned char*>(VirtualAlloc(nullptr,0x490000,MEM_RESERVE|MEM_COMMIT|MEM_TOP_DOWN,PAGE_READWRITE));if(!base)return 3;
 memcpy(base,"BF2HSP01",8);auto* words=reinterpret_cast<uint32_t*>(base);words[2]=1;words[3]=1;words[5]=32768;words[6]=64;words[7]=1;words[8]=variant;words[0x44/4]=2;words[0x48/4]=1;
 FILETIME a,b,c,d;if(!GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d))return 4;const uint64_t ticks=(uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
 std::cout<<"{\"pid\":"<<GetCurrentProcessId()<<",\"creation_ticks\":"<<ticks<<",\"allocation_base\":"<<reinterpret_cast<uintptr_t>(base)<<"}"<<std::endl;
 std::string line;std::getline(std::cin,line);VirtualFree(base,0,MEM_RELEASE);return line=="EXIT"?0:5;
}
