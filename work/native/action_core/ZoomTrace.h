#pragma once
struct ZoomTraceRow {u32 sequence,clock,caller,level,previous,ammoState,weapon,localWeapon,aim,keep;};
struct ZoomTraceNative {u32 count;ZoomTraceRow rows[64];};
extern "C" ZoomTraceNative ModernZoomTrace={0};
static void __cdecl RecordZoom(void* complete,u32 caller,u32 level) {
    if(!RuntimeConfig.modernReload&&!RuntimeConfig.aimMode)return;
    void* z=(u8*)complete+0x10;void* w=field<void*>(complete,0xc);
    void* actor=local_actor();void* local=actor?inspect_weapon(actor):0;
    void* a=reload_ammo(w);
    u32 seq=ModernZoomTrace.count+1;ZoomTraceRow& r=ModernZoomTrace.rows[(seq-1)&63];
    r.sequence=0;r.clock=clock_ms();r.caller=caller;r.level=level;
    r.previous=field<u32>(z,0xc);r.ammoState=a?field<u32>(a,0x3c):0xffffffff;
    r.weapon=(u32)w;r.localWeapon=(u32)local;r.aim=aim_held;
    void* ac=w?field<void*>(w,0x1a4):0;void* ctx=ac?field<void*>(ac,4):0;
    r.keep=(bolt_template(z)?1:0)|(ctx&&(field<u32>(ctx,8)&4)?2:0)|(ctx&&playing_message(ctx,4)?4:0)|(ctx&&playing_message(ctx,32)?8:0)|(a&&field<u32>(a,0x3c)==1?16:0)|(field<u8>(z,0x1c)?32:0)|(eligible(z)?64:0);
    r.sequence=seq;ModernZoomTrace.count=seq;
}
// Call the displaced prologue through this trampoline so the original setter
// remains authoritative. Its native ret 8 consumes level and immediate.
extern "C" __declspec(naked) void AdsFovOriginalSetZoom() {
    __asm {
        push esi
        mov esi,ecx
        mov eax,[esi+0ch]
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        add eax,0206c26h
        xchg eax,[esp]
        ret
    }
}
extern "C" void* _ReturnAddress(void);
#pragma intrinsic(_ReturnAddress)
extern "C" void __fastcall ModernZoomTraceEntry(void* complete,void*,u32 level,bool immediate){
    if(level&&SlideBlocksZoom(complete))return;
    const u32 beforeSightLevel=field<u32>(complete,0x1c);
    RecordZoom(complete,(u32)_ReturnAddress(),level);
    const bool provisionalSide=SideZoomLodObserveZoomRequest(complete,level);
    AdsFovTiming::Request r={0};AdsFovTiming::begin(r,complete,level,immediate);
    AdsFovTiming::Request* previous=AdsFovTiming::request;AdsFovTiming::request=&r;
    UnifiedZoomRequest aimRequest={complete,level};const UnifiedZoomRequest* priorAim=unified_zoom_request;unified_zoom_request=&aimRequest;
    ((SetZoomMethod)AdsFovOriginalSetZoom)(complete,level,immediate);
    RootAdsSightObserveZoom(complete,beforeSightLevel);
    unified_zoom_request=priorAim;
    const bool enclosingEntry=priorAim&&priorAim->complete==complete&&priorAim->level==1;
    SideZoomLodFinishZoomRequest(complete,provisionalSide&&!enclosingEntry);
    if(level>1)DefaultSideObserveZoom(complete);
    AdsFovTiming::request=previous;AdsFovTiming::finish(r);ActionOwnerClear(r.owner);
}
