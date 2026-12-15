#pragma once
#include "catalog.hpp"
// Caller is BF2OE's shared startup permit observer.
namespace SmokeVfs {
static long volatile busy;
static void* mounted;
static volatile u32 mountedGeneration;
static const char* lastStatus="mount: waiting for file manager permit\r\n";
inline const char* status(){return lastStatus;}
static bool fail(const char* message){lastStatus=message;return false;}
static unsigned char buffer[32768];
inline u32 digest(const unsigned char* data,u32 size,u32 h=2166136261u){
    for(u32 j=0;j<size;++j)h=(h^data[j])*16777619u;
    return h;
}
// Physical package validation is independent of the scratch area for VFS entries.
static bool archiveMatches(void* file) {
    static unsigned char chunk[8192];
    u32 hash=2166136261u;
    for(u32 offset=0;offset<SmokeOcclusion::packBytes;){
        u32 n=SmokeOcclusion::packBytes-offset;
        if(n>sizeof chunk)n=sizeof chunk;
        if(!StartupReadFile(file,offset,chunk,n))return fail("mount: Smoke.zip read failed\r\n");
        hash=digest(chunk,n,hash);
        offset+=n;
    }
    return hash==SmokeOcclusion::packHash || fail("mount: Smoke.zip content mismatch\r\n");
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
    return got==bytes && digest(buffer,got)==hash ? Match:Wrong;
}
static Result marker(void* fs){
    return check(fs,"bf2oe_fog_v1/meta/native.identity",36,SmokeOcclusion::markerHash,0);
}
static bool current(){
    if(!mounted)return false;
    if(mounted!=*(void**)0x9ffca8)return fail("mount: file manager changed\r\n");
    Result state=marker(mounted);
    if(state!=Match)return fail(state==Missing?"mount: marker lost\r\n":"mount: marker changed\r\n");
    lastStatus="mount: ready\r\n";
    return true;
}
static bool ensure(void* fs){
    mounted=nullptr;
    Result state=marker(fs);
    if(state==Wrong)return fail("mount: virtual prefix already occupied\r\n");
    if(state==Missing){
        OwnedResourcePath::Wide wide[OwnedResourcePath::WideCapacity];
        char path[OwnedResourcePath::Utf8Capacity];
        if(!OwnedResourcePath::gameFile(wide,"BF2OE\\resources\\Smoke.zip"))
            return fail("mount: game path unavailable or too long\r\n");
        if(!OwnedResourcePath::utf8(wide,path))return fail("mount: UTF-8 conversion failed\r\n");
        void* file=OwnedResourcePath::openRead(wide);
        if(!file)return fail("mount: Smoke.zip missing or unreadable\r\n");
        using Size=u32(__stdcall*)(void*,u32*);
        using Close=int(__stdcall*)(void*);
        u32 high=0,len=(*(Size*)0x87f198)(file,&high);
        bool ok=(!high && len==SmokeOcclusion::packBytes) ?
            archiveMatches(file) : fail("mount: Smoke.zip size mismatch\r\n");
        if(ok){
            EngineString zip,prefix;
            (*(Ctor*)0x87f46c)(&zip,path);
            (*(Ctor*)0x87f46c)(&prefix,"bf2oe_fog_v1");
            using Mount=u32(__thiscall*)(void*,EngineString*,EngineString*,u32);
            ok=((Mount)0x69c300)(fs,&zip,&prefix,1)!=0;
            (*(Dtor*)0x87f228)(&prefix);(*(Dtor*)0x87f228)(&zip);
            if(!ok)fail("mount: BF2 rejected Smoke.zip\r\n");
        }
        (*(Close*)0x87f15c)(file);
    if(!ok)return false;
        state=marker(fs);
        if(state!=Match)return fail(state==Missing?"mount: marker unavailable after mount\r\n":
                                                   "mount: marker mismatch after mount\r\n");
    }
    mounted=fs;
    mountedGeneration=mountedGeneration+1;
    lastStatus="mount: ready\r\n";
    return true;
}
}
extern "C" __declspec(dllexport) void __fastcall SmokeZipPermit(void* fs,u32 mode){
    if(SmokeMountEnabled!=1 || !(mode&255))return;
    if(_InterlockedCompareExchange(&SmokeVfs::busy,1,0))return;
    // No permanent failure latch. Retry on the next permit, never from a simulation tick.
    if(!fs || *(u32*)fs!=0x910950 || !*((unsigned char*)fs+0x6d))
        SmokeVfs::fail("mount: invalid file manager or permit\r\n");
    else SmokeVfs::ensure(fs);
    SmokeVfs::busy=0;
}
