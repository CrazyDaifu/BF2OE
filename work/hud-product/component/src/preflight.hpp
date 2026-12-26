#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <vector>
#include <string.h>
#include <stdio.h>
#include "manifest.hpp"
#include "../../../native/action_core/RendererContract.hpp"
#pragma comment(lib,"bcrypt.lib")
namespace hud_preflight {
inline bool ReadExact(HANDLE p,DWORD address,void* data,SIZE_T size){
 SIZE_T n=0;return ReadProcessMemory(p,reinterpret_cast<void*>(address),data,size,&n)&&n==size;
}
// Hashing is retained for BF2OE-owned loader/DLL package integrity only.
inline bool HashFile(const wchar_t* path,char hex[65]) {
 HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
 if(f==INVALID_HANDLE_VALUE)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;DWORD size=0,n=0;bool ok=false;
 std::vector<BYTE> object;BYTE digest[32],buffer[65536];
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)goto done;
 if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<BYTE*>(&size),sizeof(size),&n,0)<0)goto done;
 object.resize(size);
 if(BCryptCreateHash(alg,&hash,object.data(),size,nullptr,0,0)<0)goto done;
 for(;;){if(!ReadFile(f,buffer,sizeof buffer,&n,nullptr))goto done;if(!n)break;if(BCryptHashData(hash,buffer,n,0)<0)goto done;}
 if(BCryptFinishHash(hash,digest,sizeof digest,0)<0)goto done;
 for(unsigned i=0;i<32;++i){hex[i*2]="0123456789abcdef"[digest[i]>>4];hex[i*2+1]="0123456789abcdef"[digest[i]&15];}hex[64]=0;ok=true;
 done: if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);CloseHandle(f);return ok;
}
inline bool MappedRange(HANDLE process,DWORD imageBase,DWORD address,DWORD bytes,bool requireCommitted){
 if(!process||!imageBase||!bytes||address<imageBase)return false;
 const uint64_t begin=address,end=begin+bytes;
 if(end>uint64_t(MAXDWORD)+1)return false;
 uint64_t cursor=begin;
 while(cursor<end){
  MEMORY_BASIC_INFORMATION mbi={};
  if(!VirtualQueryEx(process,reinterpret_cast<LPCVOID>(static_cast<ULONG_PTR>(cursor)),&mbi,sizeof mbi))return false;
  const uint64_t regionBegin=reinterpret_cast<ULONG_PTR>(mbi.BaseAddress);
  const uint64_t regionEnd=regionBegin+mbi.RegionSize;
  if(reinterpret_cast<ULONG_PTR>(mbi.AllocationBase)!=imageBase||mbi.State==MEM_FREE||cursor<regionBegin||cursor>=regionEnd)return false;
  if(requireCommitted&&(mbi.State!=MEM_COMMIT||!mbi.Protect||(mbi.Protect&PAGE_GUARD)||(mbi.Protect&0xff)==PAGE_NOACCESS))return false;
  cursor=(std::min)(end,regionEnd);
 }
 return true;
}
struct CodeSection {DWORD rva,size,characteristics;};
inline bool InCodeSection(const std::vector<CodeSection>& sections,DWORD rva,DWORD bytes){
 unsigned matches=0;
 for(const auto& s:sections)if((s.characteristics&IMAGE_SCN_MEM_EXECUTE)&&rva>=s.rva&&bytes<=s.size&&rva-s.rva<=s.size-bytes)++matches;
 return matches==1;
}
inline bool MatchWindows(HANDLE process,DWORD base,const hud_manifest::Image& image,DWORD delta,
                         DWORD* failedRva,BYTE* wanted,BYTE* actualByte){
 for(DWORD i=0;i<image.count;++i){
  const auto& w=image.windows[i];
  if(!w.bytes||!w.size||(w.reloc_count&&!w.relocs)||w.rva>MAXDWORD-w.size||base>MAXDWORD-w.rva)return false;
  std::vector<BYTE> expected(w.bytes,w.bytes+w.size),actual(w.size);
  for(DWORD j=0;j<w.reloc_count;++j){
   DWORD offset=w.relocs[j],value;
   if(offset>w.size||w.size-offset<4)return false;
   memcpy(&value,expected.data()+offset,4);value+=delta;memcpy(expected.data()+offset,&value,4);
  }
  if(!MappedRange(process,base,base+w.rva,w.size,true)||!ReadExact(process,base+w.rva,actual.data(),actual.size())){if(failedRva)*failedRva=w.rva;return false;}
  if(actual!=expected){
   if(failedRva){*failedRva=w.rva;for(DWORD k=0;k<w.size;++k)if(actual[k]!=expected[k]){*failedRva=w.rva+k;if(wanted)*wanted=expected[k];if(actualByte)*actualByte=actual[k];break;}}
   return false;
  }
 }
 return true;
}
// Stock Reset and ShaderRedux V1 share the device and presentation-parameter
// loads. V1 calls its own bridge before forwarding the original device call.
// This is a read-only layout witness, never a HUD hook or a Reset notification.
inline bool ResetLayoutMatches(HANDLE process,DWORD base,DWORD imageSize,
                               const std::vector<CodeSection>& sections){
 static const BYTE reset[]={0x55,0x8b,0xec,0x81,0xec,0xf8,0,0,0,0x8b,0x41,0x0c,0x8b,0x10,0x56,0x83,0xc1,0x24,0x51,0x50,0xff,0x52,0x40};
 constexpr DWORD site=0x9930;
 BYTE actual[sizeof reset];
 if(!InCodeSection(sections,site,sizeof reset)||
    !MappedRange(process,base,base+site,sizeof reset,true)||
    !ReadExact(process,base+site,actual,sizeof actual))return false;
 if(!memcmp(actual,reset,sizeof reset))return true;

 // V1 (A4C4063E): call rel32 at 9942, returning to 9947. Both RVAs
 // and the bridge's module-relative data accesses survive rebasing.
 constexpr DWORD bridge=0x2cc200,data=0x2cd000,span=0x1c;
 constexpr BYTE call[]={0xe8,0xb9,0x28,0x2c,0x00};
 constexpr size_t prefix=sizeof reset-sizeof call;
 if(memcmp(actual,reset,prefix)||memcmp(actual+prefix,call,sizeof call))return false;
 static const BYTE body[]={
  0x52,0x51,0x50,0x53,0x8b,0x5c,0x24,0x10,0x81,0xeb,0x47,0x99,0,0,
  0x83,0xbb,4,0xd0,0x2c,0,0,0x74,0x1e,0xff,0x74,0x24,4,0xff,0x93,0x0c,0xd0,0x2c,0,
  0xc7,0x83,0x14,0xd0,0x2c,0,0,0,0,0,0xc7,0x83,0x18,0xd0,0x2c,0,0,0,0,0,
  0x5b,0x58,0x59,0x5a,0x51,0x50,0xff,0x52,0x40,0xc3
 };
 if(imageSize<data+span||!InCodeSection(sections,bridge,sizeof body))return false;
 // The callback pointer and flags are runtime values. Check storage only.
 constexpr DWORD rw=IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE;
 bool writable=false;
 for(const auto& s:sections)if(s.rva==data&&s.size>=span&&
    (s.characteristics&(rw|IMAGE_SCN_MEM_EXECUTE))==rw)writable=true;
 if(!writable||!MappedRange(process,base,base+data,span,true))return false;
 const hud_manifest::Window window={bridge,sizeof body,body,nullptr,0};
 return MatchWindows(process,base,{&window,1},0,nullptr,nullptr,nullptr);
}
// Corrective rendering inspects camera, device and draw data through native
// offsets. Keep the corresponding layout witnesses with its hook contract.
inline bool RendererLayoutMatches(HANDLE process,DWORD base,DWORD imageSize,
                                  const std::vector<CodeSection>& sections){
 auto at=[&](unsigned i){
  const auto& s=sections[i];
  return bf2oe_renderer::Section{s.rva,s.size,s.characteristics};
 };
 auto check=[&](DWORD rva,DWORD bytes,DWORD flags){
  return bf2oe_renderer::covers(imageSize,static_cast<unsigned>(sections.size()),at,rva,bytes,flags)&&
         MappedRange(process,base,base+rva,bytes,true);
 };
 if(!bf2oe_renderer::hud(check))return false;
 for(const auto& w:hud_manifest::i1windows)if(!check(w.rva,w.size,bf2oe_renderer::Code))return false;
 // The fallback replays the entire draw through 580D. Validate the part
 // after the six hook bytes, not the unrelated device creation sequence.
 static const BYTE drawTail[]={0x8b,0x08,0x57,0x52,0x8b,0x55,0x0c,0x52,0x50,0xff,0x91,0x44,1,0,0};
 static const hud_manifest::Window windows[]={
  {bf2oe_renderer::CameraGetter,sizeof bf2oe_renderer::GetterBytes,bf2oe_renderer::GetterBytes,nullptr,0},
  {0x57ff,sizeof(drawTail),drawTail,nullptr,0},
 };
 for(const auto& w:windows)if(!check(w.rva,w.size,bf2oe_renderer::Code))return false;
 if(!MatchWindows(process,base,{windows,sizeof windows/sizeof *windows},0,nullptr,nullptr,nullptr))return false;

 struct RelativePointer {DWORD location,target;};
 static const RelativePointer pointers[]={{0x20b654,0x8b6d0},{0x1e04b0,bf2oe_renderer::CameraGetter}};
 for(const auto& pointer:pointers){
  DWORD value=0;
  if(pointer.location+sizeof value>imageSize||!check(pointer.target,1,bf2oe_renderer::Code)||
     !MappedRange(process,base,base+pointer.location,sizeof value,true)||
     !ReadExact(process,base+pointer.location,&value,sizeof value)||value!=base+pointer.target)return false;
 }
 return true;
}
enum class ImageKind { Executable, DiagnosticRenderer, ProductRenderer };
inline const hud_manifest::Image* ValidateImageUnchecked(HANDLE process,DWORD base,ImageKind kind) {
 const bool exe=kind==ImageKind::Executable;
 auto reject=[&](const char* stage,DWORD rva=MAXDWORD,BYTE want=0,BYTE got=0)->const hud_manifest::Image*{
  if(rva==MAXDWORD)fprintf(stderr,"local_image_contract stage=%s base=%08lx\n",stage,base);
  else fprintf(stderr,"local_image_contract stage=%s base=%08lx rva=%08lx expected=%02x actual=%02x\n",stage,base,rva,want,got);
  return nullptr;
 };
 if(!process||!base)return reject("arguments");
 IMAGE_DOS_HEADER dos={};
 if(!ReadExact(process,base,&dos,sizeof dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<sizeof(IMAGE_DOS_HEADER)||dos.e_lfanew>0x100000||base>MAXDWORD-static_cast<DWORD>(dos.e_lfanew))return reject("DOS_header");
 IMAGE_NT_HEADERS32 nt={};
 if(!ReadExact(process,base+static_cast<DWORD>(dos.e_lfanew),&nt,sizeof nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
    nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||
    nt.FileHeader.SizeOfOptionalHeader<sizeof(IMAGE_OPTIONAL_HEADER32)||
    (exe&&nt.FileHeader.SizeOfOptionalHeader!=sizeof(IMAGE_OPTIONAL_HEADER32)))return reject("PE32_header");
 const DWORD imageSize=nt.OptionalHeader.SizeOfImage,headers=nt.OptionalHeader.SizeOfHeaders;
 const DWORD sectionAlignment=nt.OptionalHeader.SectionAlignment,fileAlignment=nt.OptionalHeader.FileAlignment;
 const bool isDll=(nt.FileHeader.Characteristics&IMAGE_FILE_DLL)!=0;
 if(!(nt.FileHeader.Characteristics&IMAGE_FILE_EXECUTABLE_IMAGE)||isDll==exe||!imageSize||imageSize>0x40000000||base>MAXDWORD-imageSize||
    !nt.FileHeader.NumberOfSections||nt.FileHeader.NumberOfSections>96||!sectionAlignment||(sectionAlignment&(sectionAlignment-1))||
    !fileAlignment||(fileAlignment&(fileAlignment-1))||sectionAlignment<fileAlignment||imageSize%sectionAlignment||headers<sizeof(IMAGE_DOS_HEADER)||headers>imageSize||headers%fileAlignment)
  return reject("PE32_layout");
 if(!MappedRange(process,base,base+imageSize-1,1,false))return reject("image_mapping_range");
 const uint64_t tableRva=uint64_t(static_cast<DWORD>(dos.e_lfanew))+sizeof(DWORD)+sizeof(IMAGE_FILE_HEADER)+nt.FileHeader.SizeOfOptionalHeader;
 const uint64_t tableBytes=uint64_t(nt.FileHeader.NumberOfSections)*sizeof(IMAGE_SECTION_HEADER);
 if(tableRva+tableBytes>headers||tableRva+tableBytes>imageSize||tableRva>MAXDWORD||base>MAXDWORD-static_cast<DWORD>(tableRva))return reject("section_table_bounds");
 std::vector<IMAGE_SECTION_HEADER> raw(nt.FileHeader.NumberOfSections);
 if(!ReadExact(process,base+static_cast<DWORD>(tableRva),raw.data(),static_cast<SIZE_T>(tableBytes)))return reject("section_table_read");
 std::vector<CodeSection> sections;sections.reserve(raw.size());
 for(const auto& s:raw){
  const DWORD span=(std::max)(s.Misc.VirtualSize,s.SizeOfRawData),rva=s.VirtualAddress;
  if(!span&&!exe)continue;
  if(!span||rva<headers||rva>imageSize||span>imageSize-rva)return reject("section_range");
  sections.push_back({rva,kind==ImageKind::ProductRenderer?bf2oe_renderer::mappedSize(s.Misc.VirtualSize,s.SizeOfRawData):span,s.Characteristics});
 }
 const auto& image=exe?hud_manifest::image0:hud_manifest::image1;
 for(DWORD i=0;i<image.count;++i){
  const auto& w=image.windows[i];
  if(w.rva>imageSize||w.size>imageSize-w.rva||!InCodeSection(sections,w.rva,w.size))
   return reject("hook_window_layout",w.rva);
 }
 DWORD failedRva=MAXDWORD;BYTE wanted=0,got=0;
 const DWORD delta=base-nt.OptionalHeader.ImageBase;
 if(!MatchWindows(process,base,image,delta,&failedRva,&wanted,&got))
  return reject(failedRva==MAXDWORD?"hook_window_layout":"hook_window_bytes",failedRva,wanted,got);
 if(kind==ImageKind::ProductRenderer){
  if(!bf2oe_renderer::headerFits(dos.e_lfanew,nt.FileHeader.NumberOfSections,nt.FileHeader.SizeOfOptionalHeader,headers,imageSize,nt.FileHeader.Characteristics)||
     !RendererLayoutMatches(process,base,imageSize,sections))return reject("renderer_layout");
  // HUD has no Reset hook. Unknown Reset code is diagnostic only.
  if(!ResetLayoutMatches(process,base,imageSize,sections))
   fprintf(stderr,"local_image_contract observation=reset_unknown hud_required_layout=matched\n");
 }
 return &image;
}
// Every target read uses ReadProcessMemory. Keep a narrow SEH boundary as a
// final guard for malformed PE metadata and invalid in-process manifest data.
inline const hud_manifest::Image* ValidateImage(HANDLE process,DWORD base,ImageKind kind) {
 __try {return ValidateImageUnchecked(process,base,kind);}
 __except(EXCEPTION_EXECUTE_HANDLER){fprintf(stderr,"local_image_contract stage=exception base=%08lx\n",base);return nullptr;}
}
}
