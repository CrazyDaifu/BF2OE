#pragma once
// FB-02 (R188S3): BF2's first-person camera-spring zoom compensation is
// calibrated for the first ADS zoom factor (addZoomFactor[1]) only. For any
// narrower FOV (higher ADS level) the native spring progress
//   t = 1 - (F_cur - addZoomFactor[1]) / (F_hip - addZoomFactor[1])
// grows past 1, so (1-t)+t/(6*zoomDamping) turns negative and its magnitude
// grows; first-person sway/recoil appears amplified and inverted. Clamping
// F_cur to at least the first ADS factor makes every narrower level use the
// level-1 amplitude. Hip, first ADS, single-ADS weapons and zoom-out levels
// (F_cur >= addZoomFactor[1]) are unchanged. This is the shared 1p spring
// update, so N-03a, native and hybrid multi-level paths receive the same fix;
// it never changes FOV, zoom level, animation clips, LOD, HUD or input.
extern "C" void __cdecl SoldierSpringZoomFovClamp(float* current,float firstAds,float hip) {
    if(!current||!(firstAds>0.0f)||!(hip>firstAds))return;
    const float a=*current;
    if(a==a&&a<firstAds)*current=firstAds;
}

// Replaces 0x61dcec (6 bytes d9 45 cc d8 5d ec):
//   fld dword ptr [ebp-0x34] ; fcomp dword ptr [ebp-0x14]
// Clamp A while B=[ebp+8] is live, replay the displaced pair, resume at
// 0x61dcf2. Flags/GPRs are preserved; x87 stack is empty at this site.
extern "C" __declspec(naked) void SoldierSpringZoomClampHook() {
    __asm {
        pushfd
        pushad
        push dword ptr [ebp-0x14]
        push dword ptr [ebp+8]
        lea eax,[ebp-0x34]
        push eax
        call SoldierSpringZoomFovClamp
        add esp,12
        popad
        popfd
        fld dword ptr [ebp-0x34]
        fcomp dword ptr [ebp-0x14]
        push eax
        mov eax,fs:[30h]
        mov eax,[eax+8]
        lea eax,[eax+021dcf2h]
        xchg eax,[esp]
        ret
    }
}
