#pragma once
// Caller is BF2OE's shared startup permit observer.
namespace SmokeVfs {
static long volatile busy;
static void* mounted;
static unsigned char buffer[32768];
inline u32 digest(u32 size){
    u32 h=2166136261u;
    for(u32 j=0;j<size;++j)h=(h^buffer[j])*16777619u;
    return h;
}
enum Result {Missing,Wrong,Match};
static Result check(void* fs,const char* name,u32 bytes,u32 hash,u32 flags){
    if(!fs || *(u32*)fs!=0x910950 || bytes>=sizeof buffer)return Wrong;
    EngineString s;(*(Ctor*)0x87f46c)(&s,name);
    using Open=void*(__thiscall*)(void*,EngineString*,u32,u32,u32);
    void* f=((Open)(*(u32**)fs)[6])(fs,&s,2,0,flags);
    (*(Dtor*)0x87f228)(&s);
    if(!f)return Missing;
    using Read=u32(__thiscall*)(void*,void*,u32);
    using Size=u32(__thiscall*)(void*);
    u32 size=((Size)(*(u32**)f)[14])(f);
    u32 got=size==bytes?((Read)(*(u32**)f)[4])(f,buffer,bytes):0;
    ((void(__thiscall*)(void*))(*(u32**)f)[2])(f);
    return got==bytes && digest(got)==hash ? Match:Wrong;
}
static Result marker(void* fs){
    return check(fs,"bf2oe_fog_v1/meta/native.identity",36,188329622u,0);
}
static bool current(){
    return mounted && mounted==*(void**)0x9ffca8 && marker(mounted)==Match;
}
static bool ensure(void* fs){
    mounted=nullptr;
    Result state=marker(fs);
    if(state==Wrong)return false;
    if(state==Missing){
        SmokeStartupOps ops;
        char path[512];
        if(!ops.exeDirectory(path,sizeof path))return false;
        const char tail[]="BF2OE\\resources\\Smoke.zip";
        u32 n=0;while(path[n])++n;
        if(n+sizeof tail>sizeof path)return false;
        for(u32 i=0;i<sizeof tail;++i)path[n+i]=tail[i];
        if(!ops.archiveExists(path))return false;
        using Size=u32(__stdcall*)(void*,u32*);
        using Close=int(__stdcall*)(void*);
        u32 high=0,len=(*(Size*)0x87f198)(ops.archive,&high);
        bool ok=!high && len==28416 && len<=sizeof buffer &&
                StartupReadFile(ops.archive,0,buffer,len) && digest(len)==2376902150u;
        if(ok){
            EngineString zip,prefix;
            (*(Ctor*)0x87f46c)(&zip,path);
            (*(Ctor*)0x87f46c)(&prefix,"bf2oe_fog_v1");
            using Mount=u32(__thiscall*)(void*,EngineString*,EngineString*,u32);
            ok=((Mount)0x69c300)(fs,&zip,&prefix,1)!=0;
            (*(Dtor*)0x87f228)(&prefix);(*(Dtor*)0x87f228)(&zip);
        }
        (*(Close*)0x87f15c)(ops.archive);
        if(!ok || marker(fs)!=Match)return false;
    }
    mounted=fs;
    return true;
}
}
extern "C" __declspec(dllexport) void __fastcall SmokeZipPermit(void* fs,u32 mode){
    if(SmokeMountEnabled!=1 || !(mode&255) || !fs ||
       *(u32*)fs!=0x910950 || !*((unsigned char*)fs+0x6d))return;
    if(_InterlockedCompareExchange(&SmokeVfs::busy,1,0))return;
    SmokeVfs::ensure(fs);
    SmokeVfs::busy=0;
}
