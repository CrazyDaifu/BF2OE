#pragma once
#include <windows.h>
#include <tlhelp32.h>
#include <string>
#include <vector>
namespace hud_loader_modules {
struct Module {DWORD base,size;std::wstring name,path;};
enum class Stage {Snapshot,First,Next,Limit,Complete,LoadLibrary};
struct Outcome {DWORD error;Stage stage;unsigned attempts;};
inline const char* stageName(Stage stage)noexcept {
 switch(stage){
 case Stage::Snapshot:return "snapshot";case Stage::First:return "first";
 case Stage::Next:return "next";case Stage::Limit:return "limit";
 case Stage::Complete:return "complete";case Stage::LoadLibrary:return "load-library";
 }return "unknown";
}
struct Win32Api {
 HANDLE open(DWORD pid){return CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid);}
 bool first(HANDLE h,MODULEENTRY32W& entry){return Module32FirstW(h,&entry)!=FALSE;}
 bool next(HANDLE h,MODULEENTRY32W& entry){return Module32NextW(h,&entry)!=FALSE;}
 DWORD error(){return GetLastError();}
 void close(HANDLE h){CloseHandle(h);}
 void pause(){Sleep(20);}
};
// Toolhelp can report ERROR_BAD_LENGTH while the process loader changes its
// module list. Reopen the entire snapshot; never publish a partial enumeration.
// The eight-attempt budget applies across snapshot, first and next failures.
template<class Api> Outcome snapshot(DWORD pid,std::vector<Module>& out,Api& api) {
 out.clear();
 for(unsigned attempt=1;attempt<=8;++attempt){
  Outcome result={ERROR_SUCCESS,Stage::Snapshot,attempt};
  {
   const HANDLE handle=api.open(pid);
   if(handle==INVALID_HANDLE_VALUE)result.error=api.error();
   else {
    struct Close {Api& api;HANDLE handle;~Close(){api.close(handle);}} close={api,handle};
    MODULEENTRY32W entry={};entry.dwSize=sizeof entry;
    std::vector<Module> complete;
    if(!api.first(handle,entry)){result.error=api.error();result.stage=Stage::First;}
    else for(;;){
     if(complete.size()>=1024){result.error=ERROR_BUFFER_OVERFLOW;result.stage=Stage::Limit;break;}
     complete.push_back({reinterpret_cast<DWORD>(entry.modBaseAddr),entry.modBaseSize,entry.szModule,entry.szExePath});
     if(api.next(handle,entry))continue;
     result.error=api.error();result.stage=Stage::Next;
     if(result.error==ERROR_NO_MORE_FILES){out.swap(complete);return {ERROR_SUCCESS,Stage::Complete,attempt};}
     break;
    }
   }
  } // close the failed snapshot before sleeping or reopening it
  if(result.error!=ERROR_BAD_LENGTH||attempt==8)return result;
  api.pause();
 }
 return {ERROR_BAD_LENGTH,Stage::Snapshot,8};
}
// Only enumeration is retryable after a known completed LoadLibrary call.
// Keeping this sequence shared lets the fixture prove load is invoked once.
template<class Load,class Api> Outcome loadOnceAndSnapshot(DWORD pid,std::vector<Module>& out,DWORD& loaded,Load& load,Api& api) {
 out.clear();loaded=0;
 const DWORD error=load(loaded);
 if(error||!loaded)return {error?error:ERROR_DLL_INIT_FAILED,Stage::LoadLibrary,0};
 return snapshot(pid,out,api);
}
}
