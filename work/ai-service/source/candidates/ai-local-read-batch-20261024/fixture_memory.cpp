#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <vector>

int main(int argc,char**argv){
 if(argc!=2)return 2;
 std::ifstream f(argv[1],std::ios::binary);char magic[8]{};std::uint32_t count=0;f.read(magic,8);f.read(reinterpret_cast<char*>(&count),4);
 if(!f||std::memcmp(magic,"LRBFIX01",8)||count>8192)return 3;
 std::set<std::uintptr_t> reserved;std::vector<std::uintptr_t> pages;
 for(std::uint32_t i=0;i<count;++i){std::uint32_t address=0;std::vector<char> data(4096);f.read(reinterpret_cast<char*>(&address),4);f.read(data.data(),4096);if(!f||address<0x10000||(address&4095))return 4;
  const std::uintptr_t block=address&~std::uintptr_t(65535);if(reserved.insert(block).second){if(VirtualAlloc(reinterpret_cast<void*>(block),65536,MEM_RESERVE,PAGE_NOACCESS)!=reinterpret_cast<void*>(block)){std::cerr<<"reserve "<<address<<" error "<<GetLastError()<<std::endl;return 5;}}
  void*p=VirtualAlloc(reinterpret_cast<void*>(std::uintptr_t(address)),4096,MEM_COMMIT,PAGE_READWRITE);if(p!=reinterpret_cast<void*>(std::uintptr_t(address)))return 6;std::memcpy(p,data.data(),4096);pages.push_back(address);
 }
 std::cout<<"READY "<<GetCurrentProcessId()<<std::endl;
 // The fixture can mutate an exact DWORD or page permission. No game process
 // is discovered, opened, or written by this executable.
 char op=0;while(std::cin>>op){std::uint32_t address=0,value=0;if(op=='Q')break;if(!(std::cin>>address>>value))return 7;
  bool known=false;for(auto p:pages)if(address>=p&&address+4<=p+4096)known=true;if(!known)return 8;
  if(op=='W')std::memcpy(reinterpret_cast<void*>(std::uintptr_t(address)),&value,4);
  else if(op=='P'){DWORD prior=0;if(!VirtualProtect(reinterpret_cast<void*>(std::uintptr_t(address&~4095u)),4096,value,&prior))return 9;}
  else return 10;std::cout<<"DONE"<<std::endl;
 }
 for(auto p:reserved)VirtualFree(reinterpret_cast<void*>(p),0,MEM_RELEASE);return 0;
}
