#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <vector>
#include <stdexcept>
#include <cmath>
#pragma comment(lib,"dbghelp.lib")
static_assert(sizeof(void*)==4,"Build x86");
static std::string out, stopFile;
static unsigned records=0;
static std::string esc(const char* p){int wn=MultiByteToWideChar(CP_ACP,0,p,-1,nullptr,0);std::vector<wchar_t>w(wn);MultiByteToWideChar(CP_ACP,0,p,-1,w.data(),wn);int un=WideCharToMultiByte(CP_UTF8,0,w.data(),wn,nullptr,0,nullptr,nullptr);std::vector<char>u(un);WideCharToMultiByte(CP_UTF8,0,w.data(),wn,u.data(),un,nullptr,nullptr);p=u.data();std::ostringstream s;s<<'"';for(;*p;p++){unsigned char c=*p;if(c=='"'||c=='\\')s<<'\\'<<c;else if(c<32)s<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<(unsigned)c;else s<<c;}s<<'"';return s.str();}
static unsigned long long birth(HANDLE h){FILETIME a,b,c,d;if(!GetProcessTimes(h,&a,&b,&c,&d))throw std::runtime_error("GetProcessTimes failed");return ((unsigned long long)a.dwHighDateTime<<32)|a.dwLowDateTime;}
static void save(const std::string& path,const std::string& text){std::ofstream f(path,std::ios::binary);f<<text;if(!f)throw std::runtime_error("JSON write failed");}
static void mem(std::ostringstream& s,HANDLE process,DWORD addr,size_t size){std::vector<unsigned char>b(size);SIZE_T n=0;BOOL ok=ReadProcessMemory(process,(void*)addr,b.data(),size,&n);s<<"{\"address\":"<<addr<<",\"requested\":"<<size<<",\"read_ok\":"<<(ok?"true":"false")<<",\"win32\":"<<(ok?0:GetLastError())<<",\"bytes\":"<<n<<",\"hex\":\"";for(SIZE_T i=0;i<n;i++)s<<std::hex<<std::setw(2)<<std::setfill('0')<<(unsigned)b[i];s<<std::dec<<"\"}";}
static void record(HANDLE process,const DEBUG_EVENT& ev){
 const auto& x=ev.u.Exception;HANDLE th=OpenThread(THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,ev.dwThreadId);CONTEXT c={};c.ContextFlags=CONTEXT_FULL|CONTEXT_FLOATING_POINT|CONTEXT_EXTENDED_REGISTERS;BOOL got=th&&GetThreadContext(th,&c);DWORD contextError=got?0:GetLastError();if(th)CloseHandle(th);
 std::string stem=out+"\\exception_"+std::to_string(++records)+(x.dwFirstChance?"_first":"_second");
 std::ostringstream s;s<<"{\"pid\":"<<ev.dwProcessId<<",\"tid\":"<<ev.dwThreadId<<",\"first_chance\":"<<(x.dwFirstChance?"true":"false")<<",\"code\":"<<x.ExceptionRecord.ExceptionCode<<",\"flags\":"<<x.ExceptionRecord.ExceptionFlags<<",\"address\":"<<(DWORD)x.ExceptionRecord.ExceptionAddress<<",\"information\":[";
 for(DWORD i=0;i<x.ExceptionRecord.NumberParameters&&i<EXCEPTION_MAXIMUM_PARAMETERS;i++){if(i)s<<',';s<<x.ExceptionRecord.ExceptionInformation[i];}s<<"],\"context_ok\":"<<(got?"true":"false")<<",\"context_error\":"<<contextError<<",\"registers\":{";
 #define REG(r) s<<"\"" #r "\":"<<c.r
 REG(Eip);s<<',';REG(Esp);s<<',';REG(Ebp);s<<',';REG(Eax);s<<',';REG(Ebx);s<<',';REG(Ecx);s<<',';REG(Edx);s<<',';REG(Esi);s<<',';REG(Edi);s<<',';REG(EFlags);s<<"},\"stack\":";mem(s,process,c.Esp,4096);s<<",\"register_memory\":[";
 DWORD regs[]={c.Eip,c.Ebp,c.Eax,c.Ebx,c.Ecx,c.Edx,c.Esi,c.Edi};for(unsigned i=0;i<8;i++){if(i)s<<',';mem(s,process,regs[i],(i==1||i==6||i==7)?512:64);}s<<"],\"modules\":[";
 HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,ev.dwProcessId);bool first=true;DWORD moduleError=0;if(snap!=INVALID_HANDLE_VALUE){MODULEENTRY32 m={sizeof(m)};if(Module32First(snap,&m))do{if(!first)s<<',';first=false;s<<"{\"name\":"<<esc(m.szModule)<<",\"path\":"<<esc(m.szExePath)<<",\"base\":"<<(DWORD)m.modBaseAddr<<",\"size\":"<<m.modBaseSize<<'}';}while(Module32Next(snap,&m));else moduleError=GetLastError();CloseHandle(snap);}else moduleError=GetLastError();s<<"],\"module_error\":"<<moduleError;
 if(!x.dwFirstChance){HANDLE dump=CreateFileA((stem+".dmp").c_str(),GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);BOOL ok=FALSE;DWORD error=0;if(dump!=INVALID_HANDLE_VALUE){EXCEPTION_RECORD er=x.ExceptionRecord;EXCEPTION_POINTERS ep={&er,&c};MINIDUMP_EXCEPTION_INFORMATION ei={ev.dwThreadId,&ep,FALSE};ok=MiniDumpWriteDump(process,ev.dwProcessId,dump,(MINIDUMP_TYPE)(MiniDumpNormal|MiniDumpWithThreadInfo|MiniDumpWithUnloadedModules),got?&ei:nullptr,nullptr,nullptr);error=ok?0:GetLastError();CloseHandle(dump);}else error=GetLastError();s<<",\"dump_client_pointers\":false,\"dump_ok\":"<<(ok?"true":"false")<<",\"dump_error\":"<<error;}
 s<<"}\n";save(stem+".json",s.str());if(got){std::ofstream raw(stem+".context.bin",std::ios::binary);raw.write((const char*)&c,sizeof(c));if(!raw)throw std::runtime_error("context write failed");}
}
int main(int argc,char**argv){DWORD pid=0;unsigned long long expected=0;double seconds=60;for(int i=1;i<argc;i++){std::string a=argv[i];if(i+1>=argc)return 2;const char*v=argv[++i];if(a=="--pid")pid=strtoul(v,0,10);else if((a=="--creation-ticks"||a=="--ticks"))expected=_strtoui64(v,0,10);else if(a=="--seconds")seconds=strtod(v,0);else if(a=="--out")out=v;else if(a=="--stop-file")stopFile=v;else return 2;}if(!pid||!expected||out.empty()||!std::isfinite(seconds)||seconds<=0||seconds>180)return 2;
 HANDLE process=OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid);if(!process){fprintf(stderr,"OpenProcess %lu\n",GetLastError());return 3;}bool attached=false,exited=false,initial=false,initialExited=false;DWORD initialThread=0;int result=0;std::string reason="timeout";
 try{if(birth(process)!=expected)throw std::runtime_error("creation FILETIME mismatch");if(!CreateDirectoryA(out.c_str(),0)&&GetLastError()!=ERROR_ALREADY_EXISTS)throw std::runtime_error("output directory unavailable");if(GetFileAttributesA((out+"\\READY.json").c_str())!=INVALID_FILE_ATTRIBUTES)throw std::runtime_error("output already contains READY.json");if(!DebugActiveProcess(pid))throw std::runtime_error("DebugActiveProcess failed (another debugger or permissions)");attached=true;if(!DebugSetProcessKillOnExit(FALSE))throw std::runtime_error("DebugSetProcessKillOnExit failed");if(birth(process)!=expected)throw std::runtime_error("creation FILETIME changed");ULONGLONG start=GetTickCount64(),drainStart=0;
 while(true){bool stop=GetTickCount64()-start>=(ULONGLONG)(seconds*1000);if(!stopFile.empty()&&GetFileAttributesA(stopFile.c_str())!=INVALID_FILE_ATTRIBUTES){reason="stop_file";stop=true;}if(stop&&!drainStart)drainStart=GetTickCount64();if(drainStart&&GetTickCount64()-drainStart>=2000)break;DEBUG_EVENT e={};if(!WaitForDebugEvent(&e,100)){if(GetLastError()==ERROR_SEM_TIMEOUT){if(stop&&GetTickCount64()-drainStart>=500)break;continue;}throw std::runtime_error("WaitForDebugEvent failed");}DWORD status=DBG_CONTINUE;
 if(e.dwDebugEventCode==EXCEPTION_DEBUG_EVENT){status=DBG_EXCEPTION_NOT_HANDLED;if(!initial&&e.u.Exception.dwFirstChance&&e.u.Exception.ExceptionRecord.ExceptionCode==EXCEPTION_BREAKPOINT){initial=true;initialThread=e.dwThreadId;status=DBG_CONTINUE;}else if(e.u.Exception.ExceptionRecord.ExceptionCode==EXCEPTION_ACCESS_VIOLATION){try{record(process,e);}catch(const std::exception&x){fprintf(stderr,"record failed: %s\n",x.what());result=4;reason="record_error";}}}
 if(e.dwDebugEventCode==CREATE_PROCESS_DEBUG_EVENT){if(e.u.CreateProcessInfo.hFile)CloseHandle(e.u.CreateProcessInfo.hFile);if(e.u.CreateProcessInfo.hThread)CloseHandle(e.u.CreateProcessInfo.hThread);if(e.u.CreateProcessInfo.hProcess)CloseHandle(e.u.CreateProcessInfo.hProcess);}
 if(e.dwDebugEventCode==CREATE_THREAD_DEBUG_EVENT&&e.u.CreateThread.hThread)CloseHandle(e.u.CreateThread.hThread);
 if(e.dwDebugEventCode==LOAD_DLL_DEBUG_EVENT&&e.u.LoadDll.hFile)CloseHandle(e.u.LoadDll.hFile);
 if(e.dwDebugEventCode==EXIT_THREAD_DEBUG_EVENT&&e.dwThreadId==initialThread)initialExited=true;
 if(e.dwDebugEventCode==EXIT_PROCESS_DEBUG_EVENT){exited=true;reason="target_exit";}
 if(!ContinueDebugEvent(e.dwProcessId,e.dwThreadId,status))throw std::runtime_error("ContinueDebugEvent failed");if(initialExited&&!exited&&!result&&GetFileAttributesA((out+"\\READY.json").c_str())==INVALID_FILE_ATTRIBUTES){save(out+"\\READY.json","{\"ready\":true}\n");printf("READY pid=%lu creation_ticks=%llu\n",pid,expected);fflush(stdout);start=GetTickCount64();}if(exited||result)break;
 }
 }catch(const std::exception&e){fprintf(stderr,"capture: %s win32=%lu\n",e.what(),GetLastError());result=5;reason=e.what();}
 BOOL detached=TRUE;DWORD detachError=0;if(attached&&!exited){for(unsigned attempt=0;attempt<20;attempt++){detached=DebugActiveProcessStop(pid);if(detached||GetLastError()!=ERROR_ACCESS_DENIED)break;Sleep(50);}if(!detached){detachError=GetLastError();result=6;}}
 try{std::ostringstream s;s<<"{\"pid\":"<<pid<<",\"creation_ticks\":\""<<expected<<"\",\"reason\":"<<esc(reason.c_str())<<",\"records\":"<<records<<",\"target_exited\":"<<(exited?"true":"false")<<",\"detach_ok\":"<<(detached?"true":"false")<<",\"detach_error\":"<<detachError<<",\"exit_code\":"<<result<<"}\n";save(out+"\\CAPTURE.json",s.str());save(out+"\\DETACHED.json",s.str());if(result)save(out+"\\ERROR.json",s.str());}catch(...){result=7;}CloseHandle(process);return result;
}







