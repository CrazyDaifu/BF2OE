// Direct production PE::Match test. NEVER invoke the renamed loader entry.
#define wmain HudLoaderEntry_NOT_INVOKED
#include "../src/loader.cpp"
#undef wmain
#include <cstring>

static unsigned passed=0,failed=0;
static void Check(const char* name,bool actual,bool expected){
 const bool ok=actual==expected;printf("%s %s actual=%u expected=%u\n",name,ok?"PASS":"FAIL",actual,expected);if(ok)++passed;else ++failed;
}
struct OwnByteMutation {
 BYTE* at;BYTE original;DWORD protection=0;bool changed=false;
 explicit OwnByteMutation(BYTE* p):at(p),original(*p){
  if(VirtualProtect(at,1,PAGE_EXECUTE_READWRITE,&protection)){*at^=1;changed=true;}
 }
 ~OwnByteMutation(){if(changed){*at=original;DWORD ignored;VirtualProtect(at,1,protection,&ignored);}}
};
int wmain(int argc,wchar_t** argv){
 if(argc!=3||wcscmp(argv[1],L"--preferred-image")&&wcscmp(argv[1],L"--os-rebased")&&wcscmp(argv[1],L"--normal-load"))return 2;
 PE pe;if(!pe.Open(argv[2])){printf("PE_OPEN_FAIL %lu\n",GetLastError());return 3;}
 const DWORD preferred=pe.nt.OptionalHeader.ImageBase,size=pe.nt.OptionalHeader.SizeOfImage;
 const bool normal=!wcscmp(argv[1],L"--normal-load");const bool rebased=normal||!wcscmp(argv[1],L"--os-rebased");void* reservation=nullptr;HMODULE mapped=nullptr;BYTE* image=nullptr;
 if(rebased){
  reservation=VirtualAlloc(reinterpret_cast<void*>(preferred),size,MEM_RESERVE,PAGE_NOACCESS);
  if(reservation!=reinterpret_cast<void*>(preferred)){printf("PREFERRED_RESERVE_FAIL %lu\n",GetLastError());return 4;}
  mapped=normal?LoadLibraryW(argv[2]):LoadLibraryExW(argv[2],nullptr,DONT_RESOLVE_DLL_REFERENCES);
  if(!mapped){printf("OWN_DONT_RESOLVE_MAP_FAIL %lu\n",GetLastError());VirtualFree(reservation,0,MEM_RELEASE);return 5;}
  image=reinterpret_cast<BYTE*>(mapped);
  if(reinterpret_cast<DWORD>(image)==preferred){printf("UNEXPECTED_PREFERRED_MAP\n");return 6;}
 }else{
  // Explicit raw preferred-base image, zero relocation delta. This is NOT an
  // initialized OS DLL load or independent loader verification; label it as such.
  image=static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(preferred),size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  if(image!=reinterpret_cast<BYTE*>(preferred)){printf("PREFERRED_IMAGE_ALLOC_FAIL %lu\n",GetLastError());return 7;}
  memcpy(image,pe.image.data(),size);
 }
 const DWORD base=reinterpret_cast<DWORD>(image);
 printf("MAPPING mode=%s DllMain=%s HudInstall=NEVER_CALLED\n",normal?"NORMAL_LOAD_LIBRARY":rebased?"DONT_RESOLVE":"RAW_PREFERRED",normal?"RUN":"NOT_RUN");
 IMAGE_DOS_HEADER dos;memcpy(&dos,image,sizeof dos);IMAGE_NT_HEADERS32 live;memcpy(&live,image+dos.e_lfanew,sizeof live);
 printf("HEADER ImageBase file=%08lx loaded=%08lx actual_mapping=%08lx SizeOfImage file=%08lx loaded=%08lx\n",preferred,live.OptionalHeader.ImageBase,base,size,live.OptionalHeader.SizeOfImage);
 bool header=pe.MatchLoadedHeaders(GetCurrentProcess(),base);
 Check("full_header_normalized_guard",header,true);
 Check("ordinary_Match_keeps_strict_header_semantics",pe.Match(GetCurrentProcess(),base,0,pe.nt.OptionalHeader.SizeOfHeaders),!rebased);
 DWORD differing=0;for(DWORD i=0;i<pe.nt.OptionalHeader.SizeOfHeaders;++i)if(image[i]!=pe.image[i])++differing;
 printf("HEADER differing_bytes=%lu\n",differing);
 for(DWORD i=0;i<pe.nt.OptionalHeader.SizeOfHeaders;++i)if(image[i]!=pe.image[i]){printf("HEADER_FIRST_DIFF offset=%08lx expected=%02x actual=%02x ImageBase_field_offset=%08lx\n",i,pe.image[i],image[i],dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,ImageBase));break;}
 Check("SizeOfImage_guard",live.OptionalHeader.SizeOfImage==size,true);
 // Exercise the production loaded-header entry; never mutate expected headers.
 const DWORD imageBaseOffset=dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,ImageBase);
 {OwnByteMutation mutation(image+imageBaseOffset);if(!mutation.changed)return 10;Check("wrong_ImageBase_rejected",pe.MatchLoadedHeaders(GetCurrentProcess(),base),false);}
 {OwnByteMutation mutation(image+dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,SizeOfImage));if(!mutation.changed)return 10;Check("wrong_SizeOfImage_rejected",pe.MatchLoadedHeaders(GetCurrentProcess(),base),false);}
 {OwnByteMutation mutation(image);if(!mutation.changed)return 10;Check("other_header_byte_rejected",pe.MatchLoadedHeaders(GetCurrentProcess(),base),false);}
 const auto savedFileImage=pe.image;
 auto malformed=[&](const char* name,size_t offset,const void* value,size_t bytes){memcpy(pe.image.data()+offset,value,bytes);Check(name,pe.MatchLoadedHeaders(GetCurrentProcess(),base),false);pe.image=savedFileImage;};
 LONG negative=-1,past=static_cast<LONG>(pe.nt.OptionalHeader.SizeOfHeaders-1),huge=0x7fffffff;
 malformed("negative_NT_offset_rejected",offsetof(IMAGE_DOS_HEADER,e_lfanew),&negative,4);
 malformed("truncated_NT_header_rejected",offsetof(IMAGE_DOS_HEADER,e_lfanew),&past,4);
 malformed("huge_NT_offset_rejected",offsetof(IMAGE_DOS_HEADER,e_lfanew),&huge,4);
 WORD wrongOptional=0,wrongMagic=IMAGE_NT_OPTIONAL_HDR64_MAGIC,sections=96;
 malformed("invalid_optional_size_rejected",dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,FileHeader)+offsetof(IMAGE_FILE_HEADER,SizeOfOptionalHeader),&wrongOptional,2);
 malformed("PE64_header_rejected",dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,OptionalHeader)+offsetof(IMAGE_OPTIONAL_HEADER32,Magic),&wrongMagic,2);
 malformed("section_table_past_headers_rejected",dos.e_lfanew+offsetof(IMAGE_NT_HEADERS32,FileHeader)+offsetof(IMAGE_FILE_HEADER,NumberOfSections),&sections,2);
 DWORD offset=0;
 Check("short_DOS_header_rejected",hud_loader_checks::HeaderImageBaseOffset(pe.image.data(),pe.image.size(),sizeof(IMAGE_DOS_HEADER)-1,offset),false);
 Check("header_length_past_image_rejected",hud_loader_checks::HeaderImageBaseOffset(pe.image.data(),pe.image.size(),size+1,offset),false);
 Check("normalization_on_code_window_rejected",pe.Match(GetCurrentProcess(),base,pe.Export("HudStatus"),64,true),false);
 if(mapped){wchar_t ownPath[32768];DWORD n=GetModuleFileNameW(mapped,ownPath,32768);Check("same_path_guard",n&&n<32768&&!_wcsicmp(ownPath,argv[2]),true);Check("same_hash_guard",n&&SameHash(argv[2],ownPath),true);}
 else {Check("same_path_guard_raw_file",SameHash(argv[2],argv[2]),true);}
 // Pinned trusted DLL's statically established module-local Status RVA; no export call.
 const DWORD statusRva=0x2c990;BYTE virgin[sizeof(hudtx::Status)]={};
 bool read=hud_preflight::ReadExact(GetCurrentProcess(),base+statusRva,virgin,sizeof virgin);
 Check("entire_module_local_Status_zero",read&&hud_loader_checks::VirginStatus(virgin,sizeof virgin,base+statusRva,base,size),true);
 virgin[sizeof virgin-1]=1;Check("nonzero_Status_rejected",hud_loader_checks::VirginStatus(virgin,sizeof virgin,base+statusRva,base,size),false);
 Check("outside_module_Status_rejected",hud_loader_checks::VirginStatus(virgin,sizeof virgin,base+size,base,size),false);
 printf("OWN_PROCESS=%lu mode=%s preferred=%08lx actual=%08lx delta=%08lx DllMain=%s exports=NOT_CALLED\n",GetCurrentProcessId(),normal?"NORMAL_LOAD_LIBRARY":rebased?"OS_DONT_RESOLVE_REBASED":"RAW_PREFERRED_IMAGE",preferred,base,base-preferred,normal?"RUN":"NOT_RUN");
 const char* names[]={"HudInstall","HudStatus","HudSnapshot","HudStop","HudApply"};
 for(auto name:names){DWORD rva=pe.Export(name);Check(name,rva&&pe.Match(GetCurrentProcess(),base,rva,64),true);}
 // Use the actual offending linked HIGHLOW slot, discovered from relocation
 // records rather than copied relocation arithmetic in the test implementation.
 const DWORD status=pe.Export("HudStatus");DWORD slot=0,encoded=0;WORD oldEntry=0;
 const auto& d=pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
 for(DWORD at=0;at<d.Size;){
  IMAGE_BASE_RELOCATION b;memcpy(&b,pe.image.data()+d.VirtualAddress+at,sizeof b);
  if(b.SizeOfBlock<8||b.SizeOfBlock>d.Size-at)return 8;
  for(DWORD i=8;i<b.SizeOfBlock;i+=2){WORD e;memcpy(&e,pe.image.data()+d.VirtualAddress+at+i,2);DWORD p=b.VirtualAddress+(e&4095);
   if((e>>12)==3 && p<status+64 && p+4>status+64){slot=p;encoded=d.VirtualAddress+at+i;oldEntry=e;break;}}
  if(slot)break;at+=b.SizeOfBlock;
 }
 if(!slot){printf("OFFENDING_LINKED_RELOCATION_NOT_FOUND\n");return 9;}
 printf("ACTUAL_CROSSING_HIGHLOW_RVA=%08lx default_window=[%08lx,%08lx)\n",slot,status,status+64);
 Check("left_partial_HIGHLOW",pe.Match(GetCurrentProcess(),base,slot+1,3),true);
 Check("right_partial_HIGHLOW",pe.Match(GetCurrentProcess(),base,slot-1,2),true);
 Check("both_partial_HIGHLOW",pe.Match(GetCurrentProcess(),base,slot+1,2),true);
 {OwnByteMutation mutation(image+status);if(!mutation.changed)return 10;Check("tampered_export_byte_rejected",pe.Match(GetCurrentProcess(),base,status,64),false);}
 {OwnByteMutation mutation(image+slot+1);if(!mutation.changed)return 10;Check("tampered_intersection_byte_rejected",pe.Match(GetCurrentProcess(),base,slot+1,2),false);}
 {OwnByteMutation mutation(image+slot);if(!mutation.changed)return 10;Check("outside_intersection_ignored",pe.Match(GetCurrentProcess(),base,slot+1,2),true);}
 Check("range_past_image_rejected",pe.Match(GetCurrentProcess(),base,size+1,64),false);
 WORD unsupported=static_cast<WORD>((oldEntry&4095)|(4<<12));memcpy(pe.image.data()+encoded,&unsupported,2);
 Check("unsupported_relocation_type_rejected",pe.Match(GetCurrentProcess(),base,status,64),false);memcpy(pe.image.data()+encoded,&oldEntry,2);
 const DWORD originalDir=pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress;
 pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress=size+1;
 Check("invalid_relocation_directory_rejected",pe.Match(GetCurrentProcess(),base,status,64),false);
 pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress=originalDir;
 Check("original_restored_HudStatus",pe.Match(GetCurrentProcess(),base,status,64),true);
 if(mapped)FreeLibrary(mapped);else VirtualFree(image,0,MEM_RELEASE);
 if(reservation)VirtualFree(reservation,0,MEM_RELEASE);
 printf("SUMMARY pass=%u fail=%u No_game_No_device_No_remote_process_No_HudInstall\n",passed,failed);
 return failed?1:0;
}
