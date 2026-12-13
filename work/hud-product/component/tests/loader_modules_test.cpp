#include "../src/loader_modules.hpp"
#include <cassert>
#include <cstdio>
#include <cwchar>
using namespace hud_loader_modules;
struct Plan {
 DWORD openError=0,firstError=0,nextError=0;size_t failAfter=0;
 std::vector<Module> modules;
};
static Module module(DWORD base,const wchar_t* name){return {base,0x1000,name,std::wstring(L"C:\\fixture\\")+name};}
static Plan list(unsigned n=3){Plan plan;for(unsigned i=0;i<n;++i)plan.modules.push_back(module(0x10000+0x1000*i,(std::to_wstring(i)+L".dll").c_str()));return plan;}
struct Fake {
 std::vector<Plan> plans;size_t attempt=0,pos=0;DWORD last=0;
 unsigned opened=0,closed=0,waited=0,live=0;
 const std::vector<Module>* published=nullptr;
 HANDLE open(DWORD pid){assert(pid==123&&live==0);if(published)assert(published->empty());assert(attempt<plans.size());
  const auto& p=plans[attempt++];last=p.openError;pos=0;
  if(last)return INVALID_HANDLE_VALUE;++opened;++live;return reinterpret_cast<HANDLE>(attempt);
 }
 void fill(MODULEENTRY32W& e){const auto& m=plans[attempt-1].modules[pos];e.modBaseAddr=reinterpret_cast<BYTE*>(m.base);e.modBaseSize=m.size;
  assert(m.name.size()<MAX_MODULE_NAME32&&m.path.size()<MAX_PATH);wcscpy_s(e.szModule,m.name.c_str());wcscpy_s(e.szExePath,m.path.c_str());
 }
 bool first(HANDLE h,MODULEENTRY32W& e){assert(h==reinterpret_cast<HANDLE>(attempt)&&live==1&&e.dwSize==sizeof e);
  last=plans[attempt-1].firstError;if(last)return false;
  if(plans[attempt-1].modules.empty()){last=ERROR_NO_MORE_FILES;return false;}fill(e);return true;
 }
 bool next(HANDLE h,MODULEENTRY32W& e){assert(h==reinterpret_cast<HANDLE>(attempt)&&live==1);const auto& p=plans[attempt-1];
  if(p.nextError&&pos+1==p.failAfter){last=p.nextError;return false;}
  if(++pos==p.modules.size()){last=ERROR_NO_MORE_FILES;return false;}fill(e);return true;
 }
 DWORD error(){return last;}
 void close(HANDLE h){assert(h==reinterpret_cast<HANDLE>(attempt)&&live==1);++closed;--live;last=ERROR_INVALID_HANDLE;}
 void pause(){assert(live==0);if(published)assert(published->empty());++waited;}
};
static unsigned scenarios=0;
static Outcome run(Fake& f,std::vector<Module>& out){f.published=&out;const auto result=snapshot(123,out,f);assert(f.live==0&&f.opened==f.closed);++scenarios;return result;}
static void complete(){
 std::vector<Module> out{module(1,L"stale.dll")};Fake f;f.plans={list()};const auto r=run(f,out);
 assert(!r.error&&r.stage==Stage::Complete&&r.attempts==1&&out.size()==3&&!f.waited);
 for(unsigned i=0;i<3;++i){assert(out[i].base==0x10000+0x1000*i);assert(out[i].name==std::to_wstring(i)+L".dll");assert(out[i].path==L"C:\\fixture\\"+out[i].name);}
}
static void retries(){
 for(Stage stage:{Stage::Snapshot,Stage::First,Stage::Next}){
  Plan failure=list();if(stage==Stage::Snapshot)failure.openError=ERROR_BAD_LENGTH;
  else if(stage==Stage::First)failure.firstError=ERROR_BAD_LENGTH;
  else {failure.nextError=ERROR_BAD_LENGTH;failure.failAfter=2;}
  Plan recovered=list(2);recovered.modules[0]=module(0x50000,L"fresh.dll");
  Fake f;f.plans={failure,recovered};std::vector<Module> out;const auto r=run(f,out);
  assert(!r.error&&r.attempts==2&&out.size()==2&&out[0].base==0x50000&&f.waited==1);
 }
 // One shared budget, even when the failure migrates across API phases.
 Plan a=list(),b=list(),c=list();a.openError=ERROR_BAD_LENGTH;b.firstError=ERROR_BAD_LENGTH;c.nextError=ERROR_BAD_LENGTH;c.failAfter=1;
 Fake f;f.plans={a,b,c,list()};std::vector<Module> out;const auto r=run(f,out);assert(!r.error&&r.attempts==4&&f.waited==3&&f.closed==3);
}
static void exhausted(){
 for(Stage stage:{Stage::Snapshot,Stage::First,Stage::Next}){
  Plan failure=list();if(stage==Stage::Snapshot)failure.openError=ERROR_BAD_LENGTH;
  else if(stage==Stage::First)failure.firstError=ERROR_BAD_LENGTH;
  else {failure.nextError=ERROR_BAD_LENGTH;failure.failAfter=2;}
  Fake f;f.plans.assign(8,failure);std::vector<Module> out;const auto r=run(f,out);
  assert(r.error==ERROR_BAD_LENGTH&&r.stage==stage&&r.attempts==8&&f.waited==7&&out.empty());
 }
 // Seven next failures do not give a later snapshot failure a fresh budget.
 Plan next=list();next.nextError=ERROR_BAD_LENGTH;next.failAfter=1;Plan open=list();open.openError=ERROR_BAD_LENGTH;
 Fake f;f.plans.assign(7,next);f.plans.push_back(open);std::vector<Module> out;const auto r=run(f,out);
 assert(r.error==ERROR_BAD_LENGTH&&r.stage==Stage::Snapshot&&r.attempts==8&&f.closed==7&&f.waited==7);
}
static void nonretry(){
 for(Stage stage:{Stage::Snapshot,Stage::First,Stage::Next}){
  const DWORD error=stage==Stage::Snapshot?ERROR_ACCESS_DENIED:stage==Stage::First?ERROR_NO_MORE_FILES:ERROR_PARTIAL_COPY;
  Plan p=list();if(stage==Stage::Snapshot)p.openError=error;else if(stage==Stage::First)p.firstError=error;else {p.nextError=error;p.failAfter=1;}
  Fake f;f.plans={p};std::vector<Module> out;const auto r=run(f,out);assert(r.error==error&&r.stage==stage&&r.attempts==1&&!f.waited&&out.empty());
 }
 for(unsigned count:{1024u,1025u}){Fake f;f.plans={list(count)};std::vector<Module> out;const auto r=run(f,out);
  if(count==1024)assert(!r.error&&out.size()==1024);else assert(r.error==ERROR_BUFFER_OVERFLOW&&r.stage==Stage::Limit&&out.empty());assert(!f.waited);
 }
}
static void loadOnlyOnce(){
 Plan bad=list();bad.nextError=ERROR_BAD_LENGTH;bad.failAfter=1;
 for(bool exhaust:{false,true}){Fake f;f.plans.assign(exhaust?8:2,bad);if(!exhaust)f.plans.push_back(list());
  std::vector<Module> out;f.published=&out;DWORD loaded=0;unsigned loads=0;
  auto load=[&](DWORD& base){++loads;base=0x10000;return DWORD(ERROR_SUCCESS);};
  const auto r=loadOnceAndSnapshot(123,out,loaded,load,f);assert(loads==1&&loaded==0x10000&&f.opened==f.closed&&!f.live);
  if(exhaust)assert(r.error==ERROR_BAD_LENGTH&&r.attempts==8&&out.empty());else assert(!r.error&&r.attempts==3&&out.size()==3);++scenarios;
 }
 for(DWORD error:{DWORD(ERROR_ACCESS_DENIED),DWORD(ERROR_SUCCESS)}){Fake f;std::vector<Module> out{module(1,L"stale.dll")};DWORD loaded=123;unsigned loads=0;
  auto load=[&](DWORD& base){++loads;base=0;return error;};const auto r=loadOnceAndSnapshot(123,out,loaded,load,f);
  assert(loads==1&&!f.attempt&&out.empty()&&!loaded&&r.stage==Stage::LoadLibrary&&r.attempts==0);
  assert(r.error==(error?error:ERROR_DLL_INIT_FAILED));++scenarios;
 }
}
static void ownProcessProbe(){
 // Read-only Toolhelp enumeration of this fixture process. No process handle,
 // loader command, remote thread, injection, or BF2 access is used.
 Win32Api api;std::vector<Module> out;const auto r=snapshot(GetCurrentProcessId(),out,api);
 assert(!r.error&&r.stage==Stage::Complete&&!out.empty());
 bool self=false,kernel=false;const DWORD base=reinterpret_cast<DWORD>(GetModuleHandleW(nullptr));
 for(const auto& m:out){if(m.base==base)self=true;if(!_wcsicmp(m.name.c_str(),L"KERNEL32.dll"))kernel=true;assert(m.base&&m.size&&!m.name.empty()&&!m.path.empty());}
 assert(self&&kernel);++scenarios;
}
int main(){complete();retries();exhausted();nonretry();loadOnlyOnce();ownProcessProbe();
 std::printf("PASS loader module snapshots: %u API-fake/own-process scenarios; shared eight-attempt budget, complete-only publish, raw errors/phases, cleanup, LoadLibrary once\n",scenarios);
}
