#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <stdexcept>

static constexpr uintptr_t BASE=0x30000000,DATA=0x20000000;
static constexpr size_t PAYLOAD_SIZE=0xA70000,SLOT_SIZE=0xCC000;
static void copyFile(const std::string& path,uintptr_t pointer,size_t size){
 std::ifstream file(path,std::ios::binary);if(!file.read(reinterpret_cast<char*>(pointer),size)||file.peek()!=EOF)throw std::runtime_error("fixture exact file size");
}
__declspec(naked) static void ready(uint32_t){
 __asm {
  pushfd
  pushad
  mov ecx,[esp+40]
  mov eax,0x30009000
  mov ebp,0x30000000
  mov esi,0x20000400
  mov ebx,0x20000A00
  mov edi,ecx
  sub edi,1
  call eax
  popad
  popfd
  ret
 }
}
__declspec(naked) static uint32_t adopt(){
 __asm {
  pushfd
  pushad
  mov eax,0x3000A000
  mov ebp,0x30000000
  mov esi,0x20000400
  call eax
  mov [esp+28],eax
  popad
  popfd
  ret
 }
}
__declspec(naked) static void releaseCheck(){
 __asm {
  pushfd
  pushad
  mov eax,0x30001800
  mov ebp,0x30000000
  mov esi,0x20000400
  call eax
  popad
  popfd
  ret
 }
}
int main(int argc,char**argv){try{
 if(argc!=3)throw std::runtime_error("fixture_owner payload data");
 if(VirtualAlloc(reinterpret_cast<void*>(BASE),PAYLOAD_SIZE,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE)!=reinterpret_cast<void*>(BASE))throw std::runtime_error("fixture payload allocation");
 if(VirtualAlloc(reinterpret_cast<void*>(DATA),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)!=reinterpret_cast<void*>(DATA))throw std::runtime_error("fixture data allocation");
 copyFile(argv[1],BASE,PAYLOAD_SIZE);copyFile(argv[2],DATA,0x10000);
 std::cout<<"{\"ready\":true,\"pid\":"<<GetCurrentProcessId()<<",\"tid\":"<<GetCurrentThreadId()<<"}"<<std::endl;
 std::string command;
 while(std::cin>>command){
  if(command=="QUIT")return 0;
  if(command=="READY"){uint32_t ticket;std::cin>>ticket;*reinterpret_cast<uint32_t*>(DATA)=1;*reinterpret_cast<uint32_t*>(DATA+0x10)=0;*reinterpret_cast<uint32_t*>(DATA+0x44)=0;ready(ticket);std::cout<<"{\"ready_ticket\":"<<ticket<<"}"<<std::endl;}
  else if(command=="PACKET"){std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,BASE+0x410000,SLOT_SIZE);*reinterpret_cast<volatile uint32_t*>(BASE+0x410000)=2;std::cout<<"{\"packet\":true}"<<std::endl;}
  else if(command=="ADOPT")std::cout<<"{\"adopted\":"<<adopt()<<",\"raw\":"<<*reinterpret_cast<uint32_t*>(DATA)<<"}"<<std::endl;
  else if(command=="RELEASE"){
   uint32_t owner;std::cin>>owner;
   *reinterpret_cast<uint32_t*>(DATA+0x400+0x1C)=DATA;
   *reinterpret_cast<uint32_t*>(DATA+0x600+0x14)=owner;
   *reinterpret_cast<uint32_t*>(DATA+0x600+0xC)=0x100B3488;
   releaseCheck();std::cout<<"{\"release_check\":true}"<<std::endl;
  }
  else if(command=="GENCLEAR"){
   *reinterpret_cast<uint32_t*>(BASE+0xB000+8)=0;
   *reinterpret_cast<uint32_t*>(BASE+0xB000+0x1C)=0;
   std::cout<<"{\"generation_cleared\":true}"<<std::endl;
  }
  else if(command=="SET"){uintptr_t address;uint32_t value;std::cin>>address>>value;if(address<DATA||address+4>DATA+0x10000)throw std::runtime_error("fixture set range");memcpy(reinterpret_cast<void*>(address),&value,4);std::cout<<"{\"set\":true}"<<std::endl;}
  else throw std::runtime_error("fixture command");
 }
 return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}}
