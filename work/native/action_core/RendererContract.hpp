#pragma once

// Shared by the freestanding x86 runtime, Lens and the out-of-process HUD
// loader. Each caller supplies its own safe memory access, never a global
// renderer pass/fail bit. Feature-specific instruction checks stay at use.
namespace bf2oe_renderer {
using U=unsigned int;
constexpr U Readable=0x40000000u,Code=Readable|0x20000000u,Data=Readable|0x80000000u;
constexpr U CameraTable=0x21c968,CameraGetter=0xc9c0,RendererGlobal=0x23b970;
constexpr U CrosshairGlobal=0x23d098,MaterialGlobal=0x23b984,HalfPixel=0x1dd4f0;
constexpr unsigned char GetterBytes[]={0x8b,0x81,0xf8,0,0,0,0xc3};

constexpr U MaxPeOffset=0x100000;
inline bool headerFits(U pe,U count,U optionalBytes,U headers,U size,U flags){
    return pe>=64&&pe<=MaxPeOffset&&optionalBytes>=224&&optionalBytes<=0xffff&&count&&count<=96&&(flags&0x2002u)==0x2002u&&
           pe+24u+optionalBytes+40u*count<=headers&&headers<=size&&size<=0x40000000u;
}
struct Section { U rva,size,flags; };
inline U mappedSize(U virtualBytes,U rawBytes){return virtualBytes?virtualBytes:rawBytes;}

// Reject holes, cross-section reads and ambiguous overlaps, even if one
// of the two sections would independently permit the requested access.
template<class At> inline bool covers(U size,U count,At at,U rva,U bytes,U access){
    if(!bytes||rva>=size||bytes>size-rva)return false;
    bool found=false;
    for(U i=0;i<count;++i){
        const Section s=at(i);
        if(!s.size)continue;
        if(s.rva>=size||s.size>size-s.rva)return false;
        if(rva>=s.rva+s.size||s.rva>=rva+bytes)continue;
        if(found||rva<s.rva||rva+bytes>s.rva+s.size||(s.flags&access)!=access)return false;
        found=true;
    }
    return found;
}

// Only ranges consumed by this feature. No Reset, driver or file identity.
template<class Check> inline bool hud(Check check){
    return check(CameraGetter,sizeof GetterBytes,Code)&&check(RendererGlobal,4,Readable)&&
           check(0x1e0468,0x4c,Readable)&&check(CameraTable,4,Readable)&&
           check(0x20b640,0x18,Readable)&&check(0x247b18,64,Readable);
}
template<class Check> inline bool crosshair(Check check){
    return check(CrosshairGlobal,4,Readable)&&check(CameraGetter,sizeof GetterBytes,Code)&&
           check(CameraTable,4,Readable);
}
template<class Check> inline bool lensFov(Check check,U slot18Bytes,U slot1cBytes){
    return check(CameraTable+0x18,8,Readable)&&check(0x1c2b80,slot18Bytes,Code)&&
           check(0x1c2bd0,slot1cBytes,Code)&&check(0x222828,12,Readable)&&
           check(0x1dd260,4,Readable)&&check(HalfPixel,4,Readable)&&
           check(0x23b400,1,Data)&&check(0x267d08,4,Data);
}
template<class Check> inline bool material(Check check){
    return check(0x4b720,0x8c,Code)&&check(MaterialGlobal,4,Data);
}
template<class Check> inline bool worldClear(Check check,U site,U bytes,U helper,U helperBytes){
    return check(site,bytes,Code)&&check(helper,helperBytes,Code)&&check(MaterialGlobal,4,Data);
}
}
