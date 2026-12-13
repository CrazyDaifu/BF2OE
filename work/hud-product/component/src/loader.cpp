#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <errno.h>
#include <io.h>
#include <vector>
#include <string>
#include <string.h>
#include <algorithm>
#include "product_log_path.hpp"
#include "../../../native/missing_texture_startup/hud_product_exit_codes.hpp"
#include "preflight.hpp"
#include "diagnostic_api.hpp"
#include "loader_transaction.hpp"
#include "loader_image_checks.hpp"
#include "loader_modules.hpp"
#include "product_binding.hpp"
#if defined(HUD_PRODUCT_DLL_IDENTITY_HEADER)
#include HUD_PRODUCT_DLL_IDENTITY_HEADER
#endif
#include "loader_header_checks.hpp"
#if !defined(_M_IX86)
#error Build loader as x86 /MT only
#endif
namespace {
static bool productBindingRequested=false;
static ULONGLONG productCreation=0;
static DWORD productPid=0;
static void SessionLog(const char* stage,int command,bool corrective,DWORD error=0){
 if(!productBindingRequested)return;
 SYSTEMTIME now={};GetSystemTime(&now);
 fprintf(stderr,"hud_product/v1 utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ pid=%lu creationTicks=%llu session=%lu_%llu loaderPid=%lu stage=%s command=%s correctiveRequested=%u win32=%lu\n",
  now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds,
  productPid,productCreation,productPid,productCreation,GetCurrentProcessId(),stage,
  command==0?"install":command==1?"status":"stop",unsigned(corrective),error);
}
DWORD Mismatch(const char* stage,DWORD lastError=GetLastError()){fprintf(stderr,"preflight_mismatch stage=%s win32=1306 last_error=%lu pid=%lu creationTicks=%llu loaderPid=%lu\n",stage,lastError,productPid,productCreation,GetCurrentProcessId());return ERROR_REVISION_MISMATCH;}
static void StageLog(const char* stage,DWORD error=0,DWORD result=0){
 fprintf(stderr,"hud_loader_stage/v1 pid=%lu creationTicks=%llu session=%lu_%llu loaderPid=%lu stage=%s win32=%lu result=%lu\n",
  productPid,productCreation,productPid,productCreation,GetCurrentProcessId(),stage,error,result);
}
static void ModuleLog(const char* stage,const hud_loader_modules::Outcome& outcome,size_t count){
 fprintf(stderr,"hud_loader_stage/v1 pid=%lu creationTicks=%llu session=%lu_%llu loaderPid=%lu stage=%s modulePhase=%s attempts=%u win32=%lu moduleCount=%zu\n",
  productPid,productCreation,productPid,productCreation,GetCurrentProcessId(),stage,hud_loader_modules::stageName(outcome.stage),outcome.attempts,outcome.error,count);
}
struct Handle { HANDLE h=nullptr; explicit Handle(HANDLE x=nullptr):h(x){} ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);} Handle(const Handle&)=delete; };
using Module=hud_loader_modules::Module;
// Toolhelp's MODULEENTRY32W stores the path in MAX_PATH characters. Resolve
// the few paths used for identity when the module is actually selected.
bool FullModulePath(HANDLE process,Module& module) {
 wchar_t path[32768];
 const DWORD length=GetModuleFileNameExW(process,reinterpret_cast<HMODULE>(module.base),path,32768);
 if(!length||length>=32768)return false;
 module.path.assign(path,length);
 return true;
}
DWORD Modules(DWORD pid,std::vector<Module>& out,const char* stage) {
 hud_loader_modules::Win32Api api;const auto result=hud_loader_modules::snapshot(pid,out,api);
 ModuleLog(stage,result,out.size());return result.error;
}
const Module* Named(const std::vector<Module>& ms,const wchar_t* name){const Module* found=nullptr;for(const auto& m:ms)if(!_wcsicmp(m.name.c_str(),name)){if(found)return nullptr;found=&m;}return found;}
bool SameHash(const wchar_t* a,const wchar_t* b){char x[65],y[65];return hud_preflight::HashFile(a,x)&&hud_preflight::HashFile(b,y)&&!strcmp(x,y);}
// Strict bounded PE32 parser. Never LoadLibraryEx the diagnostic DLL locally.
struct PE {
 Handle file; std::vector<BYTE> raw,image; IMAGE_NT_HEADERS32 nt={};
 bool Range(DWORD p,SIZE_T n)const{return p<=image.size()&&n<=image.size()-p;}
 bool Open(const wchar_t* path) {
  file.h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(file.h==INVALID_HANDLE_VALUE)return false;
  LARGE_INTEGER size={};DWORD n=0;if(!GetFileSizeEx(file.h,&size)||size.QuadPart<sizeof(IMAGE_DOS_HEADER)||size.QuadPart>64*1024*1024)return false;
  raw.resize(static_cast<size_t>(size.QuadPart));if(!ReadFile(file.h,raw.data(),static_cast<DWORD>(raw.size()),&n,nullptr)||n!=raw.size())return false;
  IMAGE_DOS_HEADER dos;memcpy(&dos,raw.data(),sizeof dos);
  if(dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||static_cast<size_t>(dos.e_lfanew)>raw.size()-sizeof nt)return false;
  memcpy(&nt,raw.data()+dos.e_lfanew,sizeof nt);
  if(nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER32)||nt.FileHeader.NumberOfSections>96||nt.OptionalHeader.NumberOfRvaAndSizes<=IMAGE_DIRECTORY_ENTRY_BASERELOC)return false;
  if(nt.OptionalHeader.SizeOfImage<4096||nt.OptionalHeader.SizeOfImage>64*1024*1024||nt.OptionalHeader.SizeOfHeaders>raw.size()||nt.OptionalHeader.SizeOfHeaders>nt.OptionalHeader.SizeOfImage)return false;
  image.resize(nt.OptionalHeader.SizeOfImage);memcpy(image.data(),raw.data(),nt.OptionalHeader.SizeOfHeaders);
  size_t table=static_cast<size_t>(dos.e_lfanew)+sizeof nt;
  if(table>raw.size()||nt.FileHeader.NumberOfSections>(raw.size()-table)/sizeof(IMAGE_SECTION_HEADER))return false;
  for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i){IMAGE_SECTION_HEADER s;memcpy(&s,raw.data()+table+i*sizeof s,sizeof s);if(s.PointerToRawData>raw.size()||s.SizeOfRawData>raw.size()-s.PointerToRawData||!Range(s.VirtualAddress,s.SizeOfRawData))return false;memcpy(image.data()+s.VirtualAddress,raw.data()+s.PointerToRawData,s.SizeOfRawData);}
  return true;
 }
 bool CString(DWORD p,const char*& s)const{if(!Range(p,1))return false;const char* b=reinterpret_cast<const char*>(image.data()+p);if(!memchr(b,0,image.size()-p))return false;s=b;return true;}
 DWORD Export(const char* name)const {
  const auto& d=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];if(!d.VirtualAddress||!Range(d.VirtualAddress,d.Size)||d.Size<sizeof(IMAGE_EXPORT_DIRECTORY))return 0;
  IMAGE_EXPORT_DIRECTORY e;memcpy(&e,image.data()+d.VirtualAddress,sizeof e);
  if(e.NumberOfNames>65536||e.NumberOfFunctions>65536||!Range(e.AddressOfNames,e.NumberOfNames*4)||!Range(e.AddressOfNameOrdinals,e.NumberOfNames*2)||!Range(e.AddressOfFunctions,e.NumberOfFunctions*4))return 0;
  for(DWORD i=0;i<e.NumberOfNames;++i){DWORD p;WORD o;memcpy(&p,image.data()+e.AddressOfNames+i*4,4);const char* s;if(!CString(p,s))return 0;if(strcmp(s,name))continue;memcpy(&o,image.data()+e.AddressOfNameOrdinals+i*2,2);if(o>=e.NumberOfFunctions)return 0;DWORD r;memcpy(&r,image.data()+e.AddressOfFunctions+o*4,4);if(!Range(r,64)||(r>=d.VirtualAddress&&r-d.VirtualAddress<d.Size))return 0;return r;}
  return 0;
 }
 bool Match(HANDLE process,DWORD base,DWORD rva,DWORD length=64,bool loadedHeaders=false)const {
  DWORD imageBaseOffset=0;
  if(loadedHeaders&&(rva!=0||length!=nt.OptionalHeader.SizeOfHeaders||
     !hud_loader_checks::HeaderImageBaseOffset(image.data(),image.size(),length,imageBaseOffset))){Mismatch("PE.Match.loaded_header_layout");return false;}
  if(!Range(rva,length)||base>MAXDWORD-rva||length>MAXDWORD-(base+rva)){Mismatch("PE.Match.range_or_overflow");return false;}std::vector<BYTE> expected(image.begin()+rva,image.begin()+rva+length),actual(length);
  DWORD delta=base-nt.OptionalHeader.ImageBase;const auto& d=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
  if(delta&&!d.Size){Mismatch("PE.Match.missing_relocs");return false;}if(d.Size&&!Range(d.VirtualAddress,d.Size)){Mismatch("PE.Match.reloc_directory");return false;}
  DWORD at=0;while(at<d.Size){if(d.Size-at<8){Mismatch("PE.Match.reloc_block_header");return false;}IMAGE_BASE_RELOCATION b;memcpy(&b,image.data()+d.VirtualAddress+at,8);if(b.SizeOfBlock<8||b.SizeOfBlock>d.Size-at||(b.SizeOfBlock&1)){Mismatch("PE.Match.reloc_block_size");return false;}
   for(DWORD j=8;j<b.SizeOfBlock;j+=2){WORD e;memcpy(&e,image.data()+d.VirtualAddress+at+j,2);DWORD type=e>>12;if(!type)continue;if(type!=IMAGE_REL_BASED_HIGHLOW){Mismatch("PE.Match.reloc_type");return false;}DWORD p=b.VirtualAddress+(e&4095);if(p<b.VirtualAddress||!Range(p,4)){Mismatch("PE.Match.reloc_operand_range");return false;}if(!hud_loader_checks::ApplyHighlowSlice(image.data(),image.size(),rva,length,p,delta,expected.data(),expected.size())){Mismatch("PE.Match.reloc_slice");return false;}}
   at+=b.SizeOfBlock;
  }
  // Only a complete, layout-validated loaded-module header gets this DWORD.
  // Keep nt.OptionalHeader.ImageBase original for every HIGHLOW delta above.
  if(loadedHeaders)memcpy(expected.data()+imageBaseOffset,&base,sizeof base);
  if(!hud_preflight::ReadExact(process,base+rva,actual.data(),length)){fprintf(stderr,"pe_match stage=read base=%08lx rva=%08lx length=%lu error=%lu\n",base,rva,length,GetLastError());return false;}
  if(!hud_loader_checks::MatchBytes(expected.data(),expected.size(),actual.data(),actual.size())){
   for(DWORD i=0;i<length;++i)if(expected[i]!=actual[i]){fprintf(stderr,"pe_match stage=bytes base=%08lx window_rva=%08lx first_diff_rva=%08lx expected=%02x actual=%02x file_preferred=%08lx\n",base,rva,rva+i,expected[i],actual[i],nt.OptionalHeader.ImageBase);break;}return false;
  }return true;
 }
 bool MatchLoadedHeaders(HANDLE process,DWORD base)const{return Match(process,base,0,nt.OptionalHeader.SizeOfHeaders,true);}
};
DWORD RemoteCall(HANDLE process,DWORD function,void* parameter,DWORD& result) {
 Handle thread(CreateRemoteThread(process,nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(function),parameter,0,nullptr));if(!thread.h)return GetLastError();
 // Never free argument memory or retry while the remote call could still use it.
 for(;;){DWORD w=WaitForSingleObject(thread.h,5000);if(w==WAIT_OBJECT_0)break;if(WaitForSingleObject(process,0)==WAIT_OBJECT_0)return ERROR_PROCESS_ABORTED;if(w==WAIT_FAILED){fwprintf(stderr,L"Remote call wait failed; retaining its argument memory until termination is known.\n");Sleep(5000);}}

 if(!GetExitCodeThread(thread.h,&result))return GetLastError();return ERROR_SUCCESS;
}
struct RemoteBuffer {HANDLE process;void* p;RemoteBuffer(HANDLE h,SIZE_T n):process(h),p(VirtualAllocEx(h,nullptr,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)){}~RemoteBuffer(){if(p)VirtualFreeEx(process,p,0,MEM_RELEASE);}bool Write(const void* s,SIZE_T n){SIZE_T wrote=0;return p&&WriteProcessMemory(process,p,s,n,&wrote)&&wrote==n;}};
DWORD RemoteLoader(HANDLE process,const std::vector<Module>& mods) {
 FARPROC f=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");if(!f){Mismatch("RemoteLoader.GetProcAddress");return 0;}
 HMODULE provider=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(f),&provider)){Mismatch("RemoteLoader.GetModuleHandleEx");return 0;}
 wchar_t path[32768];DWORD len=GetModuleFileNameW(provider,path,32768);if(!len||len>=32768){Mismatch("RemoteLoader.GetModuleFileName");return 0;}
 const wchar_t* name=wcsrchr(path,L'\\');name=name?name+1:path;const Module* remote=Named(mods,name);if(!remote||!SameHash(path,remote->path.c_str())){Mismatch("RemoteLoader.module_path_hash");return 0;}
 PE pe;if(!pe.Open(path)){Mismatch("RemoteLoader.PE_Open");return 0;}DWORD rva=reinterpret_cast<DWORD>(f)-reinterpret_cast<DWORD>(provider);
 if(!pe.Match(GetCurrentProcess(),reinterpret_cast<DWORD>(provider),rva)||!pe.Match(process,remote->base,rva)){Mismatch("RemoteLoader.local_remote_window");return 0;}
 return remote->base+rva;
}
DWORD ExportCall(HANDLE process,const Module& m,const PE& pe,const char* name,void* arg,DWORD& result){DWORD r=pe.Export(name);if(!r||!pe.Match(process,m.base,r)){fprintf(stderr,"export_check name=%s rva=%08lx\n",name,r);return Mismatch("ExportCall.export_or_window");}return RemoteCall(process,m.base+r,arg,result);}
void Print(const hud_api::Snapshot& s){
 printf("gui_scope_intervals=%llu missing_gui_scope_intervals=%llu batch_all_observed_gui=%u\n",s.batch.stats.guiScopeIntervals,s.batch.stats.nonGuiScopeIntervals,unsigned(s.batch.batch.allObservedGui));
 const auto& c=s.corrective;
 for(unsigned i=0;i<18;++i)printf("protection_reason[%u]=%llu\n",i,c.protectionReasons[i]);
 printf("corrective requested=%llu tick_attempts=%llu tick_admitted=%llu tick_rejected=%llu canvas_attempts=%llu canvas_admitted=%llu canvas_rejected=%llu submitted=%llu native_fallback=%llu restore_faults=%llu busy=%llu drain_ack=%llu\n",c.requested,c.tickAttempts,c.tickAdmitted,c.tickRejected,c.canvasAttempts,c.canvasAdmitted,c.canvasRejected,c.submitted,c.nativeFallback,c.restoreFaults,c.busy,c.drainAcknowledged);
 static const char* admissionReasons[]={"admitted","provenance","math","geometry","shader","device"};
 for(unsigned i=0;i<6;++i)printf("four_tick_reason[%s]=%llu fullcanvas_reason[%s]=%llu\n",admissionReasons[i],c.tickReasons[i],admissionReasons[i],c.canvasReasons[i]);
 puts("scope_basis=observed_local_only legacy_scope_stats=non_authoritative batch_counters=decisive global_tree_sync=unknown APPLY=install_time_opt_in_per_draw_certified");
 printf("shader_capture attempts=%llu failures=%llu oversize=%llu duplicates=%llu overflow=%llu programs=%u\n",s.shaders.attempts,s.shaders.failures,s.shaders.oversize,s.shaders.duplicates,s.shaders.overflow,s.shaders.count);
 for(unsigned i=0;i<s.shaders.count&&i<hud_shader_log::Capacity;++i){const auto& p=s.shaders.programs[i];printf("shader_program index=%u pointer=%08x words=%u accepted=%u reason=%u input=%d output=%d temp=%d constants=%d slots=%u caps=%u,%u,%u\n",i,p.shader,p.wordCount,unsigned(p.inspection.accepted),unsigned(p.inspection.reason),p.inspection.positionInput,p.inspection.positionOutput,p.inspection.unusedTemp,p.inspection.constantBase,p.inspection.slots,p.caps.constants,p.caps.temps,p.caps.slots);
  for(unsigned j=0;j<p.wordCount&&j<hud_shader_log::MaxWords;++j){if(j%16==0)printf("shader_words program=%u offset=%u",i,j);printf(" %08x",p.words[j]);if(j%16==15||j+1==p.wordCount)puts("");}}
 for(unsigned i=0;i<hudbatchmath::ReasonCount;++i)printf("math_reason[%u]=%llu\n",i,s.math.counts[i]);
 auto printMath=[](const hudbatchmath::Sample& a,const char* kind,unsigned index){if(!a.present)return;
  printf("math_sample kind=%s index=%u field=%u field_mask=%x multi_producer=%u generation=%llu reason=%u math_failure=%u renderer=%08x camera=%08x mode=%u dirty=%08x native_domain_mask=%08x epoch=%llu canvas=%g,%g near=%g far_distance=%g RT=%llx viewport=%u,%u,%u,%u target=%u,%u\n",kind,index,a.field,a.fieldMask,unsigned(a.multiProducer),a.generation,unsigned(a.certificate.reason),unsigned(a.certificate.mathFailure),a.source.renderer,a.source.camera,a.source.mode,a.source.dirty,a.source.domainSites,a.source.epoch,double(a.source.width),double(a.source.height),double(a.source.nearPlane),double(a.source.farDistance),a.evidence.target,a.evidence.x,a.evidence.y,a.evidence.width,a.evidence.height,a.evidence.targetWidth,a.evidence.targetHeight);
  const hudmath::Matrix* matrices[]={&a.source.world,&a.source.view,&a.source.projection,&a.certificate.rows};
  for(unsigned m=0;m<4;++m){printf("math_words kind=%s index=%u matrix=%u",kind,index,m);for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c){uint32_t bits=0;memcpy(&bits,&(*matrices[m])[r][c],4);printf(" %08x",bits);}puts("");}
 };
 for(unsigned i=0;i<hudbatchmath::ReasonCount;++i)printMath(s.math.first[i],"first_reason",i);
 for(unsigned i=0;i<4;++i)printMath(s.math.admittedFields[i],"first_admitted_field",i);
 printf("shader_structural accepted=%llu rejected=%llu math_and_structural_candidates=%llu last_reason=%u\n",s.shaders.structuralAccepted,s.shaders.structuralRejected,s.shaders.mathAndStructuralCandidates,unsigned(s.shaders.latest.reason));
 printf("all_tick_multi_same_target_structural_candidates=%llu whole_batch_same_target_policy=1\n",s.shaders.multiTickSameTargetStructuralCandidates);
 const auto& b=s.batch;
 printf("all_tick_multi_producer_ticket_draws=%llu different_token_ticket_draws=%llu\n",b.stats.allTickMultiProducerTicketDraws,b.stats.allTickDifferentTokenTicketDraws);
 printf("batch fast=%llu slow=%llu zero_origins=%llu uploads=%llu tickets=%llu ordinary=%llu pure_uploaded_candidates=%llu math_certified=%llu disabled=%u APPLY=install_time_opt_in_per_draw_certified\n",b.stats.fast,b.stats.slow,b.stats.generations,b.stats.uploads,b.stats.tickets,b.stats.ordinaryDraws,b.stats.pureCandidates,b.stats.mathCertifiedCandidates,unsigned(b.disabled));
 for(unsigned i=0;i<hud_batch::ReasonCount;++i)printf("batch_reason[%u]=%llu\n",i,b.stats.reasons[i]);
 const uint64_t retained=b.stats.samples<hud_batch::SampleCapacity?b.stats.samples:hud_batch::SampleCapacity;
 for(uint64_t i=b.stats.samples-retained;i<b.stats.samples;++i){const auto& a=b.samples[i%hud_batch::SampleCapacity];
 printf("batch_sample event=%u reason=%u q=%08x thread=%u old=%u N=%u packet=%08x generation=%llu token=%08x field=%u axis=%u scope=%llu manager=%08x controller=%08x camera=%08x flush=%08x wrapper=%08x VB=%08x S=%u stride=%u stream=%u math=%u\n",a.event,a.reason,a.quad,a.thread,a.oldCount,a.count,a.packet,a.generation,a.producer.producerToken,a.producer.fieldIndex,a.producer.axis,a.producer.scopeSerial,a.producer.manager,a.producer.controller,a.producer.cameraToken,a.flushFrame,a.wrapper,a.nativeVB,a.start,a.stride,unsigned(a.streamChecked),unsigned(a.mathCertified));
 printf("batch_stream field_mask=%x all_fresh_ticks=%u multi_token=%u multi_scope=%u actualVB=%08x offset=%u stride=%u float3=%u ordinary_frequency=%u shader=%08x structural=%u\n",a.fieldMask,unsigned(a.allFreshTicks),unsigned(a.multipleTokens),unsigned(a.multipleScopes),a.streamVB,a.streamOffset,a.streamStride,unsigned(a.declarationFloat3),unsigned(a.ordinaryFrequency),a.shaderValue,unsigned(a.shaderStructural));}

 printf("snapshot version=%lu active=%lu stopped=%lu acquisition_fault=%lu records=%llu\n",s.version,s.active,s.stopped,s.acquisitionFault,s.recordsWritten);
 printf("entries=%llu exits=%llu draws=%llu ordinary=%llu topology=%llu\n",s.stats.entries,s.stats.exits,s.stats.draws,s.stats.ordinary,s.stats.topology);
 static const char* reasons[]={"ReadFault","ManagerClass","ControllerClass","TransformClass","NoField","SemanticAxisObservationOnly","AmbiguousField","NoPicture","PictureClass","PictureSibling","CanvasUnknown","CanvasChanged","LegacyScopeOnly_NotBatchDecision","CachedCaller","UnknownCaller","ScopeOverflow","ScopeMismatch","ThreadChanged","Reentrant","StopRequested","UnpairedExit_StartupUnanchored"};
 static_assert(sizeof reasons/sizeof reasons[0]==hud::Count,"Update reason labels");
 printf("canvas800x600=%llu canvas_other=%llu canvas_unreadable=%llu quad11_nonzero=%llu quad5c_zero=%llu quadcount_ge6000=%llu quad54_nonzero=%llu\n",s.stats.canvas800x600,s.stats.canvasOther,s.stats.canvasUnreadable,s.stats.quadHazards[0],s.stats.quadHazards[1],s.stats.quadHazards[2],s.stats.quadHazards[3]);
 for(unsigned i=0;i<hud::Count;++i)printf("reason_count[%s]=%llu\n",reasons[i],s.stats.failures[i]);
 for(unsigned i=0;i<4;++i)printf("field[%u]=%llu x_address_matches=%llu y_address_matches=%llu\n",i,s.stats.matches[i],s.stats.fieldAxis[i][0],s.stats.fieldAxis[i][1]);
 for(unsigned i=0;i<64;++i)printf("draw_ancestor_matches[%u]=%llu\n",i,s.stats.drawAncestorMatches[i]);
 printf("retention scope_written=%llu scope_count=%lu scope_next=%lu draw_written=%llu draw_count=%lu draw_next=%lu\n",s.scopeRecordsWritten,s.scopeCount,s.ringNext,s.drawRecordsWritten,s.drawCount,s.drawRingNext);
 printf("other_draw_written=%llu other_draw_count=%lu other_draw_next=%lu\n",s.otherDrawRecordsWritten,s.otherDrawCount,s.otherDrawRingNext);
 for(unsigned stream=0;stream<3;++stream){
  DWORD count=stream==2?s.otherDrawCount:stream?s.drawCount:s.scopeCount,capacity=stream==2?hud_log::OtherDrawCapacity:stream?hud_log::DrawCapacity:hud_log::ScopeCapacity;
  DWORD next=stream==2?s.otherDrawRingNext:stream?s.drawRingNext:s.ringNext;
  printf("record_stream=%s chronological=1\n",stream==2?"other_draw":stream?"ordinary_draw":"scope");
  for(DWORD i=0;i<count;++i){DWORD index=(next+capacity-count+i)%capacity;const auto& r=stream==2?s.otherDrawRecords[index]:stream?s.drawRecords[index]:s.records[index];printf("record seq=%llu event=%lu tid=%lu node=%08lx caller=%08lx manager=%08lx controller=%08lx x=%08lx y=%08lx child=%08lx childclass=%08lx sibling=%08lx quad=%08lx q11=%08lx q54=%08lx q5c=%08lx count=%lu camera=%08lx width=%08lx height=%08lx mode=%lu renderer_instance=%08lx primitive_count=%lu primitive_type=%lu start_vertex=%lu scope_depth=%lu valid=%08lx event_seq=%llu scope_top=%08lx\n",r.sequence,r.event,r.thread,r.node,r.caller,r.manager,r.controller,r.xAddress,r.yAddress,r.child,r.childClass,r.childSibling,r.quad,r.quad11,r.quad54,r.quad5c,r.quadCount,r.camera,r.canvasWidthBits,r.canvasHeightBits,r.mode,r.rendererInstance,r.primitiveCount,r.primitiveType,r.startVertex,r.scopeDepth,r.valid,r.eventSequence,r.scopeTopNode);printf("observed_classes quad=%08lx camera=%08lx renderer=%08lx\n",r.quadClass,r.cameraClass,r.rendererClass);}
 }
}
static std::wstring productLogDirectory,productLogFile;
static DWORD productLogWinError=0;
static int productLogCrtError=0;
static bool ProductDll(const wchar_t* dll,const wchar_t* exe){
#if defined(HUD_PRODUCT_DLL_IDENTITY_HEADER)
 const wchar_t* slash=wcsrchr(exe,L'\\');if(!slash)return false;
 std::wstring expected(exe,slash-exe);expected+=L"\\BF2OE\\bin\\hud\\HudCorrective.dll";
 char hash[65];return !_wcsicmp(expected.c_str(),dll)&&hud_preflight::HashFile(dll,hash)&&!strcmp(hash,hud_product::DllSHA256);
#else
 (void)dll;(void)exe;return false;
#endif
}
DWORD Run(DWORD pid,const wchar_t* dll,int command,bool correctiveTestRequested) {
 hudtx::PidLock lock;DWORD e=lock.Acquire(pid);if(e)return e;
 Handle process(OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE|PROCESS_DUP_HANDLE|SYNCHRONIZE,FALSE,pid));if(!process.h)return GetLastError();
 if(productBindingRequested&&!hud_product::Creation(process.h,productCreation))return Mismatch("Run.product_PID_creation");
 std::vector<Module> mods;if((e=Modules(pid,mods,"initial-module-snapshot")))return e;if(mods.empty())return ERROR_BAD_ENVIRONMENT;
 const Module* renderer=Named(mods,L"RendDX9.dll");if(!renderer)return ERROR_MOD_NOT_FOUND;
 wchar_t processPath[32768]={};DWORD pathLength=32768;
 if(!FullModulePath(process.h,mods[0])||!QueryFullProcessImageNameW(process.h,0,processPath,&pathLength)||
    _wcsicmp(processPath,mods[0].path.c_str())||_wcsicmp(mods[0].name.c_str(),L"BF2.exe")){
  fwprintf(stderr,L"process_path expected=%s actual=%s\n",mods[0].path.c_str(),processPath[0]?processPath:L"<query-failed>");
  return Mismatch("Run.process_path");
 }
 if(!IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE))return ERROR_NOT_SUPPORTED;

 if(productBindingRequested&&!ProductDll(dll,mods[0].path.c_str()))return Mismatch("Run.product_private_DLL_identity");
 PE pe;if(!pe.Open(dll)||!(pe.nt.FileHeader.Characteristics&IMAGE_FILE_DLL))return ERROR_BAD_EXE_FORMAT;
 for(const char* name:{"HudInstall","HudInstallProduct","HudStatus","HudSnapshot","HudStop","HudApply"})if(!pe.Export(name))return ERROR_PROC_NOT_FOUND;
 const wchar_t* leaf=wcsrchr(dll,L'\\');leaf=leaf?leaf+1:dll;
 const Module* existing=Named(mods,leaf);Module diagnostic={};DWORD statusAddress=0;
 if(command==0){
  if(productBindingRequested){
   hud_product::InspectFailure failure={};
   if(!hud_product::Validate(process.h,mods[0].base,mods[0].size,&failure)){
    char imagePath[2048]="<path-unavailable>";if(!WideCharToMultiByte(CP_UTF8,0,mods[0].path.c_str(),-1,imagePath,(int)sizeof(imagePath),nullptr,nullptr))strcpy(imagePath,"<path-conversion-failed>");
    fprintf(stderr,"product_binding_validation stage=%s image_path=%s base=0x%08lx expected_image_bytes=%lu actual_image_bytes=%lu preferred_base=0x%08lx raw_api_error=%lu binding_source=PackagedBinding(product_binding.generated.hpp)\n",
     failure.stage,imagePath,mods[0].base,failure.expectedImageBytes,failure.actualImageBytes,failure.preferredBase,failure.win32Error);
    return Mismatch("Run.exe_local_contract",failure.win32Error);
   }
#if defined(HUD_PRODUCT_BINDING_HEADER)
   fprintf(stderr,"hud_product_binding stage=validated pid=%lu creationTicks=%llu session=%lu_%llu base=0x%08lx templateImageBytes=%lu loadedImageBytes=%lu finalBuildRva=%lu drawState=unobserved\n",
    pid,productCreation,pid,productCreation,mods[0].base,hud_product::PackagedBinding.imageBytes,mods[0].size,hud_product::PackagedBinding.finalBuildRva);
#endif
  }else if(!hud_preflight::ValidateImage(process.h,mods[0].base,hud_preflight::ImageKind::Executable))return Mismatch("Run.exe_local_contract");
  const auto rendererKind=productBindingRequested?hud_preflight::ImageKind::ProductRenderer:hud_preflight::ImageKind::DiagnosticRenderer;
  if(!hud_preflight::ValidateImage(process.h,renderer->base,rendererKind))return Mismatch("Run.renderer_local_contract");
  if(existing){
   // Narrow recovery: previously loaded, but HudInstall/Initialize never started.
   // No second LoadLibrary and no unload. Nonzero/unknown TX state is rejected below.
   diagnostic=*existing;
  }else{
   // Named returns null for duplicate names too: ambiguity must not trigger a load.
   for(const auto& m:mods)if(!_wcsicmp(m.name.c_str(),leaf))return ERROR_DUP_NAME;
   DWORD load=RemoteLoader(process.h,mods);if(!load)return Mismatch("Run.remote_loader_provider");
   RemoteBuffer path(process.h,(wcslen(dll)+1)*sizeof(wchar_t));if(!path.Write(dll,(wcslen(dll)+1)*sizeof(wchar_t)))return ERROR_WRITE_FAULT;
   DWORD loaded=0;std::vector<Module> now;hud_loader_modules::Win32Api api;
   auto loadOnce=[&](DWORD& base){return RemoteCall(process.h,load,path.p,base);};
   const auto modules=hud_loader_modules::loadOnceAndSnapshot(pid,now,loaded,loadOnce,api);
   ModuleLog(modules.stage==hud_loader_modules::Stage::LoadLibrary?"remote-LoadLibrary":"post-load-module-snapshot",modules,now.size());
   if(modules.error)return modules.error;
   const Module* got=Named(now,leaf);if(!got||got->base!=loaded)return Mismatch("Run.loaded_module_identity");diagnostic=*got;
  }
  if(!FullModulePath(process.h,diagnostic)||_wcsicmp(dll,diagnostic.path.c_str()))return Mismatch("Run.dll_path");
  if(!SameHash(dll,diagnostic.path.c_str()))return Mismatch("Run.dll_hash");
  if(diagnostic.size!=pe.nt.OptionalHeader.SizeOfImage){fprintf(stderr,"image_size expected=%08lx actual=%08lx\n",pe.nt.OptionalHeader.SizeOfImage,diagnostic.size);return Mismatch("Run.dll_SizeOfImage");}
  if(!pe.MatchLoadedHeaders(process.h,diagnostic.base))return Mismatch("Run.dll_full_headers");
  for(const char* name:{"HudInstall","HudInstallProduct","HudStatus","HudSnapshot","HudStop","HudApply"}){
   DWORD rva=pe.Export(name);if(!rva||!pe.Match(process.h,diagnostic.base,rva)){fprintf(stderr,"export_check name=%s rva=%08lx\n",name,rva);return Mismatch("Run.five_export_windows");}
  }
  StageLog("loaded-DLL-verified",ERROR_SUCCESS,diagnostic.base);
  e=ExportCall(process.h,diagnostic,pe,"HudStatus",nullptr,statusAddress);StageLog("HudStatus",e,statusAddress);if(e)return e;
  BYTE virgin[sizeof(hudtx::Status)]={};
  if(statusAddress<diagnostic.base||!hud_loader_checks::Range(statusAddress-diagnostic.base,sizeof virgin,diagnostic.size)||
     !hud_preflight::ReadExact(process.h,statusAddress,virgin,sizeof virgin)||
     !hud_loader_checks::VirginStatus(virgin,sizeof virgin,statusAddress,diagnostic.base,diagnostic.size))return ERROR_ALREADY_EXISTS;
  if(existing)puts("Verified loaded DLL has entirely zero, module-local TX Status; recovering first install without reloading.");
  hud_api::InstallArgs args={hud_api::Version,sizeof args,mods[0].base,renderer->base,correctiveTestRequested?1u:0u};RemoteBuffer b(process.h,sizeof args);if(!b.Write(&args,sizeof args))return ERROR_WRITE_FAULT;
  if(productBindingRequested&&(!hud_product::Creation(process.h,productCreation)||!hud_product::Validate(process.h,mods[0].base,mods[0].size)))return Mismatch("Run.product_recheck");
  DWORD result=0;const char* installEntry=productBindingRequested?"HudInstallProduct":"HudInstall";
  e=ExportCall(process.h,diagnostic,pe,installEntry,b.p,result);StageLog(installEntry,e,result);if(e)return e;if(result)return result;
 }else{if(!existing)return ERROR_MOD_NOT_FOUND;diagnostic=*existing;
  if(!FullModulePath(process.h,diagnostic)||!SameHash(dll,diagnostic.path.c_str()))return ERROR_MOD_NOT_FOUND;
  e=ExportCall(process.h,diagnostic,pe,"HudStatus",nullptr,statusAddress);StageLog("HudStatus",e,statusAddress);if(e)return e;if(!statusAddress)return ERROR_INVALID_ADDRESS;
  if(command==2){DWORD result=0;if((e=ExportCall(process.h,diagnostic,pe,"HudStop",nullptr,result)))return e;if(result==ERROR_BUSY)puts("Stop pending: render-thread cache drain has not acknowledged clean completion; hooks/service remain installed. No render may keep Stop Busy. Retry --stop after rendering resumes; do not unload.");if(result)return result;}
 }
 if(command!=1){hudtx::FrozenSession session;e=session.Begin(process.h,pid,reinterpret_cast<const hudtx::Status*>(statusAddress),5000);StageLog("transaction-begin",e);while(e==ERROR_IO_PENDING){if(session.poisoned())fwprintf(stderr,L"CRITICAL: target patch rollback/completion unproven. Retaining owned suspensions and PID mutex; operator process-level recovery required. No automatic resume/unload/kill.\n");else fwprintf(stderr,L"Diagnostic transaction or cleanup pending; retaining ownership until resume/ACK complete.\n");e=session.Poll(5000);}StageLog("transaction-result",e);if(e){if(session.poisoned())fwprintf(stderr,L"CRITICAL: rollback/worker completion could not be proved; owned target thread suspensions were retained. No unload/resume/kill attempted. Operator recovery is required.\n");return e;}}
 hudtx::Status status={};if(!hud_preflight::ReadExact(process.h,statusAddress,&status,sizeof status)||status.version!=hudtx::kVersion||status.size!=sizeof status)return ERROR_INVALID_DATA;
 printf("transaction state=%ld installed=%ld error=%ld epoch=%ld completed=%ld pid=%lu creationTicks=%llu loaderPid=%lu drawState=unobserved\n",status.state,status.installed,status.error,status.epoch,status.completedEpoch,pid,productCreation,GetCurrentProcessId());
 // Running --status and successful install are transaction-only. No Core snapshot
 // request is made until hooks are removed and the removal epoch is complete.
 if(status.installed || status.state!=static_cast<LONG>(hudtx::State::Idle) ||
    !status.epoch || status.completedEpoch!=status.epoch){
  puts("Full diagnostic snapshot requires completed --stop/uninstall; transaction status only.");
  return ERROR_SUCCESS;
 }
 RemoteBuffer out(process.h,sizeof(hud_api::Snapshot));if(!out.p)return ERROR_NOT_ENOUGH_MEMORY;DWORD result=0;if((e=ExportCall(process.h,diagnostic,pe,"HudSnapshot",out.p,result)))return e;
 if(result==ERROR_NOT_READY){puts("Full diagnostic snapshot requires completed --stop/uninstall; no snapshot copied.");return ERROR_SUCCESS;}
 if(result)return result;
 hud_api::Snapshot snapshot={};if(!hud_preflight::ReadExact(process.h,reinterpret_cast<DWORD>(out.p),&snapshot,sizeof snapshot)||snapshot.version!=hud_api::Version||snapshot.size!=sizeof snapshot || snapshot.scopeCount>hud_log::ScopeCapacity || snapshot.drawCount>hud_log::DrawCapacity || snapshot.ringNext>=hud_log::ScopeCapacity || snapshot.drawRingNext>=hud_log::DrawCapacity || snapshot.otherDrawCount>hud_log::OtherDrawCapacity || snapshot.otherDrawRingNext>=hud_log::OtherDrawCapacity)return ERROR_INVALID_DATA;Print(snapshot);return ERROR_SUCCESS;
}
static bool configureProductLog() {
 wchar_t modulePath[32768];DWORD n=GetModuleFileNameW(nullptr,modulePath,32768);
 if(!n){productLogWinError=GetLastError();return false;}
 if(n>=32768){productLogWinError=ERROR_FILENAME_EXCED_RANGE;return false;}
 if(!hud_product_log_path::product_paths(modulePath,productLogDirectory,productLogFile)){
  productLogWinError=ERROR_BAD_PATHNAME;return false;
 }
 if(!hud_product_log_path::ensure_directory(productLogDirectory,productLogWinError))return false;
 FILE* file=nullptr;const errno_t opened=_wfopen_s(&file,productLogFile.c_str(),L"a");
 if(opened||!file){productLogCrtError=opened?static_cast<int>(opened):(errno?errno:EINVAL);return false;}
 const int source=_fileno(file),stdoutFd=_fileno(stdout),stderrFd=_fileno(stderr);
 if(source<0||stdoutFd<0||stderrFd<0||_dup2(source,stdoutFd)!=0||_dup2(source,stderrFd)!=0){
  productLogCrtError=errno?errno:EINVAL;fclose(file);return false;
 }
 if(fclose(file)!=0){productLogCrtError=errno?errno:EINVAL;return false;}
 setvbuf(stdout,nullptr,_IONBF,0);setvbuf(stderr,nullptr,_IONBF,0);
 return true;
}
static void warnProductLogUnavailable() {
 char text[192];
 sprintf_s(text,sizeof text,"BF2OE HUD product stage=diagnostic-log-unavailable win32_error=%lu crt_error=%d; continuing the HUD operation.\n",
  static_cast<unsigned long>(productLogWinError),productLogCrtError);
 OutputDebugStringA(text);
 OutputDebugStringA("BF2OE HUD product log path: ");
 OutputDebugStringW(productLogFile.empty()?L"<path unavailable>":productLogFile.c_str());
 OutputDebugStringW(L"\n");
}
static int productExitCode(DWORD operationError,bool logAvailable) {
 DWORD code=logAvailable?0:static_cast<DWORD>(bf2oe_hud_product_exit::LogUnavailable);
 if(operationError)code|=static_cast<DWORD>(bf2oe_hud_product_exit::OperationFailed)|(operationError&static_cast<DWORD>(bf2oe_hud_product_exit::PayloadMask));
 return static_cast<int>(code);
}
}
int wmain(int argc,wchar_t** argv) {
 DWORD pid=0;const wchar_t* dll=nullptr;int command=0;bool explicitCommand=false,correctiveTestRequested=false,explicitDryRun=false;
 for(int i=1;i<argc;++i){if(!wcscmp(argv[i],L"--pid")&&i+1<argc){wchar_t* end=nullptr;const wchar_t* number=argv[++i];for(const wchar_t* d=number;*d;++d)if(*d<L'0'||*d>L'9')return 2;unsigned long n=wcstoul(number,&end,10);if(!n||!end||*end||pid)return 2;pid=n;}
 else if(!wcscmp(argv[i],L"--dll")&&i+1<argc){if(dll)return 2;dll=argv[++i];}
 else if(!wcscmp(argv[i],L"--product")){if(productBindingRequested)return 2;productBindingRequested=true;}
 else if(!wcscmp(argv[i],L"--creation")&&i+1<argc){if(productCreation)return 2;const wchar_t* n=argv[++i];if(!*n)return 2;for(;*n;++n){if(*n<L'0'||*n>L'9'||productCreation>(~ULONGLONG(0)-(*n-L'0'))/10)return 2;productCreation=productCreation*10+(*n-L'0');}if(!productCreation)return 2;}
 else if(!wcscmp(argv[i],L"--corrective")){if(correctiveTestRequested)return 2;correctiveTestRequested=true;}
 else if(!wcscmp(argv[i],L"--apply")){fwprintf(stderr,L"No runtime APPLY switch. Use --corrective only on the initial experimental install.\n");return 2;}
 else {int c=-1;if(!wcscmp(argv[i],L"--dry-run")||!wcscmp(argv[i],L"--install-dry-run")){c=0;explicitDryRun=true;}else if(!wcscmp(argv[i],L"--install"))c=0;else if(!wcscmp(argv[i],L"--status"))c=1;else if(!wcscmp(argv[i],L"--stop"))c=2;if(c<0||explicitCommand)return 2;command=c;explicitCommand=true;}}
 if(correctiveTestRequested&&(command!=0||explicitDryRun)){fwprintf(stderr,L"--corrective is initial-install only and conflicts with explicit dry-run.\n");return 2;}
 if(!pid||!dll||wcslen(dll)<3||dll[1]!=L':'||dll[2]!=L'\\'){fwprintf(stderr,L"Usage: hud_protected_corrective_loader --pid N --dll C:\\absolute\\hud_protected_corrective.dll [--install [--corrective]|--install-dry-run|--status|--stop]\nDefault: corrective OFF. --corrective explicitly requests experimental per-draw certified correction at installation only.\n");return 2;}
 if(productBindingRequested!=bool(productCreation)||(productBindingRequested&&command==0&&!correctiveTestRequested))return 2;
 productPid=pid;
 bool logAvailable=true;
 if(productBindingRequested){logAvailable=configureProductLog();if(!logAvailable)warnProductLogUnavailable();}
 SessionLog("begin",command,correctiveTestRequested);
 DWORD e=Run(pid,dll,command,correctiveTestRequested);
 SessionLog("operation-result",command,correctiveTestRequested,e);
 if(e)fwprintf(stderr,L"Corrective experiment operation failed closed: Win32 %lu. DLL is never unloaded; do not blindly retry unknown state.\n",e);
 return productExitCode(e,logAvailable);
}
