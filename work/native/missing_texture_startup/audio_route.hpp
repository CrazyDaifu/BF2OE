#pragma once
// Uses the existing observer's resolved APIs and SHA256 implementation. No imports/CRT.
namespace bf2oe_audio_route {
using Ops=bf2oe_ai_route::Operations;
using VersionFn=LONG (WINAPI*)(OSVERSIONINFOW*);
using SeekFn=decltype(&::SetFilePointerEx);
struct Identity {DWORD bytes;BYTE hash[32];};
// Release identities are labels only. Unknown compatible files are never rejected
// for hash, length, version-resource or additional-export differences.
static const Identity identities[]={
 {397312,{0xd8,0x29,0x17,0xae,0x4b,0x99,0xad,0xa2,0xfa,0x67,0x88,0x9b,0x4c,0xb8,0xa9,0x19,0x00,0x67,0x60,0x12,0xef,0x5d,0x2b,0xd1,0x19,0x66,0x9f,0x82,0x24,0xe5,0x67,0xbc}},
 {140288,{0x55,0xc8,0x3c,0x65,0xe2,0x2a,0x17,0xa3,0x85,0x91,0xa1,0xea,0x79,0xef,0x9c,0x64,0x93,0x2c,0x6c,0x8e,0x49,0xf1,0xca,0x93,0x93,0x65,0xcc,0x16,0x75,0x52,0x4c,0x15}},
 {1915392,{0x1b,0xb4,0x5d,0x14,0x8c,0xaa,0x58,0x9d,0x9d,0x2f,0x8e,0x49,0xa8,0x97,0x40,0xa5,0x7c,0xb8,0xa7,0x74,0xcf,0xc2,0x96,0xef,0x12,0xe0,0x59,0x26,0x82,0x17,0x33,0x87}},
};
enum Observation { NOT_OBSERVED=0, FRONTEND_LOADED=1, TRIO_MODULES_OBSERVED=2 };
struct PeFile {
 DWORD bytes,headers,image,sectionTable,sectionCount,exportRva,exportBytes;
 IMAGE_EXPORT_DIRECTORY exports;
};
struct State {
 WCHAR paths[3][MAX_PATH];HANDLE files[3];BY_HANDLE_FILE_INFORMATION info[3];
 HMODULE frontend; // Borrowed latest snapshot only; never dereferenced or released.
 DWORD error,observation,officialMask;bool prepared,selected;
 SeekFn seek;PeFile pe[3];
};
static void zero(void* p,DWORD n){auto* b=static_cast<volatile BYTE*>(p);while(n--)*b++=0;}
static DWORD error(const Ops& p,DWORD fallback){DWORD e=p.getError();return e?e:fallback;}
static bool exact_name(LPCSTR name){
 if(!name)return false;if(name[0]=='.'&&name[1]=='\\')name+=2;
 const char expected[]="BF2Audio.dll";
 for(unsigned i=0;i<sizeof(expected);++i){char a=name[i],b=expected[i];if(a>='A'&&a<='Z')a+=32;if(b>='A'&&b<='Z')b+=32;if(a!=b)return false;}return true;
}
static bool native_request(LPCSTR name,const void* caller,HMODULE main){
 if(!main||caller!=reinterpret_cast<const BYTE*>(main)+0x3e1780||!exact_name(name))return false;
 const BYTE* site=reinterpret_cast<const BYTE*>(main)+0x3e177a;
 return site[0]==0xff&&site[1]==0x15&&*reinterpret_cast<const DWORD*>(site+2)==reinterpret_cast<DWORD>(main)+0x47f1b8;
}
static void release_files(const Ops& p,State& s){
 for(unsigned i=0;i<3;++i)if(s.files[i]&&s.files[i]!=INVALID_HANDLE_VALUE){if(!p.closeHandle(s.files[i])&&!s.error)s.error=error(p,ERROR_INVALID_HANDLE);s.files[i]=nullptr;}
}
static DWORD fail(const Ops& p,State& s,DWORD e){s.error=e?e:ERROR_GEN_FAILURE;release_files(p,s);return s.error;}
static bool range(DWORD size,DWORD at,DWORD count){return at<=size&&count<=size-at;}
static DWORD read_at(const Ops& p,const State& s,unsigned i,DWORD at,void* out,DWORD bytes){
 if(!range(s.info[i].nFileSizeLow,at,bytes))return ERROR_BAD_EXE_FORMAT;
 LARGE_INTEGER offset;offset.QuadPart=at;
 if(!s.seek(s.files[i],offset,nullptr,FILE_BEGIN))return error(p,ERROR_SEEK);
 BYTE* next=static_cast<BYTE*>(out);
 while(bytes){DWORD got=0;if(!p.readFile(s.files[i],next,bytes,&got,nullptr)||!got||got>bytes)return error(p,ERROR_READ_FAULT);next+=got;bytes-=got;}
 return 0;
}
static DWORD raw_range(const Ops& p,const State& s,unsigned i,DWORD rva,DWORD bytes,DWORD& offset,DWORD* available=nullptr){
 const PeFile& pe=s.pe[i];
 if(!range(pe.image,rva,bytes))return ERROR_BAD_EXE_FORMAT;
 if(rva<pe.headers){if(!range(pe.headers,rva,bytes))return ERROR_BAD_EXE_FORMAT;offset=rva;if(available)*available=pe.headers-rva;return 0;}
 for(DWORD n=0;n<pe.sectionCount;++n){
  IMAGE_SECTION_HEADER section;DWORD e=read_at(p,s,i,pe.sectionTable+n*sizeof(section),&section,sizeof(section));if(e)return e;
  if(rva<section.VirtualAddress)continue;DWORD delta=rva-section.VirtualAddress;
  if(!range(section.SizeOfRawData,delta,bytes))continue;
  if(!range(pe.bytes,section.PointerToRawData,section.SizeOfRawData))return ERROR_BAD_EXE_FORMAT;
  offset=section.PointerToRawData+delta;if(available)*available=section.SizeOfRawData-delta;return 0;
 }
 return ERROR_BAD_EXE_FORMAT;
}
static DWORD read_rva(const Ops& p,const State& s,unsigned i,DWORD rva,void* out,DWORD bytes){
 DWORD at=0,e=raw_range(p,s,i,rva,bytes,at);return e?e:read_at(p,s,i,at,out,bytes);
}
static DWORD read_name(const Ops& p,const State& s,unsigned i,DWORD rva,char (&name)[128]){
 DWORD at=0,available=0,e=raw_range(p,s,i,rva,1,at,&available);if(e)return e;
 DWORD count=available<sizeof(name)?available:sizeof(name);e=read_at(p,s,i,at,name,count);if(e)return e;
 for(DWORD n=0;n<count;++n)if(!name[n])return 0;
 if(count==sizeof(name)){name[sizeof(name)-1]=0;return ERROR_BUFFER_OVERFLOW;}
 return ERROR_BAD_EXE_FORMAT;
}
static int compare_name(const char* a,const char* b){while(*a&&*a==*b){++a;++b;}return int(static_cast<unsigned char>(*a))-int(static_cast<unsigned char>(*b));}
static DWORD named_export(const Ops& p,const State& s,unsigned i,DWORD index,char (&name)[128],DWORD& ordinal,DWORD& function){
 const auto& ex=s.pe[i].exports;DWORD nameRva=0;WORD slot=0;
 DWORD e=read_rva(p,s,i,ex.AddressOfNames+index*4,&nameRva,4);if(e)return e;
 DWORD nameError=read_name(p,s,i,nameRva,name);if(nameError&&nameError!=ERROR_BUFFER_OVERFLOW)return nameError;
 e=read_rva(p,s,i,ex.AddressOfNameOrdinals+index*2,&slot,2);if(e)return e;
 if(slot>=ex.NumberOfFunctions||ex.Base>0xffffffffu-slot)return ERROR_BAD_EXE_FORMAT;
 e=read_rva(p,s,i,ex.AddressOfFunctions+DWORD(slot)*4,&function,4);if(e)return e;
 if(!function||function>=s.pe[i].image)return ERROR_PROC_NOT_FOUND;
 ordinal=ex.Base+slot;return nameError;
}
static DWORD find_export(const Ops& p,const State& s,unsigned i,const char* wanted,DWORD& ordinal){
 // PE name-pointer tables are sorted; additional exports do not change the ABI.
 DWORD low=0,high=s.pe[i].exports.NumberOfNames;
 while(low<high){DWORD mid=low+(high-low)/2,function=0;char name[128];DWORD e=named_export(p,s,i,mid,name,ordinal,function);if(e&&e!=ERROR_BUFFER_OVERFLOW)return e;
  int order=compare_name(name,wanted);if(!order)return 0;if(order<0)low=mid+1;else high=mid;
 }
 return ERROR_PROC_NOT_FOUND;
}
static DWORD verify_pe(const Ops& p,State& s,unsigned i){
 PeFile& pe=s.pe[i];pe.bytes=s.info[i].nFileSizeLow;
 IMAGE_DOS_HEADER dos;DWORD e=read_at(p,s,i,0,&dos,sizeof(dos));if(e)return e;
 if(dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<sizeof(dos))return ERROR_BAD_EXE_FORMAT;
 IMAGE_NT_HEADERS32 nt;zero(&nt,sizeof(nt));const DWORD fixed=sizeof(DWORD)+sizeof(IMAGE_FILE_HEADER);
 e=read_at(p,s,i,DWORD(dos.e_lfanew),&nt,fixed);if(e)return e;
 const DWORD directories=sizeof(IMAGE_OPTIONAL_HEADER32)-sizeof(nt.OptionalHeader.DataDirectory);
 const DWORD required=directories+sizeof(IMAGE_DATA_DIRECTORY); // Only export directory is required here.
 if(nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
    !(nt.FileHeader.Characteristics&IMAGE_FILE_DLL)||nt.FileHeader.SizeOfOptionalHeader<required||
    !nt.FileHeader.NumberOfSections||nt.FileHeader.NumberOfSections>96||
    !range(pe.bytes,DWORD(dos.e_lfanew),fixed+nt.FileHeader.SizeOfOptionalHeader))return ERROR_BAD_EXE_FORMAT;
 e=read_at(p,s,i,DWORD(dos.e_lfanew)+fixed,&nt.OptionalHeader,required);if(e)return e;
 if(nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||!nt.OptionalHeader.NumberOfRvaAndSizes||
    nt.OptionalHeader.NumberOfRvaAndSizes>(nt.FileHeader.SizeOfOptionalHeader-directories)/sizeof(IMAGE_DATA_DIRECTORY))return ERROR_BAD_EXE_FORMAT;
 pe.headers=nt.OptionalHeader.SizeOfHeaders;pe.image=nt.OptionalHeader.SizeOfImage;
 pe.sectionTable=DWORD(dos.e_lfanew)+fixed+nt.FileHeader.SizeOfOptionalHeader;pe.sectionCount=nt.FileHeader.NumberOfSections;
 if(!pe.headers||pe.headers>pe.bytes||pe.headers>pe.image||!range(pe.headers,pe.sectionTable,pe.sectionCount*sizeof(IMAGE_SECTION_HEADER)))return ERROR_BAD_EXE_FORMAT;
 const auto& exports=nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];pe.exportRva=exports.VirtualAddress;pe.exportBytes=exports.Size;
 if(!pe.exportRva||pe.exportBytes<sizeof(IMAGE_EXPORT_DIRECTORY)||!range(pe.image,pe.exportRva,pe.exportBytes))return ERROR_PROC_NOT_FOUND;
 e=read_rva(p,s,i,pe.exportRva,&pe.exports,sizeof(pe.exports));if(e)return e;
 const auto& ex=pe.exports;DWORD at=0;
 if(!ex.NumberOfFunctions||!ex.NumberOfNames||ex.NumberOfFunctions>pe.bytes/4||ex.NumberOfNames>pe.bytes/4)return ERROR_BAD_EXE_FORMAT;
 e=raw_range(p,s,i,ex.AddressOfFunctions,ex.NumberOfFunctions*4,at);if(e)return e;
 e=raw_range(p,s,i,ex.AddressOfNames,ex.NumberOfNames*4,at);if(e)return e;
 return raw_range(p,s,i,ex.AddressOfNameOrdinals,ex.NumberOfNames*2,at);
}
static DWORD identify_file(const Ops& p,State& s,unsigned i){
 if(s.info[i].nFileSizeLow!=identities[i].bytes)return 0; // Unknown length is not an error.
 LARGE_INTEGER offset;offset.QuadPart=0;if(!s.seek(s.files[i],offset,nullptr,FILE_BEGIN))return error(p,ERROR_SEEK);
 bf2oe_ai_route::Sha256 hash;hash.initialize();BYTE buffer[1024];DWORD left=s.info[i].nFileSizeLow;
 while(left){DWORD got=0,want=left<sizeof(buffer)?left:sizeof(buffer);if(!p.readFile(s.files[i],buffer,want,&got,nullptr)||!got||got>want)return error(p,ERROR_READ_FAULT);hash.update(buffer,got);left-=got;}
 BYTE digest[32];hash.finish(digest);for(unsigned k=0;k<32;++k)if(digest[k]!=identities[i].hash[k])return 0;
 s.officialMask|=1u<<i;return 0;
}
static DWORD verify_file(const Ops& p,State& s,unsigned i){
 s.files[i]=p.createFile(s.paths[i],GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(s.files[i]==INVALID_HANDLE_VALUE)return error(p,ERROR_FILE_NOT_FOUND);
 if(!p.fileInformation(s.files[i],&s.info[i]))return error(p,ERROR_INVALID_DATA);
 if(s.info[i].dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY||s.info[i].nFileSizeHigh)return ERROR_BAD_EXE_FORMAT;
 DWORD e=verify_pe(p,s,i);return e?e:identify_file(p,s,i);
}
// Minimum named interface used by the existing frontend/proxy. Their own normal
// factory/LoadBase resolution remains authoritative; this is not ABI certification.
static const char* const openal_required[]={
 "alSourcei","alSourcef","alSource3f","alSourcefv","alSourceiv","alSourceQueueBuffers","alSourceUnqueueBuffers",
 "alGenSources","alDeleteSources","alGetSourcei","alGetSourcef","alGetSourcefv","alGetBufferi","alGetProcAddress",
 "alcGetProcAddress","alcGetCurrentContext","alcDestroyContext","alcGetContextsDevice","alcGetIntegerv",
 "alcOpenDevice","alcCloseDevice","alcCreateContext","alcMakeContextCurrent","alGetError"
};
static DWORD verify_interfaces(const Ops& p,const State& s){
 DWORD ordinal=0,e=find_export(p,s,0,"getSoundEngine",ordinal);if(e)return e;
 e=find_export(p,s,0,"shutdownSoundEngine",ordinal);if(e)return e;
 for(unsigned i=1;i<3;++i)for(unsigned n=0;n<sizeof(openal_required)/sizeof(openal_required[0]);++n){e=find_export(p,s,i,openal_required[n],ordinal);if(e)return e;}
 // Only the source package's actual ordinal-forwarding stub form is compared.
 // Wrappers, non-forwarded exports and custom implementations are not forced to
 // share all 176 release ordinals (nor an exact export count). No code is run.
 for(DWORD n=0;n<s.pe[1].exports.NumberOfNames;++n){
  char name[128];DWORD function=0;e=named_export(p,s,1,n,name,ordinal,function);
  // All required OpenAL names fit this buffer. Unrelated extra long names are
  // not an interface requirement and must not become an export-count whitelist.
  if(e==ERROR_BUFFER_OVERFLOW)continue;if(e)return e;
  if(function>=s.pe[1].exportRva&&function-s.pe[1].exportRva<s.pe[1].exportBytes)continue;
  BYTE stub[15];DWORD at=0,available=0;e=raw_range(p,s,1,function,1,at,&available);if(e)return e;
  if(available<sizeof(stub))continue;e=read_at(p,s,1,at,stub,sizeof(stub));if(e)return e;
  unsigned call=stub[0]==0x6a?2:stub[0]==0x68?5:0;if(!call)continue;
  if(stub[call]!=0xe8||stub[call+5]!=0x83||stub[call+6]!=0xc4||stub[call+7]!=4||stub[call+8]!=0xff||stub[call+9]!=0xe0)continue;
  DWORD target=call==2?DWORD(static_cast<signed char>(stub[1])):DWORD(stub[1])|(DWORD(stub[2])<<8)|(DWORD(stub[3])<<16)|(DWORD(stub[4])<<24);
  DWORD backendOrdinal=0;e=find_export(p,s,2,name,backendOrdinal);if(e)return e;
  if(!target||target>65535||backendOrdinal!=target)return ERROR_INVALID_DLL;
 }
 return 0;
}
static DWORD observe_modules(const Ops& p,State& s){
 HANDLE snap=INVALID_HANDLE_VALUE;for(unsigned i=0;i<3;++i){snap=p.snapshot(TH32CS_SNAPMODULE,p.processId());if(snap!=INVALID_HANDLE_VALUE||p.getError()!=ERROR_BAD_LENGTH)break;}
 if(snap==INVALID_HANDLE_VALUE)return error(p,ERROR_ACCESS_DENIED);
 MODULEENTRY32W m;m.dwSize=sizeof(m);DWORD e=0,count=0,seen=0;HMODULE frontend=nullptr;
 BOOL more=p.moduleFirst(snap,&m);if(!more)e=error(p,ERROR_INVALID_DATA);
 const WCHAR* names[]={L"BF2Audio.dll",L"BF2OpenAL.dll",L"BF2OpenAL_EAXBase.dll"};
 while(more&&!e){
  if(++count>4096){e=ERROR_BUFFER_OVERFLOW;break;}
  for(unsigned i=0;i<3;++i){int equal=p.compareOrdinal(m.szModule,-1,names[i],-1,TRUE);if(!equal){e=error(p,ERROR_INVALID_DATA);break;}
   if(equal==CSTR_EQUAL){
    if(!bf2oe_ai_route::same_path(p,m.szExePath,s.paths[i])||(seen&(1u<<i))){e=ERROR_ALREADY_EXISTS;break;}
    seen|=1u<<i;if(!i)frontend=m.hModule;
   }
  }
  if(e)break;more=p.moduleNext(snap,&m);if(!more&&p.getError()!=ERROR_NO_MORE_FILES)e=error(p,ERROR_INVALID_DATA);
 }
 if(!p.closeHandle(snap)&&!e)e=error(p,ERROR_INVALID_HANDLE);
 if(!e){s.frontend=frontend;s.observation=seen==7?TRIO_MODULES_OBSERVED:(seen&1)?FRONTEND_LOADED:NOT_OBSERVED;}
 return e;
}
static DWORD prepare(const Ops& p,State& s,HMODULE main,VersionFn version,SeekFn seek){
 s.seek=seek;
 if(!bf2oe_ai_route::ready(p)||!version||!seek)return fail(p,s,ERROR_PROC_NOT_FOUND);
 OSVERSIONINFOW os;zero(&os,sizeof(os));os.dwOSVersionInfoSize=sizeof(os);
 if(version(&os)<0||os.dwMajorVersion<6||(os.dwMajorVersion==6&&(os.dwMinorVersion<1||(os.dwMinorVersion==1&&os.dwBuildNumber<7601))))return fail(p,s,ERROR_OLD_WIN_VERSION);
 DWORD n=p.moduleFilename(main,s.paths[0],MAX_PATH);if(!n||n>=MAX_PATH)return fail(p,s,ERROR_FILENAME_EXCED_RANGE);
 while(n&&s.paths[0][n-1]!=L'\\'&&s.paths[0][n-1]!=L'/')--n;if(!n)return fail(p,s,ERROR_BAD_PATHNAME);
 const WCHAR* suffix[]={L"BF2OE\\bin\\audio\\BF2Audio.dll",L"BF2OE\\bin\\audio\\BF2OpenAL.dll",L"BF2OE\\bin\\audio\\BF2OpenAL_EAXBase.dll"};
 for(unsigned i=0;i<3;++i){unsigned len=0;while(suffix[i][len])++len;if(n+len>=MAX_PATH)return fail(p,s,ERROR_FILENAME_EXCED_RANGE);for(unsigned j=0;j<n;++j)s.paths[i][j]=s.paths[0][j];for(unsigned j=0;j<=len;++j)s.paths[i][n+j]=suffix[i][j];}
 for(unsigned i=0;i<3;++i){DWORD e=verify_file(p,s,i);if(e)return fail(p,s,e);}
 DWORD e=verify_interfaces(p,s);if(e)return fail(p,s,e);
 e=observe_modules(p,s);if(e)return fail(p,s,e);s.prepared=true;return 0;
}
static HMODULE select_and_load(const Ops& p,State& s){
 if(s.error||!s.prepared){p.setError(s.error?s.error:ERROR_NOT_READY);return nullptr;}
 const DWORD incoming=p.getError();
 // All three read-only handles deny write/delete across deferred factory loading.
 // Repeated requests acquire normal LoadLibrary references, never reuse a stale
 // observed HMODULE and never pin or unload borrowed proxy/backend observations.
 DWORD e=observe_modules(p,s);if(e){if(!s.selected)fail(p,s,e);else s.error=e;p.setError(s.error);return nullptr;}
 p.setError(incoming);HMODULE front=p.loadExW(s.paths[0],nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);DWORD last=p.getError();
 if(!front){if(!s.selected)fail(p,s,last);else s.error=last?last:ERROR_DLL_INIT_FAILED;p.setError(s.error);return nullptr;}
 WCHAR path[MAX_PATH];DWORD n=p.moduleFilename(front,path,MAX_PATH);
 if(!n||n>=MAX_PATH||!bf2oe_ai_route::same_path(p,path,s.paths[0]))e=ERROR_INVALID_DLL;
 if(!e&&(!p.procedure(front,"getSoundEngine")||!p.procedure(front,"shutdownSoundEngine")))e=ERROR_PROC_NOT_FOUND;
 if(!e)e=observe_modules(p,s);
 if(e){if(!s.selected)fail(p,s,e);else s.error=e;p.freeLibrary(front);p.setError(s.error);return nullptr;}
 s.frontend=front;s.selected=true;if(s.observation<FRONTEND_LOADED)s.observation=FRONTEND_LOADED;
 // EXE owns exactly this successful acquisition and its factory/shutdown order.
 // Keep preflight handles until process exit (OS cleanup), not module references.
 p.setError(last);return front;
}
}
