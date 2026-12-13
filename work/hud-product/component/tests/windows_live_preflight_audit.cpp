// READ ONLY target access; never invoke renamed loader, RemoteCall or Freeze.
#define wmain HudLoaderEntry_NOT_INVOKED
#include "../src/loader.cpp"
#undef wmain
#include <cstring>
static std::wstring folder;
static unsigned differences=0;
static void Save(const std::wstring& name,const std::vector<BYTE>& b){
 HANDLE f=CreateFileW((folder+L"\\"+name).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE){printf("EVIDENCE_WRITE_ERROR %lu\n",GetLastError());return;}
 DWORD n=0;BOOL ok=WriteFile(f,b.data(),static_cast<DWORD>(b.size()),&n,nullptr);CloseHandle(f);
 if(!ok||n!=b.size())printf("EVIDENCE_SHORT_WRITE\n");
}
static void Compare(const char* label,DWORD rva,const std::vector<BYTE>& want,const std::vector<BYTE>& actual,bool dump){
 bool equal=want==actual;printf("WINDOW %s rva=%08lx length=%u %s\n",label,rva,unsigned(want.size()),equal?"MATCH":"DIFFERENT");
 if(!equal){++differences;unsigned shown=0;for(size_t i=0;i<want.size()&&i<actual.size();++i)if(want[i]!=actual[i]){
  if(shown++<12)printf("BYTE_DIFF %s rva=%08lx expected=%02x actual=%02x\n",label,rva+DWORD(i),want[i],actual[i]);}
  printf("DIFFERENT_BYTE_COUNT %s %u\n",label,shown);}
 if(dump||!equal){std::wstring stem;for(const char* s=label;*s;++s)stem+=wchar_t(*s);Save(stem+L".expected.bin",want);Save(stem+L".actual.bin",actual);}
}
static bool ImageAudit(HANDLE process,const Module& module,bool exe,const char* label){
 const hud_manifest::Image* image=hud_preflight::ValidateImage(process,module.base,exe?hud_preflight::ImageKind::Executable:hud_preflight::ImageKind::DiagnosticRenderer);
 wprintf(L"IMAGE_PATH %S %s\n",label,module.path.c_str());
 printf("IMAGE_LOCAL_CONTRACT %s accepted=%u base=%08lx module_size=%08lx\n",label,!!image,module.base,module.size);
 if(!image)return false;
 IMAGE_DOS_HEADER dos={};IMAGE_NT_HEADERS32 nt={};
 bool dosread=hud_preflight::ReadExact(process,module.base,&dos,sizeof dos);
 bool ntread=dosread&&dos.e_lfanew>=0&&dos.e_lfanew<=0x100000&&hud_preflight::ReadExact(process,module.base+dos.e_lfanew,&nt,sizeof nt);
 if(!ntread)return false;
 printf("IMAGE_HEADER %s machine=%04x magic=%04x actual_image_size=%08lx\n",label,nt.FileHeader.Machine,nt.OptionalHeader.Magic,nt.OptionalHeader.SizeOfImage);
 bool all=true;DWORD delta=module.base-nt.OptionalHeader.ImageBase;
 for(DWORD i=0;i<image->count;++i){const auto& window=image->windows[i];std::vector<BYTE> expected(window.bytes,window.bytes+window.size),actual(window.size);
  for(DWORD j=0;j<window.reloc_count;++j){DWORD value;memcpy(&value,expected.data()+window.relocs[j],4);value+=delta;memcpy(expected.data()+window.relocs[j],&value,4);}
  bool read=hud_preflight::ReadExact(process,module.base+window.rva,actual.data(),actual.size());char name[100];sprintf_s(name,"%s.local.%lu",label,i);Compare(name,window.rva,expected,actual,!read);
  printf("LOCAL_RELOCS %s count=%lu delta=%08lx\n",name,window.reloc_count,delta);all=all&&read&&expected==actual;
 }
 printf("PRODUCTION_VALIDATE_IMAGE %s %u detailed_windows=%u\n",label,!!image,all);return image&&all;
}
static void MatchAudit(HANDLE process,const PE& pe,DWORD base,DWORD rva,DWORD length,const char* label){
 std::vector<BYTE> expected(pe.image.begin()+rva,pe.image.begin()+rva+length),actual(length);DWORD delta=base-pe.nt.OptionalHeader.ImageBase;const auto& d=pe.nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
 for(DWORD at=0;at<d.Size;){IMAGE_BASE_RELOCATION b;memcpy(&b,pe.image.data()+d.VirtualAddress+at,8);
  for(DWORD j=8;j<b.SizeOfBlock;j+=2){WORD e;memcpy(&e,pe.image.data()+d.VirtualAddress+at+j,2);if((e>>12)!=3)continue;DWORD p=b.VirtualAddress+(e&4095);
   if(p<rva+length&&p+4>rva)printf("EXPORT_INTERSECT_RELOC %s operand=%08lx delta=%08lx\n",label,p,delta);
   if(!hud_loader_checks::ApplyHighlowSlice(pe.image.data(),pe.image.size(),rva,length,p,delta,expected.data(),expected.size())){printf("APPLY_SLICE_INVALID %s\n",label);return;}}
  at+=b.SizeOfBlock;
 }
 bool read=hud_preflight::ReadExact(process,base+rva,actual.data(),actual.size());Compare(label,rva,expected,actual,true);
 printf("PRODUCTION_PE_MATCH %s read=%u result=%u\n",label,read,pe.Match(process,base,rva,length));
}
int wmain(int argc,wchar_t** argv){
 if(argc!=3)return 2;folder=argv[2];if(!CreateDirectoryW(folder.c_str(),nullptr))return 3;
 const DWORD pid=50660;Handle process(OpenProcess(PROCESS_QUERY_INFORMATION|PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid));if(!process.h){printf("OPEN_READONLY_FAILED %lu\n",GetLastError());return 4;}
 FILETIME created,exit,kernel,user;SYSTEMTIME st={};if(!GetProcessTimes(process.h,&created,&exit,&kernel,&user)||!FileTimeToSystemTime(&created,&st))return 5;
 if(st.wYear!=2026||st.wMonth!=10||st.wDay!=24||st.wHour!=1||st.wMinute!=49||st.wSecond!=4||st.wMilliseconds!=130||WaitForSingleObject(process.h,0)!=WAIT_TIMEOUT)return 6;
 printf("OWN_PID=%lu creation_FILETIME=%08lx%08lx LIVE=1 ACCESS=QUERY_RPM_ONLY\n",pid,created.dwHighDateTime,created.dwLowDateTime);
 std::vector<Module> mods;if(!Modules(pid,mods))return 7;const Module* exe=Named(mods,L"BF2.exe"),*rend=Named(mods,L"RendDX9.dll"),*dll=Named(mods,L"hud_live_diagnostic.dll");if(!exe||!rend||!dll)return 8;
 wchar_t path[32768];DWORD n=32768;bool q=QueryFullProcessImageNameW(process.h,0,path,&n)!=FALSE;printf("RUN_PROCESS_PATH_MATCH query=%u match=%u first_module_is_exe=%u\n",q,q&&!_wcsicmp(path,exe->path.c_str()),mods[0].base==exe->base);
 ImageAudit(process.h,*exe,true,"exe");ImageAudit(process.h,*rend,false,"rend");
 PE pe;if(!pe.Open(argv[1]))return 9;char dllhash[65]={};hud_preflight::HashFile(dll->path.c_str(),dllhash);
 wprintf(L"EXISTING_DLL_PATH %s\nEXPECTED_DLL_PATH %s\n",dll->path.c_str(),argv[1]);printf("EXISTING_DLL path_equal=%u samehash=%u sha=%s actual_size=%08lx expected_size=%08lx base=%08lx\n",!_wcsicmp(argv[1],dll->path.c_str()),SameHash(argv[1],dll->path.c_str()),dllhash,dll->size,pe.nt.OptionalHeader.SizeOfImage,dll->base);
 IMAGE_DOS_HEADER dh={};IMAGE_NT_HEADERS32 nh={};hud_preflight::ReadExact(process.h,dll->base,&dh,sizeof dh);hud_preflight::ReadExact(process.h,dll->base+dh.e_lfanew,&nh,sizeof nh);
 printf("DLL_HEADER_FIELDS sig=%08lx/%08lx machine=%04x/%04x optMagic=%04x/%04x time=%08lx/%08lx char=%04x/%04x imagebase=%08lx/%08lx sizeimage=%08lx/%08lx sizeheaders=%08lx/%08lx checksum=%08lx/%08lx entry=%08lx/%08lx\n",nh.Signature,pe.nt.Signature,nh.FileHeader.Machine,pe.nt.FileHeader.Machine,nh.OptionalHeader.Magic,pe.nt.OptionalHeader.Magic,nh.FileHeader.TimeDateStamp,pe.nt.FileHeader.TimeDateStamp,nh.FileHeader.Characteristics,pe.nt.FileHeader.Characteristics,nh.OptionalHeader.ImageBase,pe.nt.OptionalHeader.ImageBase,nh.OptionalHeader.SizeOfImage,pe.nt.OptionalHeader.SizeOfImage,nh.OptionalHeader.SizeOfHeaders,pe.nt.OptionalHeader.SizeOfHeaders,nh.OptionalHeader.CheckSum,pe.nt.OptionalHeader.CheckSum,nh.OptionalHeader.AddressOfEntryPoint,pe.nt.OptionalHeader.AddressOfEntryPoint);
 MatchAudit(process.h,pe,dll->base,0,pe.nt.OptionalHeader.SizeOfHeaders,"dll.header");
 printf("PRODUCTION_LOADED_HEADER_MATCH result=%u (raw header bytes and ordinary Match are reported separately above)\n",pe.MatchLoadedHeaders(process.h,dll->base));
 for(const char* name:{"HudInstall","HudStatus","HudSnapshot","HudStop","HudApply"}){DWORD rva=pe.Export(name);printf("EXPORT_RVA %s %08lx\n",name,rva);if(rva)MatchAudit(process.h,pe,dll->base,rva,64,name);}
 // Exact BC230... known DLL GetStatus returns preferredVA1002C990, previously
 // verified from linked instructions. Read only, never call the export.
 if(!strcmp(dllhash,"bc230483ce1c73972cf45f569fbcf349025e69f1ab8f34020bc1962ac3933893")){
  DWORD address=dll->base+0x2c990;std::vector<BYTE> tx(sizeof(hudtx::Status));bool read=hud_preflight::ReadExact(process.h,address,tx.data(),tx.size());bool zero=true;for(auto b:tx)zero=zero&&!b;
  printf("STATUS_POINTER address=%08lx range=%u aligned=%u read=%u all276zero=%u productionVirgin=%u\n",address,hud_loader_checks::Range(address-dll->base,tx.size(),dll->size),!(address&3),read,zero,hud_loader_checks::VirginStatus(tx.data(),tx.size(),address,dll->base,dll->size));Save(L"Status276.actual.bin",tx);
 }
 printf("READONLY_AUDIT_COMPLETE DIFFERING_WINDOWS=%u NO_RemoteCall_NO_Freeze_NO_WriteProcessMemory\n",differences);return 0;
}
