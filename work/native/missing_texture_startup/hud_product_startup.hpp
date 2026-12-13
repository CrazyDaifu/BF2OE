#pragma once
// Included inside the existing permanent-image startup namespace. No imports,
// STL, CRT, DLL loading or transaction worker code is added to /NODEFAULTLIB.
struct HudProductArtifactIdentity {DWORD magic,version,bytes,dllBytes,loaderBytes;BYTE dllSha[32],loaderSha[32];};
extern "C" HudProductArtifactIdentity HudProductArtifacts;
struct HudProductStartupTrace {DWORD magic,version,state,error,loaderPid;};
extern "C" __declspec(dllexport) HudProductStartupTrace HudProductStartup={0x31534848u,1,0,0,0};
static volatile LONG hudProductOnce;
static WCHAR hudProductExe[32768],hudProductDll[32768],hudProductCommand[32768];
static void hudZero(void* p,DWORD bytes){volatile BYTE* b=static_cast<volatile BYTE*>(p);for(DWORD i=0;i<bytes;++i)b[i]=0;}
static bool hudAppend(WCHAR* out,DWORD& n,const WCHAR* text){for(DWORD i=0;text[i];++i){if(n>=32766)return false;out[n++]=text[i];}out[n]=0;return true;}
static bool hudNumber(WCHAR* out,DWORD& n,ULONGLONG value){
 WCHAR rev[24];DWORD k=0,hi=DWORD(value>>32),lo=DWORD(value);
 do{DWORD rem=0,limbs[4]={hi>>16,hi&65535,lo>>16,lo&65535},q[4];
  for(DWORD i=0;i<4;++i){DWORD part=rem*65536+limbs[i];q[i]=part/10;rem=part-q[i]*10;}
  rev[k++]=WCHAR(L'0'+rem);hi=(q[0]<<16)|q[1];lo=(q[2]<<16)|q[3];
 }while(hi||lo);
 while(k){if(n>=32766)return false;out[n++]=rev[--k];}out[n]=0;return true;
}
static HANDLE hudPin(const WCHAR* path,DWORD bytes,const BYTE* digest,DWORD& failure){
 const auto& o=context.ai;failure=ERROR_REVISION_MISMATCH;
 if(!bytes)return INVALID_HANDLE_VALUE;
 if(!o.createFile||!o.fileInformation||!o.readFile||!o.closeHandle){failure=ERROR_PROC_NOT_FOUND;return INVALID_HANDLE_VALUE;}
 HANDLE f=o.createFile(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE){failure=context.platform.GetLastError();if(!failure)failure=ERROR_OPEN_FAILED;return f;}
 BY_HANDLE_FILE_INFORMATION info;hudZero(&info,sizeof info);bool ok=o.fileInformation(f,&info)!=FALSE;
 if(!ok){failure=context.platform.GetLastError();if(!failure)failure=ERROR_READ_FAULT;}
 else if(info.nFileSizeHigh||info.nFileSizeLow!=bytes){failure=ERROR_REVISION_MISMATCH;ok=false;}
 bf2oe_ai_route::Sha256 h;h.initialize();BYTE buf[1024],actual[32];DWORD remaining=bytes;
 while(ok&&remaining){DWORD got=0,want=remaining>sizeof buf?sizeof buf:remaining;
  if(!o.readFile(f,buf,want,&got,nullptr)){failure=context.platform.GetLastError();if(!failure)failure=ERROR_READ_FAULT;ok=false;}
  else if(got!=want){failure=ERROR_READ_FAULT;ok=false;}
  else{h.update(buf,got);remaining-=got;}}
 h.finish(actual);if(ok)for(DWORD i=0;i<32;++i)if(actual[i]!=digest[i]){failure=ERROR_REVISION_MISMATCH;ok=false;}
 if(!ok){o.closeHandle(f);return INVALID_HANDLE_VALUE;}failure=ERROR_SUCCESS;return f;
}
static DWORD WINAPI hudProductWorker(void*){
 HMODULE kernel=context.module("kernel32.dll");
 auto create=reinterpret_cast<decltype(&::CreateProcessW)>(context.procedure(kernel,"CreateProcessW"));
 auto times=reinterpret_cast<decltype(&::GetProcessTimes)>(context.procedure(kernel,"GetProcessTimes"));
 auto wait=reinterpret_cast<decltype(&::WaitForSingleObject)>(context.procedure(kernel,"WaitForSingleObject"));
 auto code=reinterpret_cast<decltype(&::GetExitCodeProcess)>(context.procedure(kernel,"GetExitCodeProcess"));
 DWORD error=ERROR_PROC_NOT_FOUND;HANDLE exe=INVALID_HANDLE_VALUE,dll=INVALID_HANDLE_VALUE;
 const char* failureStage="HUD product stage=resolve-apis";bool childObserved=false,childLogUnavailable=false;DWORD childExitCode=0,childPid=0;
 if(create&&times&&wait&&code&&context.ai.processId&&BF2OEHudProductMode()==2){
  DWORD n=context.platform.GetModuleFileNameW(context.mainModule,hudProductExe,32768);
  if(n&&n<32768){while(n&&hudProductExe[n-1]!=L'\\'&&hudProductExe[n-1]!=L'/')--n;
   DWORD d=n;for(DWORD i=0;i<n;++i)hudProductDll[i]=hudProductExe[i];hudProductDll[d]=0;hudProductExe[n]=0;
   if(hudAppend(hudProductExe,n,L"BF2OE\\bin\\hud\\HudCorrectiveLoader.exe")&&hudAppend(hudProductDll,d,L"BF2OE\\bin\\hud\\HudCorrective.dll")){
    const auto& a=HudProductArtifacts;
    error=ERROR_REVISION_MISMATCH;failureStage="HUD product stage=artifact-metadata";
    if(a.magic==0x31414448u&&a.version==1&&a.bytes==sizeof a){
     failureStage="HUD product stage=loader-validation";exe=hudPin(hudProductExe,a.loaderBytes,a.loaderSha,error);
     if(exe!=INVALID_HANDLE_VALUE){failureStage="HUD product stage=dll-validation";dll=hudPin(hudProductDll,a.dllBytes,a.dllSha,error);}
    }
    if(exe!=INVALID_HANDLE_VALUE&&dll!=INVALID_HANDLE_VALUE){
     FILETIME c={},e={},k={},u={};DWORD at=0;const bool identity=times(reinterpret_cast<HANDLE>(-1),&c,&e,&k,&u)!=FALSE;
     ULONGLONG tick=(ULONGLONG(c.dwHighDateTime)<<32)|c.dwLowDateTime;
     bool command=identity&&hudAppend(hudProductCommand,at,L"\"")&&hudAppend(hudProductCommand,at,hudProductExe)&&hudAppend(hudProductCommand,at,L"\" --product --pid ")&&hudNumber(hudProductCommand,at,context.ai.processId())&&hudAppend(hudProductCommand,at,L" --creation ")&&hudNumber(hudProductCommand,at,tick)&&hudAppend(hudProductCommand,at,L" --dll \"")&&hudAppend(hudProductCommand,at,hudProductDll)&&hudAppend(hudProductCommand,at,L"\" --install --corrective");
     STARTUPINFOW si;PROCESS_INFORMATION pi;hudZero(&si,sizeof si);hudZero(&pi,sizeof pi);si.cb=sizeof si;
     if(!identity){error=context.platform.GetLastError();if(!error)error=ERROR_INVALID_DATA;failureStage="HUD product stage=target-process-times";}
     else if(!command){error=ERROR_INSUFFICIENT_BUFFER;failureStage="HUD product stage=build-child-command";}
     else if(create(hudProductExe,hudProductCommand,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)){
      HudProductStartup.loaderPid=pi.dwProcessId;HudProductStartup.state=2;context.platform.CloseHandle(pi.hThread);
      childPid=pi.dwProcessId;const DWORD waited=wait(pi.hProcess,INFINITE);DWORD exit=ERROR_GEN_FAILURE;
      if(waited!=WAIT_OBJECT_0){error=context.platform.GetLastError();if(!error)error=ERROR_GEN_FAILURE;failureStage="HUD product stage=wait-child";}
      else if(!code(pi.hProcess,&exit)){error=context.platform.GetLastError();if(!error)error=ERROR_GEN_FAILURE;failureStage="HUD product stage=query-child-exit-code";}
      else {
       childObserved=true;childExitCode=exit;
       const bool failed=(exit&static_cast<DWORD>(::bf2oe_hud_product_exit::OperationFailed))!=0;
       childLogUnavailable=(exit&static_cast<DWORD>(::bf2oe_hud_product_exit::LogUnavailable))!=0;
       const DWORD payload=exit&static_cast<DWORD>(::bf2oe_hud_product_exit::PayloadMask);
       if(failed){error=payload?payload:ERROR_GEN_FAILURE;failureStage="HUD product stage=child-operation-failed";}
       else if(childLogUnavailable&&exit==static_cast<DWORD>(::bf2oe_hud_product_exit::LogUnavailable))error=ERROR_SUCCESS;
       else if(exit){error=exit;failureStage="HUD product stage=unclassified-child-exit";}
       else error=ERROR_SUCCESS;
      }
      context.platform.CloseHandle(pi.hProcess);
     }else{error=context.platform.GetLastError();failureStage="HUD product stage=create-process";}
    }
    }else{error=ERROR_INSUFFICIENT_BUFFER;failureStage="HUD product stage=build-helper-paths";}
   }else{error=ERROR_BAD_PATHNAME;failureStage="HUD product stage=game-module-path";}
  }else failureStage="HUD product stage=required-apis-or-process-id";
 if(exe!=INVALID_HANDLE_VALUE)context.ai.closeHandle(exe);if(dll!=INVALID_HANDLE_VALUE)context.ai.closeHandle(dll);
 HudProductStartup.error=error;HudProductStartup.state=error?4:3;
 if(childObserved)diagnosticChildExit(childPid,childExitCode,childLogUnavailable);
 if(childLogUnavailable)diagnostic("HUD product stage=diagnostic-log-unavailable; operation was not blocked",ERROR_SUCCESS);
 if(error)diagnostic(failureStage,error);
 else if(!childObserved)diagnostic("HUD product stage=not-requested",ERROR_SUCCESS);
 else if(!childLogUnavailable)diagnostic("HUD product install completed; visual acceptance still pending",ERROR_SUCCESS);
 return error;
}
static void startHudProduct(){
 if(BF2OEHudProductMode()!=2||_InterlockedCompareExchange(&hudProductOnce,1,0)!=0)return;
 HudProductStartup.state=1;
 HANDLE worker=context.platform.CreateThread(nullptr,0,hudProductWorker,nullptr,0,nullptr);
 if(worker)context.platform.CloseHandle(worker);else{HudProductStartup.state=4;HudProductStartup.error=context.platform.GetLastError();diagnostic("HUD product worker creation failed",HudProductStartup.error);}
}
