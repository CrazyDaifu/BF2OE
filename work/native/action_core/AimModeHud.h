#pragma once
// v3.9.6: action14 reached the native HUD before HoldInput consumed it.
// The HUD then kept mode10 (weapon selection); the next left click became
// a slot reselect instead of Fire. MK47's message8 bundle made this look like
// an unwanted inspection. Do NOT suppress message8, remap slot16 to Fire,
// change BAFs, or add a firing delay: prevent the unintended HUD admission.
// This header follows AimModeContract/aim_mode_contract in runtime.cpp.
static bool aim_mode_input_allowed(void* actor,void* weapon,void* packet) {
    if(!actor || !weapon || !packet ||
       !field<u8>(weapon,0x1cc) || other_selection(packet,14) ||
       SlideBlocksAim(actor))return false;
    void* zoom=field<void*>(weapon,0x18c);
    return zoom && field<void*>(zoom,0)==engine<void*>(0x8f58f8) &&
           field<u32>(zoom,0xc)!=0;
}
// ABI-compatible replacement for four HUD call sites of InputPacket::test.
// Returns false ONLY to the HUD. The original packet is never modified here;
// AimModeSwitchInput still receives the same action14 and owns its single edge.
extern "C" bool __fastcall AimModeHudSelect(void* packet,void*,u32 action) {
    typedef bool (__thiscall* Test)(void*,u32);
    bool native=engine<Test>(0x4dc880)(packet,action);
    if(!native || (action!=14 && action!=16))return native;
    void* actor=local_actor();void* weapon=actor?inspect_weapon(actor):0;
    if(action==16)return mcx_weapon_key_allowed(actor,weapon,packet)&&McxM3CurrentKeyHudOwned(packet)?false:native;
    if(!aim_mode_input_allowed(actor,weapon,packet))return native;
    AimModeContract contract;
    if(!aim_mode_capability(weapon,contract)&&!DefaultSideAvailable(weapon))return native;
    return false;
}
