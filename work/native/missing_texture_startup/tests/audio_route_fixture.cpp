// Freestanding x86 mock platform. Compiles the production header unchanged;
// input PE images are READ AS DATA and never mapped executable/called by tests.
#define WINAPI
using BYTE=unsigned char;using WORD=unsigned short;using DWORD=unsigned int;
using LONG=int;using BOOL=int;using WCHAR=wchar_t;using HANDLE=void*;using HMODULE=void*;
using LPCSTR=const char*;using LPVOID=void*;using FARPROC=void(*)();
struct LARGE_INTEGER {long long QuadPart;};
struct FILETIME {DWORD dwLowDateTime,dwHighDateTime;};
struct BY_HANDLE_FILE_INFORMATION {DWORD dwFileAttributes;FILETIME ftCreationTime,ftLastAccessTime,ftLastWriteTime;DWORD dwVolumeSerialNumber,nFileSizeHigh,nFileSizeLow,nNumberOfLinks,nFileIndexHigh,nFileIndexLow;};
struct OSVERSIONINFOW {DWORD dwOSVersionInfoSize,dwMajorVersion,dwMinorVersion,dwBuildNumber,dwPlatformId;WCHAR szCSDVersion[128];};
struct MODULEENTRY32W {DWORD dwSize;HMODULE hModule;WCHAR szModule[256],szExePath[260];};
struct IMAGE_DOS_HEADER {WORD e_magic;BYTE unused[58];LONG e_lfanew;};
struct IMAGE_FILE_HEADER {WORD Machine,NumberOfSections;DWORD TimeDateStamp,PointerToSymbolTable,NumberOfSymbols;WORD SizeOfOptionalHeader,Characteristics;};
struct IMAGE_DATA_DIRECTORY {DWORD VirtualAddress,Size;};
struct IMAGE_OPTIONAL_HEADER32 {WORD Magic;BYTE rest[54];DWORD SizeOfImage,SizeOfHeaders,CheckSum;WORD Subsystem,DllCharacteristics;DWORD SizeOfStackReserve,SizeOfStackCommit,SizeOfHeapReserve,SizeOfHeapCommit,LoaderFlags,NumberOfRvaAndSizes;IMAGE_DATA_DIRECTORY DataDirectory[16];};
struct IMAGE_NT_HEADERS32 {DWORD Signature;IMAGE_FILE_HEADER FileHeader;IMAGE_OPTIONAL_HEADER32 OptionalHeader;};
struct IMAGE_SECTION_HEADER {BYTE Name[8];union{DWORD PhysicalAddress,VirtualSize;}Misc;DWORD VirtualAddress,SizeOfRawData,PointerToRawData,PointerToRelocations,PointerToLinenumbers;WORD NumberOfRelocations,NumberOfLinenumbers;DWORD Characteristics;};
struct IMAGE_EXPORT_DIRECTORY {DWORD Characteristics,TimeDateStamp;WORD MajorVersion,MinorVersion;DWORD Name,Base,NumberOfFunctions,NumberOfNames,AddressOfFunctions,AddressOfNames,AddressOfNameOrdinals;};
static_assert(sizeof(IMAGE_DOS_HEADER)==64&&sizeof(IMAGE_NT_HEADERS32)==248&&sizeof(IMAGE_OPTIONAL_HEADER32)==224&&sizeof(IMAGE_SECTION_HEADER)==40,"PE disk layout");
static_assert(sizeof(WCHAR)==2&&sizeof(void*)==4,"Windows x86 ABI sizes");
#define MAX_PATH 260
#define TRUE 1
#define FALSE 0
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define FILE_BEGIN 0
#define GENERIC_READ 0x80000000u
#define FILE_SHARE_READ 1
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 128
#define FILE_ATTRIBUTE_DIRECTORY 16
#define LOAD_WITH_ALTERED_SEARCH_PATH 8
#define TH32CS_SNAPMODULE 8
#define CSTR_EQUAL 2
#define IMAGE_DOS_SIGNATURE 0x5a4d
#define IMAGE_NT_SIGNATURE 0x4550
#define IMAGE_FILE_MACHINE_I386 0x14c
#define IMAGE_FILE_DLL 0x2000
#define IMAGE_NT_OPTIONAL_HDR32_MAGIC 0x10b
#define IMAGE_DIRECTORY_ENTRY_EXPORT 0
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_BAD_LENGTH 24
#define ERROR_GEN_FAILURE 31
#define ERROR_INVALID_DATA 13
#define ERROR_READ_FAULT 30
#define ERROR_SEEK 25
#define ERROR_BAD_EXE_FORMAT 193
#define ERROR_PROC_NOT_FOUND 127
#define ERROR_INVALID_DLL 1154
#define ERROR_ALREADY_EXISTS 183
#define ERROR_BUFFER_OVERFLOW 111
#define ERROR_NO_MORE_FILES 18
#define ERROR_OLD_WIN_VERSION 1150
#define ERROR_FILENAME_EXCED_RANGE 206
#define ERROR_BAD_PATHNAME 161
#define ERROR_NOT_READY 21
#define ERROR_DLL_INIT_FAILED 1114
BOOL SetFilePointerEx(HANDLE,LARGE_INTEGER,LARGE_INTEGER*,DWORD);
namespace bf2oe_ai_route {
#include "audio_test_sha256.inc"
struct Operations {
 HANDLE(*createFile)(const WCHAR*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE);
 BOOL(*readFile)(HANDLE,void*,DWORD,DWORD*,void*);
 BOOL(*fileInformation)(HANDLE,BY_HANDLE_FILE_INFORMATION*);
 BOOL(*closeHandle)(HANDLE);HANDLE(*snapshot)(DWORD,DWORD);
 BOOL(*moduleFirst)(HANDLE,MODULEENTRY32W*);BOOL(*moduleNext)(HANDLE,MODULEENTRY32W*);
 DWORD(*processId)();DWORD(*moduleFilename)(HMODULE,WCHAR*,DWORD);
 int(*compareOrdinal)(const WCHAR*,int,const WCHAR*,int,BOOL);
 FARPROC(*procedure)(HMODULE,const char*);
 HMODULE(*loadW)(const WCHAR*);HMODULE(*loadExW)(const WCHAR*,HANDLE,DWORD);
 BOOL(*freeLibrary)(HMODULE);DWORD(*getError)();void(*setError)(DWORD);
};
#include "audio_test_path.inc"
static bool ready(const Operations& p){return p.createFile&&p.readFile&&p.fileInformation&&p.closeHandle&&p.snapshot&&p.moduleFirst&&p.moduleNext&&p.processId&&p.moduleFilename&&p.compareOrdinal&&p.procedure&&p.loadW&&p.loadExW&&p.freeLibrary&&p.getError&&p.setError;}
}
#include "audio_route.hpp"
using namespace bf2oe_audio_route;
extern "C" {
State FixtureState;
const BYTE* FixtureFiles[3];DWORD FixtureSizes[3],FixturePosition[3];
DWORD FixtureError,FixtureOpens,FixtureCloses,FixtureLoadCount,FixtureFreeCount,FixtureProcCount,FixtureWrongCall;
DWORD FixtureLoadedMask,FixtureForeignMask,FixtureSnapshotError,FixtureSnapshotTransient,FixtureNextError,FixtureFirstError,FixtureCompareError;
DWORD FixtureLoadError,FixtureWrongPath,FixtureMissingExport,FixtureMissingFile,FixtureReadError,FixtureVersionMinor,FixtureVersionBuild,FixtureModuleOffset;
DWORD FixtureSnapshotCloses,FixtureRefs,FixtureActiveFiles,FixtureLastLoadIncoming;
}
static DWORD moduleIndex;
static void clear(void* p,DWORD n){BYTE* b=(BYTE*)p;while(n--)*b++=0;}
static void copyBytes(void* d,const void* s,DWORD n){BYTE* b=(BYTE*)d;const BYTE* a=(const BYTE*)s;while(n--)*b++=*a++;}
static const WCHAR* names[]={L"BF2Audio.dll",L"BF2OpenAL.dll",L"BF2OpenAL_EAXBase.dll"};
static void copyWide(WCHAR* d,const WCHAR* s){while((*d++=*s++));}
static DWORD stringLength(const WCHAR* s){DWORD n=0;while(s[n])++n;return n;}
static int compare(const WCHAR* a,int an,const WCHAR* b,int bn,BOOL fold){if(FixtureCompareError){FixtureError=13;return 0;}if(an<0)an=stringLength(a);if(bn<0)bn=stringLength(b);for(int i=0;i<an&&i<bn;++i){WCHAR x=a[i],y=b[i];if(fold){if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;}if(x!=y)return x<y?1:3;}return an==bn?2:an<bn?1:3;}
static int fileIndex(const WCHAR* path){for(unsigned i=0;i<3;++i){DWORD n=0;while(path[n]&&path[n]==FixtureState.paths[i][n])++n;if(path[n]==FixtureState.paths[i][n])return int(i);}return -1;}
static HANDLE createFile(const WCHAR* path,DWORD access,DWORD share,void*,DWORD mode,DWORD flags,HANDLE){++FixtureOpens;if(access!=GENERIC_READ||share!=FILE_SHARE_READ||mode!=OPEN_EXISTING||flags!=FILE_ATTRIBUTE_NORMAL)++FixtureWrongCall;int i=fileIndex(path);if(i<0||FixtureMissingFile==DWORD(i+1)){FixtureError=2;return INVALID_HANDLE_VALUE;}FixturePosition[i]=0;FixtureActiveFiles|=1u<<i;return HANDLE(i+1);}
static BOOL readFile(HANDLE h,void* out,DWORD bytes,DWORD* got,void*){if(FixtureReadError){FixtureError=FixtureReadError;return 0;}DWORD i=DWORD(h)-1;if(i>=3||FixturePosition[i]>FixtureSizes[i]){FixtureError=30;return 0;}DWORD n=FixtureSizes[i]-FixturePosition[i];if(n>bytes)n=bytes;copyBytes(out,FixtureFiles[i]+FixturePosition[i],n);FixturePosition[i]+=n;*got=n;return 1;}
BOOL SetFilePointerEx(HANDLE h,LARGE_INTEGER pos,LARGE_INTEGER*,DWORD mode){DWORD i=DWORD(h)-1;if(i>=3||pos.QuadPart<0||pos.QuadPart>FixtureSizes[i]||mode){FixtureError=25;return 0;}FixturePosition[i]=DWORD(pos.QuadPart);return 1;}
static BOOL fileInfo(HANDLE h,BY_HANDLE_FILE_INFORMATION* out){DWORD i=DWORD(h)-1;if(i>=3)return 0;clear(out,sizeof(*out));out->nFileSizeLow=FixtureSizes[i];return 1;}
static BOOL closeHandle(HANDLE h){if(DWORD(h)==99){++FixtureSnapshotCloses;return 1;}DWORD i=DWORD(h)-1;if(i>=3){++FixtureWrongCall;return 0;}++FixtureCloses;FixtureActiveFiles&=~(1u<<i);return 1;}
static HANDLE snapshot(DWORD,DWORD){if(FixtureSnapshotTransient){--FixtureSnapshotTransient;FixtureError=24;return INVALID_HANDLE_VALUE;}if(FixtureSnapshotError){FixtureError=FixtureSnapshotError;return INVALID_HANDLE_VALUE;}return HANDLE(99);}
static BOOL nextModule(MODULEENTRY32W* out){while(moduleIndex<3){DWORD i=moduleIndex++;if(!(FixtureLoadedMask&(1u<<i))&&!(FixtureForeignMask&(1u<<i)))continue;out->hModule=HMODULE(200+i+FixtureModuleOffset);copyWide(out->szModule,names[i]);copyWide(out->szExePath,(FixtureForeignMask&(1u<<i))?L"C:\\other\\BF2Audio.dll":FixtureState.paths[i]);return 1;}FixtureError=FixtureNextError?FixtureNextError:18;return 0;}
static BOOL moduleFirst(HANDLE,MODULEENTRY32W* out){moduleIndex=0;if(FixtureFirstError){FixtureError=FixtureFirstError;return 0;}out->hModule=HMODULE(100);copyWide(out->szModule,L"BF2.exe");copyWide(out->szExePath,L"C:\\game\\BF2.exe");return 1;}
static BOOL moduleNext(HANDLE,MODULEENTRY32W* out){return nextModule(out);}
static DWORD pid(){return 123;}
static DWORD moduleFilename(HMODULE h,WCHAR* out,DWORD capacity){const WCHAR* path=DWORD(h)==100?L"C:\\game\\BF2.exe":FixtureWrongPath?L"C:\\wrong\\BF2Audio.dll":FixtureState.paths[0];DWORD n=stringLength(path);if(n>=capacity)return capacity;copyWide(out,path);return n;}
static void neverCalled(){++FixtureWrongCall;}
static FARPROC procedure(HMODULE,const char* name){++FixtureProcCount;bool get=compare_name(name,"getSoundEngine")==0,shutdown=compare_name(name,"shutdownSoundEngine")==0;if(!get&&!shutdown)++FixtureWrongCall;if((get&&FixtureMissingExport==1)||(shutdown&&FixtureMissingExport==2))return nullptr;return &neverCalled;}
static HMODULE loadEx(const WCHAR* path,HANDLE file,DWORD flags){++FixtureLoadCount;FixtureLastLoadIncoming=FixtureError;if(file||flags!=8||fileIndex(path)!=0)++FixtureWrongCall;if(FixtureLoadError){FixtureError=FixtureLoadError;return nullptr;}FixtureLoadedMask|=1;++FixtureRefs;FixtureError=4321;return HMODULE(200+FixtureModuleOffset);}
static HMODULE loadW(const WCHAR*){++FixtureWrongCall;return nullptr;}
static BOOL freeLibrary(HMODULE){++FixtureFreeCount;if(FixtureRefs)--FixtureRefs;if(!FixtureRefs)FixtureLoadedMask&=~1u;return 1;}
static DWORD getError(){return FixtureError;}
static void setError(DWORD error){FixtureError=error;}
static LONG version(OSVERSIONINFOW* out){out->dwMajorVersion=6;out->dwMinorVersion=FixtureVersionMinor;out->dwBuildNumber=FixtureVersionBuild;return 0;}
static bf2oe_ai_route::Operations ops={createFile,readFile,fileInfo,closeHandle,snapshot,moduleFirst,moduleNext,pid,moduleFilename,compare,procedure,loadW,loadEx,freeLibrary,getError,setError};
extern "C" DWORD FixturePrepare(){clear(&FixtureState,sizeof(FixtureState));return prepare(ops,FixtureState,HMODULE(100),version,&SetFilePointerEx);}
extern "C" DWORD FixtureLoad(){return DWORD(select_and_load(ops,FixtureState));}
extern "C" DWORD FixtureObserve(){return observe_modules(ops,FixtureState);}
extern "C" DWORD FixtureOfficial(){return FixtureState.officialMask;}
extern "C" DWORD FixtureObservation(){return FixtureState.observation;}
extern "C" DWORD FixtureSelected(){return FixtureState.selected;}
extern "C" void FixtureRelease(){release_files(ops,FixtureState);}
extern "C" DWORD FixtureRequest(LPCSTR name,const void* caller,HMODULE main){return native_request(name,caller,main);}
