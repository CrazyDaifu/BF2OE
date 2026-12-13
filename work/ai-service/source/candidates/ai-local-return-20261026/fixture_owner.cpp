#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <stdexcept>
#include <vector>
#include <intrin.h>
#include <float.h>

static constexpr uintptr_t BASE=0x30000000,DATA=0x20000000;
static uint32_t gpError=0;
static LONG WINAPI privateUnhandled(EXCEPTION_POINTERS*p){
 std::cerr<<"private exception code="<<p->ExceptionRecord->ExceptionCode<<" eip="<<p->ContextRecord->Eip
          <<" esp="<<p->ContextRecord->Esp<<" address="<<p->ExceptionRecord->ExceptionInformation[1]<<std::endl;
 return EXCEPTION_CONTINUE_SEARCH;
}
static uint32_t bodyNativeCalls=0,bodyStack=0,bodyEcx=0,bodyEsi=0,bodyEdi=0;
__declspec(align(16)) static unsigned char bodyFpBefore[512],bodyFpAfter[512];
static double bodyDeadline=13.25,bodySentinel=3.25;
__declspec(naked) static void bodyCapture(){__asm{
 mov bodyEcx,ecx
 mov bodyEsi,esi
 mov bodyEdi,edi
 fxsave bodyFpAfter
 fstp st(0)
 mov esp,bodyStack
 pop edi
 pop esi
 pop ebx
 pop ebp
 ret
}}
__declspec(naked) static void bodyNative(){__asm{
 inc bodyNativeCalls
 add esp,8
 jmp bodyCapture
}}
__declspec(naked) static void advanceBody(){__asm{
 push ebp
 push ebx
 push esi
 push edi
 mov bodyStack,esp
 mov ecx,20000000h
 mov esi,20000A00h
 mov edi,20000B00h
 mov eax,99AABBCCh
 fld bodySentinel
 fld bodyDeadline
 fxsave bodyFpBefore
 mov edx,30004000h
 jmp edx
}}
static void bodyJump(uintptr_t address,void*target){
 auto*p=reinterpret_cast<unsigned char*>(address);p[0]=0xE9;
 uintptr_t value=reinterpret_cast<uintptr_t>(target)-address-5;memcpy(p+1,&value,4);
}
static void originalGateImage(const std::string& path){
 std::ifstream file(path,std::ios::binary);std::vector<char> raw((std::istreambuf_iterator<char>(file)),{});
 if(raw.size()<4096)throw std::runtime_error("fixture original PE read");
 const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(raw.data());
 const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(raw.data()+dos->e_lfanew);
 if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt->OptionalHeader.ImageBase!=0x10000000)throw std::runtime_error("fixture original PE identity");
 auto* mapped=static_cast<char*>(VirtualAlloc(reinterpret_cast<void*>(0x10000000),nt->OptionalHeader.SizeOfImage,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE));
 if(mapped!=reinterpret_cast<char*>(0x10000000))throw std::runtime_error("fixture original PE allocation");
 memcpy(mapped,raw.data(),nt->OptionalHeader.SizeOfHeaders);
 const auto* section=IMAGE_FIRST_SECTION(nt);
 for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i){
  if(uint64_t(section[i].PointerToRawData)+section[i].SizeOfRawData>raw.size())throw std::runtime_error("fixture original section bounds");
  memcpy(mapped+section[i].VirtualAddress,raw.data()+section[i].PointerToRawData,section[i].SizeOfRawData);
 }
 // Only the allowed continuation is a named synthetic output classifier.
 // The reject branch/tail, D4530, DA680 and zero constant remain original.
 const unsigned char success[]={0x8B,0x55,0x10,0xC7,0x02,0,0,0,0,0x5F,0x5E,0x5B,0x8B,0xE5,0x5D,0xC2,0x0C,0};
 memcpy(mapped+0xD9460,success,sizeof(success));
}
__declspec(naked) static uint32_t __stdcall costGate(uint32_t,uint32_t,uint32_t*){
 __asm {
  push ebp
  mov ebp,esp
  sub esp,0x1C
  push ebx
  push esi
  push edi
  mov esi,0x20000100
  mov eax,0x100D9435
  jmp eax
 }
}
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
  sub esp,0x80
  mov edx,esp
  sub edx,4
  mov dword ptr ds:[0x2000040C],edx
  mov edx,dword ptr ds:[0x20000608]
  mov [esp+8],edx
  mov edx,dword ptr ds:[0x20000628]
  mov [esp+0x28],edx
  mov edx,dword ptr ds:[0x20000660]
  mov [esp+0x60],edx
  call eax
  add esp,0x80
  mov dword ptr ds:[0x2000040C],0x200005FC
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
  mov ebx,0x11223344
  mov edi,0x22334455
  mov ecx,0x33445566
  mov edx,0x44556677
  call eax
  mov [esp+28],eax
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
  mov gpError,1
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
 SetUnhandledExceptionFilter(privateUnhandled);
 if(argc!=4)throw std::runtime_error("fixture_owner payload data original_dll");
 if(VirtualAlloc(reinterpret_cast<void*>(BASE),0x490000,MEM_RESERVE|MEM_COMMIT,PAGE_EXECUTE_READWRITE)!=reinterpret_cast<void*>(BASE))throw std::runtime_error("fixture payload allocation");
 if(VirtualAlloc(reinterpret_cast<void*>(DATA),0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)!=reinterpret_cast<void*>(DATA))throw std::runtime_error("fixture data allocation");
 copyFile(argv[1],BASE,0x490000);copyFile(argv[2],DATA,0x10000);
 originalGateImage(argv[3]);
 bodyJump(0x1004B988,reinterpret_cast<void*>(&bodyNative));
 bodyJump(0x1004B98D,reinterpret_cast<void*>(&bodyCapture));
 std::cout<<"{\"ready\":true,\"pid\":"<<GetCurrentProcessId()<<",\"tid\":"<<GetCurrentThreadId()<<"}"<<std::endl;
 std::string command;
 while(std::cin>>command){
  if(command=="QUIT")return 0;
  if(command=="READY"){uint32_t ticket;std::cin>>ticket;*reinterpret_cast<uint32_t*>(DATA)=1;*reinterpret_cast<uint32_t*>(DATA+0x10)=0;*reinterpret_cast<uint32_t*>(DATA+0x44)=0xEAD0C0DE;ready(ticket);std::cout<<"{\"ready_ticket\":"<<ticket<<"}"<<std::endl;}
  else if(command=="PACKET"){std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,BASE+0x410000,65536);*reinterpret_cast<volatile uint32_t*>(BASE+0x410000)=2;std::cout<<"{\"packet\":true}"<<std::endl;}
  else if(command=="ADOPT"){
   __declspec(align(16)) unsigned char before[512]={},after[512]={};gpError=0;
   const uint32_t fsBefore=__readfsdword(0);uintptr_t spBefore,spAfter;
   __asm mov spBefore,esp
   _fxsave(before);const uint32_t result=adopt();_fxsave(after);
   __asm mov spAfter,esp
   const bool fs=fsBefore==__readfsdword(0),stack=spBefore==spAfter;
   const bool fp=memcmp(before,after,28)==0&&memcmp(before+32,after+32,256)==0;
   std::cout<<"{\"adopted\":"<<result<<",\"raw\":"<<*reinterpret_cast<uint32_t*>(DATA)<<",\"gp_error\":"<<gpError<<",\"fp_preserved\":"<<(fp?"true":"false")<<",\"fs_chain_preserved\":"<<(fs?"true":"false")<<",\"stack_preserved\":"<<(stack?"true":"false")<<"}"<<std::endl;
  }
  else if(command=="ADVANCE"){
   const auto before=bodyNativeCalls;const uint32_t fsBefore=__readfsdword(0);uintptr_t spBefore,spAfter;
   __asm mov spBefore,esp
   advanceBody();
   __asm mov spAfter,esp
   uint16_t cwBefore=0,cwAfter=0,swBefore=0,swAfter=0;
   memcpy(&cwBefore,bodyFpBefore,2);memcpy(&cwAfter,bodyFpAfter,2);memcpy(&swBefore,bodyFpBefore+2,2);memcpy(&swAfter,bodyFpAfter+2,2);
   const bool fp=cwBefore==cwAfter&&((swBefore+0x800)&0x3800)==(swAfter&0x3800)&&
     memcmp(bodyFpBefore+48,bodyFpAfter+32,10)==0&&memcmp(bodyFpBefore+24,bodyFpAfter+24,8)==0&&memcmp(bodyFpBefore+160,bodyFpAfter+160,128)==0;
   std::cout<<"{\"native_calls\":"<<(bodyNativeCalls-before)<<",\"raw\":"<<*reinterpret_cast<uint32_t*>(DATA)<<",\"iteration\":"<<*reinterpret_cast<uint32_t*>(DATA+0x10)
     <<",\"gp_preserved\":"<<((bodyEcx==DATA&&bodyEsi==DATA+0xA00&&bodyEdi==DATA+0xB00)?"true":"false")
     <<",\"fp_preserved\":"<<(fp?"true":"false")<<",\"fs_preserved\":"<<(fsBefore==__readfsdword(0)?"true":"false")<<",\"esp_preserved\":"<<(spBefore==spAfter?"true":"false")<<"}"<<std::endl;
  }
  else if(command=="FP"){
   unsigned mode;std::cin>>mode;if(mode>=6)throw std::runtime_error("fixture fp mode");unsigned old=0;
   const unsigned precision=mode%3==0?_PC_24:mode%3==1?_PC_53:_PC_64;
   if(_controlfp_s(&old,precision|(mode/3?_RC_DOWN:_RC_NEAR),_MCW_PC|_MCW_RC))throw std::runtime_error("fixture fp control");
   std::cout<<"{\"fp_mode\":"<<mode<<"}"<<std::endl;
  }
  else if(command=="IMAGE"||command=="LOAD"){
   std::string path;std::getline(std::cin>>std::ws,path);copyFile(path,command=="IMAGE"?BASE:DATA,command=="IMAGE"?0x490000:0x10000);
   FlushInstructionCache(GetCurrentProcess(),nullptr,0);std::cout<<"{\"loaded\":true}"<<std::endl;
  }
  else if(command=="PROTECT"){
   uintptr_t address;uint32_t protection;DWORD old=0;std::cin>>address>>protection;
   if(address<DATA||address+4096>DATA+0x10000||address%4096)throw std::runtime_error("fixture protect range");
   if(!VirtualProtect(reinterpret_cast<void*>(address),4096,protection,&old))throw std::runtime_error("fixture protect failed");
   std::cout<<"{\"protected\":true,\"previous\":"<<old<<"}"<<std::endl;
  }
  else if(command=="SEHTEST"){
   uint32_t code,eip,flags,kind;std::cin>>code>>eip>>flags>>kind;
   EXCEPTION_RECORD record={};CONTEXT context={};
   record.ExceptionCode=code;record.ExceptionFlags=flags;record.NumberParameters=2;
   record.ExceptionInformation[0]=kind;record.ExceptionInformation[1]=DATA+0x5000;
   context.Eip=eip;context.Esp=0x12345678;
   uint32_t frame[6]={__readfsdword(0),BASE+0xF600,BASE+0x410000,BASE+0xF400,0,0};
   using Handler=uint32_t(__cdecl*)(PEXCEPTION_RECORD,void*,PCONTEXT,void*);
   const auto disposition=reinterpret_cast<Handler>(BASE+0xF600)(&record,frame,&context,nullptr);
   std::cout<<"{\"disposition\":"<<disposition<<",\"eip\":"<<context.Eip<<",\"esp_recovered\":"<<(context.Esp==reinterpret_cast<uintptr_t>(frame)?"true":"false")<<"}"<<std::endl;
  }
  else if(command=="COSTGATE"){
   uint32_t bits;std::cin>>bits;memcpy(reinterpret_cast<void*>(DATA+0x3000),&bits,4);
   uint32_t category=0xFFFFFFFF;costGate(2,0,&category);std::cout<<"{\"category\":"<<category<<"}"<<std::endl;
  }
  else if(command=="RELEASE"){
   uint32_t owner;std::cin>>owner;
   *reinterpret_cast<uint32_t*>(DATA+0x400+0x1C)=DATA;
   *reinterpret_cast<uint32_t*>(DATA+0x600+0x14)=owner;
   *reinterpret_cast<uint32_t*>(DATA+0x600+0xC)=0x100B43FD;
   releaseCheck();std::cout<<"{\"release_check\":true}"<<std::endl;
  }
  else if(command=="GENCLEAR"){
   *reinterpret_cast<uint32_t*>(BASE+0xB000+8)=0;
   *reinterpret_cast<uint32_t*>(BASE+0xB000+0x1C)=0;
   std::cout<<"{\"generation_cleared\":true}"<<std::endl;
  }
  else if(command=="STOP"){
   uint32_t value;std::cin>>value;
   *reinterpret_cast<uint32_t*>(BASE+0x4C)=value?1:0;
   if(value==2)*reinterpret_cast<uint32_t*>(BASE+12)=0;
   std::cout<<"{\"stop\":"<<value<<"}"<<std::endl;
  }
  else if(command=="SET"){uintptr_t address;uint32_t value;std::cin>>address>>value;if(address<DATA||address+4>DATA+0x10000)throw std::runtime_error("fixture set range");memcpy(reinterpret_cast<void*>(address),&value,4);std::cout<<"{\"set\":true}"<<std::endl;}
  else throw std::runtime_error("fixture command");
 }
 return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<std::endl;return 1;}}
