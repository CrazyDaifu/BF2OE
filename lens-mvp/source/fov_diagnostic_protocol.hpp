#pragma once
// EffectControl request10: one coherent read-only snapshot, never authorization.
// Mapped compensation is rounded to 0.001; zero means unavailable, not C=0.
namespace bf2oe_fov_diagnostic {
static const unsigned Request=10u,VersionTag=0x50000000u;
enum Phase {Unknown=0,Idle=1,Ramp=2,Settled=3,Release=4};
enum Reason {None=0,ExplicitClear=1,CameraFallback=2,OwnerOrRearm=3,
    SettingsChanged=4,NewAuthorizedBlend=5,AdsRelease=6};
struct Snapshot {unsigned mappedPermille=0,transitionMs=0,phase=Unknown,reason=None;};
inline unsigned mapped_permille(float value) {
    if(!(value>=0.5f&&value<=4.0f))return 0u;
    // Native x86 links /NODEFAULTLIB: float->unsigned can emit MSVC __ftol3.
    // Store the rounded positive binary32 value, then truncate its significand
    // using integer shifts only. [500.5,4000.5] has unbiased exponent 8..11.
    union Bits {float f;unsigned u;};
    static_assert(sizeof(float)==4&&sizeof(unsigned)==4,"binary32 diagnostic");
    Bits rounded;rounded.f=value*1000.0f+0.5f;
    const unsigned exponent=(rounded.u>>23)&255u;
    return ((rounded.u&0x7fffffu)|0x800000u)>>(150u-exponent);
}
inline bool valid(const Snapshot& s) {
    return (s.mappedPermille==0||(s.mappedPermille>=500&&s.mappedPermille<=4000))&&
        s.transitionMs<=500&&s.phase<=Release&&s.reason<=AdsRelease;
}
inline unsigned encode(const Snapshot& s) {
    if(!valid(s))return 0;
    return VersionTag|s.mappedPermille|(s.transitionMs<<12)|(s.phase<<21)|(s.reason<<24);
}
inline bool decode(unsigned raw,Snapshot& s) {
    s=Snapshot{};
    if((raw&0xf0000000u)!=VersionTag)return false;
    Snapshot v;v.mappedPermille=raw&4095u;v.transitionMs=(raw>>12)&511u;
    v.phase=(raw>>21)&7u;v.reason=(raw>>24)&15u;
    if(!valid(v))return false;
    s=v;return true;
}
}
