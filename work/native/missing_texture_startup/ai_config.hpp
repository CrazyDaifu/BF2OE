#pragma once

// Startup-only configuration of the exact V022 already verified by ai_route.
// No disk write, service/init call, module reference, CRT or hot configuration.
namespace bf2oe_ai_config {
struct Config { DWORD budgetPermille; bool follow; };
struct Operations {
    decltype(&::VirtualQuery) query;
    decltype(&::VirtualProtect) protect;
    decltype(&::FlushInstructionCache) flush;
    decltype(&::GetCurrentProcess) process;
    decltype(&::GetLastError) error;
};
struct State { bool configured; Config value; };
struct Result { bool okay; DWORD error,cleanupError; };
static bool same(const Config& a,const Config& b) {return a.budgetPermille==b.budgetPermille&&a.follow==b.follow;}
static DWORD last(const Operations& p) {const DWORD e=p.error();return e?e:ERROR_WRITE_FAULT;}
static bool readable(const Operations& p,BYTE* base,DWORD rva,DWORD count) {
    BYTE* cursor=base+rva;BYTE* end=cursor+count;
    while(cursor<end) {
        MEMORY_BASIC_INFORMATION m;
        if(p.query(cursor,&m,sizeof(m))!=sizeof(m)||m.AllocationBase!=base||m.Type!=MEM_IMAGE||m.State!=MEM_COMMIT||
           (m.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!m.RegionSize)return false;
        BYTE* next=static_cast<BYTE*>(m.BaseAddress)+m.RegionSize;
        if(next<=cursor)return false;
        cursor=next<end?next:end;
    }
    return true;
}
static bool equal(const BYTE* a,const BYTE* b,DWORD count) {for(DWORD i=0;i<count;++i)if(a[i]!=b[i])return false;return true;}
static void copy(BYTE* dst,const BYTE* src,DWORD count) {for(DWORD i=0;i<count;++i)dst[i]=src[i];}
static bool window(const Operations& p,BYTE* base,DWORD rva,const BYTE* expected,DWORD count) {
    return readable(p,base,rva,count)&&equal(base+rva,expected,count);
}
static void word(BYTE* dst,DWORD value) {for(DWORD i=0;i<4;++i)dst[i]=BYTE(value>>(i*8));}
static bool immutable(const Operations& p,BYTE* base) {
    BYTE budgetOperand[6]={0xdc,0x0d,0,0,0,0};word(budgetOperand+2,DWORD(base)+0x18d000);
    BYTE sharedOperand[6]={0xdc,0x0d,0,0,0,0};word(sharedOperand+2,DWORD(base)+0x139428);
    const BYTE sharedFactor[8]={0x9a,0x99,0x99,0x99,0x99,0x99,0xc9,0x3f};
    const BYTE walk[6]={0x80,0x7d,0x20,0,0x0f,0x85};
    // V022 and matched A19/A7 5765...2F3D9 have this exact independent gate.
    const BYTE a7[62]={0x9c,0x60,0x89,0xf7,0xe8,0,0,0,0,0x5b,0x81,0xeb,0x89,0xac,0x12,0,0x89,0xfa,
        0xc1,0xea,4,0x81,0xe2,0xff,0,0,0,0xc1,0xe2,2,0x8d,0x8b,0,0x19,0x18,0,0x01,0xd1,0x39,0x39,
        0x75,7,0x61,0x9d,0xe9,0x4b,0xca,0xfc,0xff,0x61,0x9d,0x0f,0x8a,0x8d,0xce,0xfc,0xff,
        0xe9,0x3e,0xca,0xfc,0xff};
    BYTE heartbeat[12]={0xdb,0x47,0x0c,0x8b,0x57,0x10,0xff,0x25,0,0,0,0};word(heartbeat+8,DWORD(base)+0x187618);
    const BYTE p6dReplay[12]={0x8d,0x4d,0xf4,0x51,0x89,0xf9,0xe9,0x70,0x6d,0xf7,0xff,0xcc};
    return window(p,base,0xe977c,budgetOperand,6)&&window(p,base,0xc7aea,sharedOperand,6)&&
        window(p,base,0x139428,sharedFactor,8)&&window(p,base,0xf76fc,walk,6)&&window(p,base,0x12ac80,a7,62)&&
        window(p,base,0x182f49,heartbeat,12)&&window(p,base,0x17f2a7,p6dReplay,11);
}
struct Patch { DWORD rva,count,oldProtect; bool change,opened; BYTE before[8],after[8]; };
static void plan(Patch* patches,const Config& config) {
    const DWORD sites[4]={0x18d000,0xbd84a,0xf601c,0xf76f6};
    const BYTE on[3][6]={{0xe9,0xf1,0x56,0x0c,0,0x90},{0xe9,0xdf,0x8f,8,0,0x90},{0xe9,0x65,0xb8,8,0,0x90}};
    // Replay the native displaced FILD/MOV and LEA/PUSH/MOV, not a RET or
    // deletion of their trampolines. Sprint OFF retains the independent A7.
    const BYTE off[3][6]={{0xdb,0x47,0x0c,0x8b,0x57,0x10},{0x8d,0x4d,0xf4,0x51,0x8b,0xcf},{0xe9,0x85,0x35,3,0,0x90}};
    const double factor=double(int(config.budgetPermille))/1000.0;
    for(DWORD i=0;i<4;++i) {
        patches[i].rva=sites[i];patches[i].count=i?6:8;patches[i].opened=false;patches[i].oldProtect=0;
        if(i)copy(patches[i].after,config.follow?on[i-1]:off[i-1],6);
        else copy(patches[i].after,reinterpret_cast<const BYTE*>(&factor),8);
    }
}
static bool restoreProtections(const Operations& p,BYTE* base,Patch* patches,DWORD& cleanup) {
    bool okay=true;
    for(DWORD i=4;i;--i)if(patches[i-1].opened) {
        DWORD ignored;Patch& item=patches[i-1];
        if(!p.protect(base+item.rva,item.count,item.oldProtect,&ignored)){okay=false;cleanup=last(p);}
        else item.opened=false;
    }
    return okay;
}
static void rollback(const Operations& p,BYTE* base,Patch* patches,DWORD& cleanup) {
    // Reopen previously restored pages as needed, then undo only our values.
    bool restored[4]={false,false,false,false};
    for(DWORD i=0;i<4;++i)if(patches[i].change) {
        Patch& item=patches[i];DWORD prior;
        if(!item.opened) {
            if(!p.protect(base+item.rva,item.count,PAGE_EXECUTE_READWRITE,&prior)){cleanup=last(p);continue;}
            item.opened=true;
        }
        copy(base+item.rva,item.before,item.count);
        restored[i]=true;
    }
    restoreProtections(p,base,patches,cleanup);
    // Publish restored instructions only after attempting the original page
    // protections, including when a separate cleanup operation has failed.
    for(DWORD i=0;i<4;++i)if(restored[i]&&!p.flush(p.process(),base+patches[i].rva,patches[i].count))cleanup=last(p);
}
static Result apply(HMODULE module,const Operations& p,State& state,const Config& config,bool reused) {
    Result result={false,ERROR_INVALID_DATA,0};
    if(config.budgetPermille<200||config.budgetPermille>500||(config.budgetPermille%10))return result;
    if(!module||!p.query||!p.protect||!p.flush||!p.process||!p.error){result.error=ERROR_PROC_NOT_FOUND;return result;}
    BYTE* base=reinterpret_cast<BYTE*>(module);
    if(!readable(p,base,0,0x1000)||base[0]!='M'||base[1]!='Z')return result;
    const DWORD peOffset=*reinterpret_cast<const DWORD*>(base+0x3c);
    if(peOffset>0x800)return result;
    const IMAGE_NT_HEADERS32* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+peOffset);
    if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386||
       nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC||nt->OptionalHeader.SizeOfImage<0x18d200)return result;
    if(!immutable(p,base))return result;
    if(reused&&(!state.configured||!same(state.value,config))){result.error=ERROR_ALREADY_EXISTS;return result;}
    Patch patches[4];plan(patches,config);
    Patch expected[4];const Config prior=reused?state.value:Config{300,true};plan(expected,prior);
    // Validate every window before any page protection change or write.
    for(DWORD i=0;i<4;++i) {
        Patch& item=patches[i];
        if(!window(p,base,item.rva,expected[i].after,item.count))return result;
        copy(item.before,base+item.rva,item.count);item.change=!equal(item.before,item.after,item.count);
    }
    for(DWORD i=0;i<4;++i)if(patches[i].change) {
        Patch& item=patches[i];
        if(!p.protect(base+item.rva,item.count,PAGE_EXECUTE_READWRITE,&item.oldProtect)) {
            result.error=last(p);restoreProtections(p,base,patches,result.cleanupError);return result;
        }
        item.opened=true;
    }
    for(DWORD i=0;i<4;++i)if(patches[i].change)copy(base+patches[i].rva,patches[i].after,patches[i].count);
    if(!restoreProtections(p,base,patches,result.cleanupError)) {
        result.error=result.cleanupError;rollback(p,base,patches,result.cleanupError);return result;
    }
    for(DWORD i=0;i<4;++i)if(patches[i].change&&!p.flush(p.process(),base+patches[i].rva,patches[i].count)) {
        result.error=last(p);rollback(p,base,patches,result.cleanupError);return result;
    }
    state.value=config;state.configured=true;result.okay=true;result.error=0;return result;
}
}
