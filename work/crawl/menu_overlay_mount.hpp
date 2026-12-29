#pragma once
// F-00 fixed mainMenu.swf overlay. Called from the shared FileManager startup
// availability hook, before ClientArchives.con registers mod/base menu archives.
// The package contains only External/FlashMenu/mainMenu.swf; every other Menu
// path falls through to the normal archives. A post-mount VFS readback hash is
// the authority for "overlay active": if the engine resolves an earlier or
// later archive instead, the readback mismatches and the attempt is rejected
// rather than reported as ready.
#include "menu_overlay_bindings.hpp"

struct MenuOverlayStats {
    char magic[8];
    u32 calls,opened,attempts,already,mounts,ready,rejected,missing,packBad,drift,rechecks;
    u32 lastFs,lastMode,lastResult,mountResult,preBytes,preHash,postBytes,postHash,packBytes,packHash;
};
extern "C" __declspec(dllexport) MenuOverlayStats MenuOverlayTelemetry={{'M','N','U','O','V','L','0','1'}};
static long volatile MenuOverlayBusy=0;
static void* menuOverlayVerifiedFs=0;

// Return 0 only for the exact F-00 SWF; 1 invalid fs, 2 missing, 3 read error,
// 4 size/hash mismatch. Reads in bounded chunks so no 2 MiB scratch is needed.
static u32 MenuOverlayReadback(void* fs,u32* bytesOut,u32* hashOut){
    *bytesOut=0;*hashOut=0;
    if(!fs||*(u32*)fs!=0x910950)return 1;
    void* file=0;
    for(u32 attempt=0;attempt<2&&!file;++attempt){
        EngineString name;(*(Ctor*)0x87f46c)(&name,MenuOverlaySwfPath);
        file=((void* (__thiscall*)(void*,EngineString*,u32,u32,u32))(*(u32**)fs)[6])(fs,&name,attempt?0u:2u,0,0);
        (*(Dtor*)0x87f228)(&name);
    }
    if(!file)return 2;
    using Read=u32 (__thiscall*)(void*,void*,u32);
    using Close=void (__thiscall*)(void*);
    static unsigned char chunk[8192];
    u32 total=0,hash=2166136261u,result=0;
    for(u32 guard=0;guard<2048;++guard){
        u32 got=((Read)(*(u32**)file)[4])(file,chunk,sizeof chunk);
        if(!got)break;
        if(got>sizeof chunk||total+got>MenuOverlaySwfBytes+sizeof chunk){result=3;break;}
        for(u32 i=0;i<got;++i)hash=(hash^chunk[i])*16777619u;
        total+=got;
        if(total>=MenuOverlaySwfBytes+sizeof chunk){result=3;break;}
    }
    ((Close)(*(u32**)file)[2])(file);
    *bytesOut=total;*hashOut=hash;
    if(result)return result;
    return total==MenuOverlaySwfBytes&&hash==MenuOverlaySwfFNV?0u:4u;
}

static bool MenuOverlayPackMatches(OwnedResourcePath::Wide (&wide)[OwnedResourcePath::WideCapacity],char (&path)[OwnedResourcePath::Utf8Capacity]){
    if(!OwnedResourcePath::gameFile(wide,MenuOverlayPackPath)||!OwnedResourcePath::utf8(wide,path))return false;
    void* file=OwnedResourcePath::openRead(wide);
    if(!file)return false;
    using Size=u32 (__stdcall*)(void*,u32*);
    using Close=int (__stdcall*)(void*);
    u32 high=0,length=(*(Size*)0x87f198)(file,&high);
    bool ok=!high&&length==MenuOverlayPackBytes;
    u32 hash=2166136261u;
    if(!ok)MenuOverlayTelemetry.packBytes=length;
    else MenuOverlayTelemetry.packBytes=length;
    static unsigned char chunk[8192];
    for(u32 offset=0;ok&&offset<length;){
        u32 n=length-offset;if(n>sizeof chunk)n=sizeof chunk;
        if(!StartupReadFile(file,offset,chunk,n)){ok=false;break;}
        for(u32 i=0;i<n;++i)hash=(hash^chunk[i])*16777619u;
        offset+=n;
    }
    (*(Close*)0x87f15c)(file);
    MenuOverlayTelemetry.packHash=hash;
    return ok&&hash==MenuOverlayPackFNV;
}

