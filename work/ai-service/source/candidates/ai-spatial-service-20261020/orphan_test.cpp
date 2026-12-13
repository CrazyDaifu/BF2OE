#include "spatial_service.h"
#include <tlhelp32.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace aispatial;
static void check(bool ok,const char* m) { if(!ok) throw std::runtime_error(m); }
static uint64_t creation(HANDLE h) {
 FILETIME a,b,c,d; check(GetProcessTimes(h,&a,&b,&c,&d)!=0,"process identity time");
 return (uint64_t(a.dwHighDateTime)<<32)|a.dwLowDateTime;
}
struct Receipt { uint32_t magic,pid; uint64_t created; };
static_assert(sizeof(Receipt)==16,"receipt wire");
static int owned_host(const wchar_t* receiptPath,const wchar_t* workerPath) {
 Service service; service.init(Mode::Process,workerPath);
 const uint64_t ownCreated=creation(GetCurrentProcess());
 HANDLE list=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0); check(list!=INVALID_HANDLE_VALUE,"process snapshot");
 PROCESSENTRY32W row{}; row.dwSize=sizeof(row); Receipt receipt{};
 for(BOOL more=Process32FirstW(list,&row);more;more=Process32NextW(list,&row)) {
  if(row.th32ParentProcessID!=GetCurrentProcessId()) continue;
  HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,row.th32ProcessID); if(!h) continue;
  wchar_t image[32768]; DWORD n=32768;
  if(QueryFullProcessImageNameW(h,0,image,&n) && std::wstring(image)==workerPath) {
   uint64_t started=creation(h);
   if(started>=ownCreated) { check(!receipt.pid,"ambiguous owned worker"); receipt={0x4a4f4231,row.th32ProcessID,started}; }
  }
  CloseHandle(h);
 }
 CloseHandle(list); check(receipt.pid!=0,"locate own exact worker");
 std::ofstream out(receiptPath,std::ios::binary|std::ios::trunc); out.write(reinterpret_cast<const char*>(&receipt),sizeof(receipt)); out.close(); check(bool(out),"receipt write");
 Sleep(INFINITE); return 0;
}
int wmain(int argc,wchar_t** argv) {
 HANDLE host=nullptr, child=nullptr; bool childIdentified=false; std::wstring receiptPath;
 try {
  if(argc==4 && std::wstring(argv[1])==L"--owned-host") return owned_host(argv[2],argv[3]);
  check(argc==1,"orphan_test has no public arguments");
  wchar_t image[32768]; check(GetModuleFileNameW(nullptr,image,32768)!=0,"test exe path");
  std::wstring path(image),workerPath=path.substr(0,path.find_last_of(L"\\/")+1)+L"spatial_worker.exe";
  wchar_t directory[MAX_PATH],file[MAX_PATH]; check(GetTempPathW(MAX_PATH,directory)!=0 && GetTempFileNameW(directory,L"b2j",0,file)!=0,"test receipt path"); receiptPath=file;
  std::wstring cmd=L"\""+path+L"\" --owned-host \""+receiptPath+L"\" \""+workerPath+L"\"";
  STARTUPINFOW si{}; si.cb=sizeof(si); PROCESS_INFORMATION pi{};
  check(CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)!=0,"start owned test host");
  host=pi.hProcess; CloseHandle(pi.hThread); const uint64_t hostCreated=creation(host);
  Receipt receipt{}; const ULONGLONG deadline=GetTickCount64()+5000;
  for(;;) {
   { std::ifstream input(receiptPath,std::ios::binary); input.read(reinterpret_cast<char*>(&receipt),sizeof(receipt)); if(input && receipt.magic==0x4a4f4231) break; }
   check(GetTickCount64()<deadline && WaitForSingleObject(host,0)==WAIT_TIMEOUT,"owned host receipt timeout"); Sleep(10);
  }
  child=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_TERMINATE,FALSE,receipt.pid); check(child!=nullptr,"open recorded own child");
  check(creation(child)==receipt.created && receipt.created>=hostCreated,"child PID and creation identity"); childIdentified=true;
  check(WaitForSingleObject(child,0)==WAIT_TIMEOUT,"child initially alive");
  check(TerminateProcess(host,91)!=0 && WaitForSingleObject(host,2000)==WAIT_OBJECT_0,"force own host exit");
  check(WaitForSingleObject(child,3000)==WAIT_OBJECT_0,"worker must die with host job handle");
  DWORD exitCode=0; check(GetExitCodeProcess(child,&exitCode)!=0,"child exit status");
  std::cout << "{\"scope\":\"OFFLINE_OWNED_PROCESS_LIFETIME\",\"passed\":true,\"host_pid\":" << pi.dwProcessId << ",\"host_created_filetime\":" << hostCreated << ",\"worker_pid\":" << receipt.pid << ",\"worker_created_filetime\":" << receipt.created << ",\"worker_exit_code\":" << exitCode << ",\"identity_checked\":true,\"engine_apply\":false}\n";
  CloseHandle(child); CloseHandle(host); DeleteFileW(receiptPath.c_str()); return 0;
 } catch(const std::exception& e) {
  // These handles refer only to processes this test started and identity-checked.
  if(host) { TerminateProcess(host,92); WaitForSingleObject(host,2000); CloseHandle(host); }
  if(child) { if(childIdentified && WaitForSingleObject(child,0)==WAIT_TIMEOUT) { TerminateProcess(child,92); WaitForSingleObject(child,2000); } CloseHandle(child); }
  if(!receiptPath.empty()) DeleteFileW(receiptPath.c_str());
  std::cerr << e.what() << "\n"; return 1;
 }
}
