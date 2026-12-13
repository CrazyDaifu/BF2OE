#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <stdexcept>
#include <float.h>
#include <intrin.h>

static constexpr uintptr_t BASE=0x30000000,DATA=0x20000000;
static constexpr size_t PAYLOAD_SIZE=0xA70000,SLOT_SIZE=0xCC000;
static uint32_t gpErrors=0,fsPre=0,fsPost=0,espPre=0,espPost=0;
__declspec(align(16)) static unsigned char fpBefore[512],fpAfter[512];
static bool sameFP(){return memcmp(fpBefore,fpAfter,32)==0&&memcmp(fpBefore+32,fpAfter+32,128)==0&&memcmp(fpBefore+160,fpAfter+160,128)==0;}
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
  mov eax,fs:[0]
  mov fsPre,eax
  mov espPre,esp
  mov eax,0x3000A000
  mov ebp,0x30000000
  mov esi,0x20000400
  mov ebx,0x11223344
  mov edi,0x22334455
  mov ecx,0x33445566
  mov edx,0x44556677
  fld1
  fldpi
  fxsave fpBefore
  call eax
  fxsave fpAfter
  fstp st(0)
  fstp st(0)
  mov [esp+28],eax
  mov espPost,esp
  mov eax,fs:[0]
  mov fsPost,eax
  cmp ebx,0x11223344
  jne gp_bad
  cmp edi,0x22334455
  jne gp_bad
  cmp ecx,0x33445566
  jne gp_bad
  cmp edx,0x44556677
  jne gp_bad
  cmp ebp,0x30000000
  jne gp_bad
  cmp esi,0x20000400
  je gp_done
 gp_bad:
  inc gpErrors
 gp_done:
  popad
  popfd
  ret
 }
}
__declspec(naked) static void releaseCheck(){
 __asm {
  pushfd
  pushad
  mov eax,0x30001A00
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
 if(VirtualAlloc(reinterpret_cast<void*>(DATA),0x200000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)!=reinterpret_cast<void*>(DATA))throw std::runtime_error("fixture data allocation");
 copyFile(argv[1],BASE,PAYLOAD_SIZE);copyFile(argv[2],DATA,0x10000);
 std::cout<<"{\"ready\":true,\"pid\":"<<GetCurrentProcessId()<<",\"tid\":"<<GetCurrentThreadId()<<"}"<<std::endl;
 std::string command;
 while(std::cin>>command){
  if(command=="QUIT")return 0;
  if(command=="READY"){uint32_t ticket;std::cin>>ticket;*reinterpret_cast<uint32_t*>(DATA)=1;*reinterpret_cast<uint32_t*>(DATA+0x10)=0;*reinterpret_cast<uint32_t*>(DATA+0x44)=0;ready(ticket);std::cout<<"{\"ready_ticket\":"<<ticket<<"}"<<std::endl;}
  else if(command=="PACKET"){std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,BASE+0x410000,SLOT_SIZE);*reinterpret_cast<volatile uint32_t*>(BASE+0x410000)=2;std::cout<<"{\"packet\":true}"<<std::endl;}
  else if(command=="ADOPT"){
   auto result=adopt();std::cout<<"{\"adopted\":"<<result<<",\"raw\":"<<*reinterpret_cast<uint32_t*>(DATA)<<",\"gp_errors\":"<<gpErrors<<",\"fp_same\":"<<(sameFP()?"true":"false")<<",\"fs_same\":"<<(fsPre==fsPost?"true":"false")<<",\"esp_same\":"<<(espPre==espPost?"true":"false")<<"}"<<std::endl;
  }
  else if(command=="FP"){
   unsigned mode;std::cin>>mode;if(mode>=6)throw std::runtime_error("fixture fp mode");unsigned controls=0;
   unsigned precision=mode%3==0?_PC_24:(mode%3==1?_PC_53:_PC_64);unsigned rounding=mode/3?_RC_DOWN:_RC_NEAR;
   if(_controlfp_s(&controls,precision|rounding,_MCW_PC|_MCW_RC))throw std::runtime_error("fixture fp control");
   std::cout<<"{\"fp_mode\":"<<mode<<"}"<<std::endl;
  }
  else if(command=="PROTECT"){
   uintptr_t address;DWORD protect,old;std::cin>>address>>protect;
   if(address<DATA||address+4096>DATA+0x200000||!VirtualProtect(reinterpret_cast<void*>(address),4096,protect,&old))throw std::runtime_error("fixture protect");
   std::cout<<"{\"protected\":true}"<<std::endl;
  }
  else if(command=="DECOMMIT"||command=="COMMIT"){
   uintptr_t address;std::cin>>address;bool ok=command=="DECOMMIT"?!!VirtualFree(reinterpret_cast<void*>(address),4096,MEM_DECOMMIT):VirtualAlloc(reinterpret_cast<void*>(address),4096,MEM_COMMIT,PAGE_READWRITE)==reinterpret_cast<void*>(address);
   if(address<DATA||address+4096>DATA+0x200000||!ok)throw std::runtime_error("fixture commit");
   std::cout<<"{\"memory_changed\":true}"<<std::endl;
  }
  else if(command=="SYNTH"){
   DWORD code,flags,pc,kind,count;std::cin>>code>>flags>>pc>>kind>>count;
   EXCEPTION_RECORD e{};e.ExceptionCode=code;e.ExceptionFlags=flags;e.NumberParameters=count;e.ExceptionInformation[0]=kind;e.ExceptionInformation[1]=0x22220000;
   CONTEXT context{};context.Eip=pc;context.Esp=0x12345678;uintptr_t record[6]={0,0,BASE+0x410000,BASE+0x1300,0,0};
   using Handler=int(__cdecl*)(EXCEPTION_RECORD*,void*,CONTEXT*,void*);auto h=reinterpret_cast<Handler>(BASE+0x1100);int result=h(&e,record,&context,nullptr);
   std::cout<<"{\"disposition\":"<<result<<",\"eip\":"<<context.Eip<<",\"esp\":"<<context.Esp<<"}"<<std::endl;
  }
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
  else if(command=="IMAGE"){
   std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,BASE,PAYLOAD_SIZE);
   FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(BASE),PAYLOAD_SIZE);
   std::cout<<"{\"fixture_image_loaded\":true}"<<std::endl;
  }
  else if(command=="LOAD"){
   std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,DATA,0x200000);std::cout<<"{\"loaded\":true}"<<std::endl;
  }
  else if(command=="SET"){uintptr_t address;uint32_t value;std::cin>>address>>value;if(address<DATA||address+4>DATA+0x200000)throw std::runtime_error("fixture set range");memcpy(reinterpret_cast<void*>(address),&value,4);std::cout<<"{\"set\":true}"<<std::endl;}
  else throw std::runtime_error("fixture command");
 }
 return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}}