static u32 MenuOverlayMount(void* fs,const char* path){
    EngineString zip,prefix;
    (*(Ctor*)0x87f46c)(&zip,path);
    (*(Ctor*)0x87f46c)(&prefix,"Menu");
    u32 result=((u32 (__thiscall*)(void*,const EngineString*,const EngineString*,u32))0x69c300)(fs,&zip,&prefix,1);
    (*(Dtor*)0x87f228)(&prefix);(*(Dtor*)0x87f228)(&zip);
    return result;
}

static void __cdecl MenuOverlayStartupMount(void* fs,u32 mode){
    ++MenuOverlayTelemetry.calls;
    MenuOverlayTelemetry.lastFs=(u32)fs;MenuOverlayTelemetry.lastMode=mode;
    if(!(mode&255)||!fs||*(u32*)fs!=0x910950||!*((unsigned char*)fs+0x6d)){
        MenuOverlayTelemetry.lastResult=1;return;
    }
    ++MenuOverlayTelemetry.opened;
    if(_InterlockedCompareExchange(&MenuOverlayBusy,1,0)){MenuOverlayTelemetry.lastResult=2;return;}
    u32 bytes=0,hash=0;
    u32 pre=MenuOverlayReadback(fs,&bytes,&hash);
    MenuOverlayTelemetry.preBytes=bytes;MenuOverlayTelemetry.preHash=hash;
    if(pre==0){
        if(menuOverlayVerifiedFs==fs)++MenuOverlayTelemetry.rechecks;
        else ++MenuOverlayTelemetry.already;
        ++MenuOverlayTelemetry.ready;menuOverlayVerifiedFs=fs;
        MenuOverlayTelemetry.mountResult=0;MenuOverlayTelemetry.lastResult=0;
        MenuOverlayBusy=0;return;
    }
    if(pre==1){MenuOverlayTelemetry.rejected++;MenuOverlayTelemetry.lastResult=1;MenuOverlayBusy=0;return;}
    if(pre==2)++MenuOverlayTelemetry.missing;
    if(menuOverlayVerifiedFs==fs){
        // The overlay was verified earlier but a later readback no longer sees
        // it: ClientArchives or another archive now resolves a different swf.
        ++MenuOverlayTelemetry.drift;menuOverlayVerifiedFs=0;
    }
    ++MenuOverlayTelemetry.attempts;
    MenuOverlayTelemetry.packBytes=0;MenuOverlayTelemetry.packHash=0;
    OwnedResourcePath::Wide wide[OwnedResourcePath::WideCapacity];
    char path[OwnedResourcePath::Utf8Capacity];
    if(!MenuOverlayPackMatches(wide,path)){
        ++MenuOverlayTelemetry.packBad;++MenuOverlayTelemetry.rejected;
        MenuOverlayTelemetry.mountResult=0;MenuOverlayTelemetry.lastResult=4;MenuOverlayBusy=0;return;
    }
    u32 mounted=MenuOverlayMount(fs,path);
    MenuOverlayTelemetry.mountResult=mounted;
    if(!mounted){
        ++MenuOverlayTelemetry.rejected;MenuOverlayTelemetry.lastResult=5;MenuOverlayBusy=0;return;
    }
    ++MenuOverlayTelemetry.mounts;
    u32 post=MenuOverlayReadback(fs,&bytes,&hash);
    MenuOverlayTelemetry.postBytes=bytes;MenuOverlayTelemetry.postHash=hash;
    if(post==0){
        ++MenuOverlayTelemetry.ready;menuOverlayVerifiedFs=fs;
        MenuOverlayTelemetry.lastResult=0;
    }else{
        ++MenuOverlayTelemetry.rejected;MenuOverlayTelemetry.lastResult=6;
    }
    MenuOverlayBusy=0;
}
