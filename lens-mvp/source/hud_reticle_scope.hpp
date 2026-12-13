#pragma once
#include "hud_reticle_policy.hpp"
#include "hud_gui_reference.hpp"
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace bf2oe_hud_reticle {
using Active=unsigned (__cdecl*)();
using Submit=bool (__thiscall*)(void*,void*,void*,void*);
using Flush=void (__thiscall*)(void*);
using Paint=void (__thiscall*)(void*,void*,const void*,const void*,const void*,void*);
constexpr unsigned CullTable=0x5386c8,CullPaint=0x435df0;
constexpr unsigned EqualTable=0x5328c0,OrTable=0x532938,AndTable=0x5329b0,NotTable=0x532a28;
constexpr unsigned IntTable=0x54afc8,IntRefTable=0x54b050;
constexpr unsigned Excluded=~0u;
constexpr unsigned PictureSubmit=0x3acbbc,ContextSubmit=0x42d790;
constexpr unsigned DrawerGlobal=0x247c38,DrawerTable=0x20b640,DrawerFlush=0x8cfd0;
constexpr unsigned MemeTextureTable=0x20b280,PictureTable=0x535128;

static BYTE* gameBase=nullptr;
static BYTE* rendererBase=nullptr;
static Active active=nullptr;
static __declspec(thread) unsigned insideReticleFlush=0;
static __declspec(thread) unsigned paintReference=0;
inline unsigned current_index(){return insideReticleFlush;}
inline bool current(){return current_index()!=0;}

inline bool image_range(BYTE* base,unsigned end){
    if(!base)return false;
    auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<=0||dos->e_lfanew>4096)return false;
    auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(base+dos->e_lfanew);
    return nt->Signature==IMAGE_NT_SIGNATURE&&nt->FileHeader.Machine==IMAGE_FILE_MACHINE_I386&&
        nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR32_MAGIC&&nt->OptionalHeader.SizeOfImage>=end;
}
inline bool matches(BYTE* game,BYTE* renderer){
    __try{
        // Picture::drawSelf submits its texture (+8), current context (EBX),
        // system and quad. This primary call excludes the optional border.
        static const BYTE pictureCall[]={0x8b,0x4e,0x08,0x8b,0x55,0x08,0x8b,0x5d,0x18,0x8d,0x85,
            0x50,0xfe,0xff,0xff,0x50,0x51,0x52,0x8b,0xcb,0xe8,0xcf,0x0b,0x08,0x00};
        static const BYTE submitToDrawer[]={0x52,0x50,0xe8,0xb8,0x2a,0x00,0x00,0xb0,0x01,0x5d,0xc2,0x08,0x00};
        static const BYTE getName[]={0x83,0x79,0x48,0x10,0x72,0x04,0x8b,0x41,0x34,0xc3,0x8d,0x41,0x34,0xc3};
        static const BYTE flushFlags[]={0x80,0x7b,0x11,0x00,0x0f,0x85,0x83,0x02,0x00,0x00,0x80,0x7b,0x5c,0x00,
                                       0x0f,0x84,0x79,0x02,0x00,0x00,0x80,0x7b,0x54,0x00};
        static const BYTE drawBatch[]={0x6a,0x04,0xd1,0xea,0x52,0xe8,0x46,0x86,0xf7,0xff,0x8b,0x43,0x60};
        static const BYTE paintPrefix[]={0x55,0x8b,0xec,0x83,0xec,0x1c,0x56,0x8b,0xf1,0x83,0x7e,0x04,0x00};
        return image_range(game,0x610890+4)&&
            *reinterpret_cast<BYTE**>(game+CullTable+0x54)==game+CullPaint&&
            !memcmp(game+CullPaint,paintPrefix,sizeof paintPrefix)&&image_range(renderer,DrawerGlobal+4)&&
            !memcmp(game+0x3acba8,pictureCall,sizeof pictureCall)&&
            *reinterpret_cast<BYTE**>(game+PictureTable+0x68)==game+0x3acab0&&
            *reinterpret_cast<BYTE**>(renderer+MemeTextureTable+0x1c)==renderer+0x89190&&
            *reinterpret_cast<BYTE**>(renderer+MemeTextureTable+0x20)==renderer+0x89d10&&
            !memcmp(renderer+0x89d10,getName,sizeof getName)&&renderer[0x891bb]==0x8b&&renderer[0x891bc]==0x0d&&
            *reinterpret_cast<BYTE**>(renderer+0x891bd)==renderer+DrawerGlobal&&
            !memcmp(renderer+0x891c1,submitToDrawer,sizeof submitToDrawer)&&
            *reinterpret_cast<BYTE**>(renderer+DrawerTable+0x10)==renderer+DrawerFlush&&
            !memcmp(renderer+0x8cfdc,flushFlags,sizeof flushFlags)&&
            !memcmp(renderer+0x8d190,drawBatch,sizeof drawBatch);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Builder-authored EQUAL GuiIndex N is an EqualData(IntData N, IntRefData
// &GuiIndex). OR and AND nest those operands. Other bindings cannot prove an
// ADS reference. A mismatched nested GUI branch stays excluded while fading.
inline unsigned expression(BYTE* data,const unsigned* gui,unsigned depth){
    if(!data)return 0;
    if(depth>=16)return Excluded;
    BYTE* vt=*reinterpret_cast<BYTE**>(data);
    if(vt==gameBase+EqualTable){
        BYTE* number=*reinterpret_cast<BYTE**>(data+8);
        BYTE* ref=*reinterpret_cast<BYTE**>(data+12);
        if(!number||!ref||*reinterpret_cast<BYTE**>(number)!=gameBase+IntTable||
           *reinterpret_cast<BYTE**>(ref)!=gameBase+IntRefTable||
           *reinterpret_cast<unsigned**>(ref+8)!=gui)return 0;
        const unsigned expected=*reinterpret_cast<unsigned*>(number+8);
        return expected&&expected==*gui?expected:Excluded;
    }
    if(vt==gameBase+NotTable){
        return expression(*reinterpret_cast<BYTE**>(data+8),gui,depth+1)?Excluded:0;
    }
    if(vt!=gameBase+AndTable&&vt!=gameBase+OrTable)return 0;
    unsigned a=expression(*reinterpret_cast<BYTE**>(data+8),gui,depth+1);
    unsigned b=expression(*reinterpret_cast<BYTE**>(data+12),gui,depth+1);
    if(vt==gameBase+AndTable&&(a==Excluded||b==Excluded))return Excluded;
    if(a&&a!=Excluded)return a;
    if(b&&b!=Excluded)return b;
    return a|b;
}
inline unsigned live_reference(void* node){
    __try{
        unsigned* gui=bf2oe_hud_gui::current_slot(gameBase);
        return gui?expression(*reinterpret_cast<BYTE**>(static_cast<BYTE*>(node)+8),gui,0):Excluded;
    }__except(EXCEPTION_EXECUTE_HANDLER){return Excluded;}
}
static void __fastcall cull_paint(void* node,void*,void* system,const void* state,
                                 const void* bounds,const void* clip,void* context){
    const auto original=reinterpret_cast<Paint>(gameBase+CullPaint);
    const unsigned saved=paintReference;
    if(!active||saved==Excluded){original(node,system,state,bounds,clip,context);return;}
    const unsigned here=live_reference(node);
    if(!here){original(node,system,state,bounds,clip,context);return;}
    paintReference=saved&&saved!=here?Excluded:here;
    __try{original(node,system,state,bounds,clip,context);}
    __finally{paintReference=saved;}
}
// The HUD layout reader can identify our transparent Show wrapper while still
// rejecting an unrelated replacement. The original entry itself stays intact.
extern "C" uintptr_t __cdecl BF2OE_ResolveNativeHudShowDraw(uintptr_t game, uintptr_t observed){
    if(!active||reinterpret_cast<uintptr_t>(gameBase)!=game||
       observed!=reinterpret_cast<uintptr_t>(&cull_paint))return 0;
    __try{
        const auto* slot=reinterpret_cast<const volatile uintptr_t*>(gameBase+CullTable+0x54);
        return *slot==observed?game+CullPaint:0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline bool bounded(const char* s,unsigned limit){
    if(!s)return false;
    for(unsigned i=0;i<limit;++i)if(!s[i])return i!=0;
    return false;
}
inline BYTE* reticle_drawer(void* picture,void* handle){
    __try{
        auto* leaf=static_cast<BYTE*>(picture);auto* tex=static_cast<BYTE*>(handle);
        if(!leaf||!tex||*reinterpret_cast<BYTE**>(leaf)!=gameBase+PictureTable||
           *reinterpret_cast<void**>(leaf+8)!=handle||*reinterpret_cast<BYTE**>(tex)!=rendererBase+MemeTextureTable)return nullptr;
        // The current MemeTexture handle carries the original logical name
        // even if several HUD pictures share one atlas/native D3D texture.
        const unsigned length=*reinterpret_cast<unsigned*>(tex+0x44),capacity=*reinterpret_cast<unsigned*>(tex+0x48);
        if(!length||length>511||length>capacity||(capacity<16&&capacity!=15))return nullptr;
        const char* name=capacity<16?reinterpret_cast<char*>(tex+0x34):*reinterpret_cast<char**>(tex+0x34);
        const char* node=*reinterpret_cast<const char**>(leaf+0x18);
        if(!name||name[length]!=0||!bounded(node,256)||!logical_reticle(node,name))return nullptr;
        BYTE* drawer=*reinterpret_cast<BYTE**>(rendererBase+DrawerGlobal);
        if(!drawer||*reinterpret_cast<BYTE**>(drawer)!=rendererBase+DrawerTable||
           drawer[0x11]||!drawer[0x5c]||drawer[0x54])return nullptr;
        return drawer;
    }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
inline bool isolated_submit(BYTE* drawer,Submit submit,Flush flush,
                            void* context,void* system,void* texture,void* quad,unsigned reference){
    auto* pending=reinterpret_cast<unsigned*>(drawer+0x60);
    // Flush other pictures before enabling the scoped marker. A fresh primary
    // picture is at most one native quad, so submission cannot overflow an
    // empty batch. QuadDrawer's single color draw occurs in the final flush.
    if(*pending)flush(drawer);
    if(*pending)return submit(context,system,texture,quad);
    const bool result=submit(context,system,texture,quad);
    if(*pending){
        const unsigned saved=insideReticleFlush;
        insideReticleFlush=reference;
        __try{flush(drawer);}__finally{insideReticleFlush=saved;}
    }
    return result;
}
inline bool __fastcall picture_submit(void* context,void* picture,void* system,void* texture,void* quad){
    const auto submit=reinterpret_cast<Submit>(gameBase+ContextSubmit);
    if(!active||!paintReference||paintReference==Excluded)return submit(context,system,texture,quad);
    BYTE* drawer=reticle_drawer(picture,texture);
    if(!drawer||active()!=paintReference)return submit(context,system,texture,quad);
    return isolated_submit(drawer,submit,reinterpret_cast<Flush>(rendererBase+DrawerFlush),
                           context,system,texture,quad,paintReference);
}
static __declspec(naked) void picture_thunk(){__asm{
    mov edx,esi
    jmp picture_submit
}}
inline bool install(HMODULE gameModule,HMODULE rendererModule,Active enabled){
    auto* game=reinterpret_cast<BYTE*>(gameModule);
    auto* renderer=reinterpret_cast<BYTE*>(rendererModule);
    if(gameBase)return gameBase==game&&rendererBase==renderer&&active==enabled;
    if(!enabled||!matches(game,renderer))return false;
    BYTE* call=game+PictureSubmit;
    HMODULE pinned=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                           reinterpret_cast<LPCWSTR>(&picture_thunk),&pinned))return false;
    BYTE** slot=reinterpret_cast<BYTE**>(game+CullTable+0x54);
    DWORD protection=0,cullProtection=0,ignored=0;
    if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection))return false;
    if(!VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&cullProtection)){
        VirtualProtect(call,5,protection,&ignored);return false;
    }
    if(!matches(game,renderer)){
        VirtualProtect(slot,sizeof(*slot),cullProtection,&ignored);
        VirtualProtect(call,5,protection,&ignored);return false;
    }
    gameBase=game;rendererBase=renderer;
    const DWORD original=*reinterpret_cast<DWORD*>(call+1);
    const DWORD offset=DWORD(reinterpret_cast<uintptr_t>(&picture_thunk)-reinterpret_cast<uintptr_t>(call+5));
    *slot=reinterpret_cast<BYTE*>(&cull_paint);
    memcpy(call+1,&offset,4);
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),call,5)!=FALSE;
    const bool cullRestored=VirtualProtect(slot,sizeof(*slot),cullProtection,&ignored)!=FALSE;
    const bool codeRestored=VirtualProtect(call,5,protection,&ignored)!=FALSE;
    if(flushed&&cullRestored&&codeRestored){active=enabled;return true;}
    // Leave both thunks transparent until all sites are installed. The module
    // remains pinned even if protection restoration prevents full rollback.
    DWORD unused=0;
    if(VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&unused)){
        *slot=game+CullPaint;VirtualProtect(slot,sizeof(*slot),cullProtection,&ignored);
    }
    if(VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&unused)){
        memcpy(call+1,&original,4);FlushInstructionCache(GetCurrentProcess(),call,5);
        VirtualProtect(call,5,protection,&ignored);
    }
    return false;
}
}
