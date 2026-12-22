#pragma once
#include <d3d9.h>
#include <vector>
#include <cstddef>

namespace bf2oe_shader_depth {
inline bool ps2_profile(DWORD version) noexcept {
    // FXC and the legacy D3DX compilers use the 2.1 token for ps_2_a/ps_2_b.
    return version == D3DPS_VERSION(2, 0) || version == D3DPS_VERSION(2, 1);
}
inline DWORD register_type(DWORD parameter) noexcept {
    return ((parameter&D3DSP_REGTYPE_MASK)>>D3DSP_REGTYPE_SHIFT)|
        ((parameter&D3DSP_REGTYPE_MASK2)>>D3DSP_REGTYPE_SHIFT2);
}
// PS 1.x has no encoded instruction length. Only known, version-appropriate
// instructions may advance this parser; TEXDEPTH/TEXM3x2DEPTH are implicit
// depth outputs even though their operands are ordinary r/t registers.
inline bool ps1_parameter(DWORD parameter,unsigned minor,bool destination) noexcept {
    if(!(parameter&0x80000000u)||(parameter&0x0000e000u))return false;
    const DWORD type=register_type(parameter),number=parameter&D3DSP_REGNUM_MASK;
    switch(type){
    case D3DSPR_TEMP:if(number>=(minor==4?6u:2u))return false;break;
    case D3DSPR_TEXTURE:if(number>=(minor==4?6u:4u))return false;break;
    case D3DSPR_INPUT:if(destination||number>=2)return false;break;
    case D3DSPR_CONST:if(number>=8)return false;break;
    default:return false;
    }
    if(destination){
        const DWORD shift=(parameter&D3DSP_DSTSHIFT_MASK)>>D3DSP_DSTSHIFT_SHIFT;
        if(!(parameter&D3DSP_WRITEMASK_ALL)||(parameter&0x00e00000u)||
           (shift>3&&shift<13))return false;
    }else if(((parameter&D3DSP_SRCMOD_MASK)>>D3DSP_SRCMOD_SHIFT)>(minor==4?10u:6u))return false;
    return true;
}
inline bool ps1_uses_clip_depth(const DWORD* words,std::size_t count,unsigned minor,bool allowDiscard=true) noexcept {
    bool executable=false,color=false,phase=false,previousArithmetic=false;
    for(std::size_t at=1;at<count;){
        const DWORD instruction=words[at],opcode=instruction&D3DSI_OPCODE_MASK;
        if(opcode==D3DSIO_END)return instruction==D3DSIO_END&&at+1==count&&color;
        if(opcode==D3DSIO_COMMENT){
            const auto length=(instruction&D3DSI_COMMENTSIZE_MASK)>>D3DSI_COMMENTSIZE_SHIFT;
            if((instruction&0x80000000u)||length>count-at-1)return false;
            at+=std::size_t(length)+1;continue;
        }
        enum Kind{Arithmetic,Texture,Kill,Define,Phase,Nop};
        Kind kind=Arithmetic;unsigned length=0,minVersion=1,maxVersion=4;
        switch(opcode){
        case D3DSIO_MOV:length=2;break;
        case D3DSIO_ADD:case D3DSIO_SUB:case D3DSIO_MUL:case D3DSIO_DP3:length=3;break;
        case D3DSIO_DP4:length=3;minVersion=2;break;
        case D3DSIO_MAD:case D3DSIO_LRP:case D3DSIO_CND:length=4;break;
        case D3DSIO_CMP:length=4;minVersion=2;break;
        case D3DSIO_BEM:length=3;minVersion=4;break;
        case D3DSIO_NOP:kind=Nop;break;
        case D3DSIO_DEF:kind=Define;length=5;break;
        case D3DSIO_PHASE:kind=Phase;minVersion=4;break;
        case D3DSIO_TEX:case D3DSIO_TEXCOORD:kind=Texture;length=minor==4?2u:1u;break;
        case D3DSIO_TEXKILL:
            if(!allowDiscard)return false;
            kind=Kill;length=1;break;
        case D3DSIO_TEXBEM:case D3DSIO_TEXBEML:case D3DSIO_TEXREG2AR:
        case D3DSIO_TEXREG2GB:case D3DSIO_TEXM3x2PAD:case D3DSIO_TEXM3x2TEX:
        case D3DSIO_TEXM3x3PAD:case D3DSIO_TEXM3x3TEX:case D3DSIO_TEXM3x3VSPEC:
            kind=Texture;length=2;maxVersion=3;break;
        case D3DSIO_TEXM3x3SPEC:kind=Texture;length=3;maxVersion=3;break;
        case D3DSIO_TEXREG2RGB:case D3DSIO_TEXDP3TEX:case D3DSIO_TEXDP3:case D3DSIO_TEXM3x3:
            kind=Texture;length=2;minVersion=2;maxVersion=3;break;
        // Includes both implicit PS 1.x depth instructions and unknown opcodes.
        default:return false;
        }
        const bool coissue=(instruction&D3DSI_COISSUE)!=0;
        if(minor<minVersion||minor>maxVersion||length>count-at-1||
           (instruction&~(DWORD(D3DSI_OPCODE_MASK)|DWORD(D3DSI_COISSUE)))||
           (coissue&&(kind!=Arithmetic||!previousArithmetic||opcode==D3DSIO_BEM)))return false;
        if(kind==Phase){
            if(phase||!executable)return false;
            phase=true;color=false;previousArithmetic=false;++at;continue;
        }
        if(kind==Define){
            if(executable||!ps1_parameter(words[at+1],minor,true)||register_type(words[at+1])!=D3DSPR_CONST)return false;
            at+=6;continue; // Four following DWORDs are literal floats, not opcodes/registers.
        }
        for(unsigned offset=1;offset<=length;++offset){
            const DWORD parameter=words[at+offset],type=register_type(parameter);
            if(!ps1_parameter(parameter,minor,offset==1))return false;
            if(offset==1){
                if(kind==Arithmetic&&(type!=D3DSPR_TEMP&&(minor==4||type!=D3DSPR_TEXTURE)))return false;
                if(kind==Texture&&type!=DWORD(minor==4?D3DSPR_TEMP:D3DSPR_TEXTURE))return false;
                if(kind==Kill&&type!=D3DSPR_TEXTURE&&(minor!=4||type!=D3DSPR_TEMP))return false;
                if(kind!=Kill&&type==D3DSPR_TEMP&&(parameter&D3DSP_REGNUM_MASK)==0)color=true;
            }else if(kind==Texture&&minor<4&&type!=
                     DWORD(opcode==D3DSIO_TEXM3x3SPEC&&offset==3?D3DSPR_CONST:D3DSPR_TEXTURE))return false;
        }
        executable=true;previousArithmetic=kind==Arithmetic&&!coissue;
        at+=std::size_t(length)+1;
    }
    return false;
}
// This is a depth-domain proof for runtime-validated shader bytecode, not a
// material/visibility proof. PS 2/3 encode an explicit DEPTHOUT register.
inline bool uses_clip_depth(const DWORD* words,std::size_t count) noexcept {
    if(!words||count<2||count>262144)return false;
    for(unsigned minor=1;minor<=4;++minor)
        if(words[0]==D3DPS_VERSION(1,minor))return ps1_uses_clip_depth(words,count,minor);
    if(!ps2_profile(words[0])&&words[0]!=D3DPS_VERSION(3,0))return false;
    for(std::size_t at=1;at<count;){
        const DWORD instruction=words[at],opcode=instruction&D3DSI_OPCODE_MASK;
        if(opcode==D3DSIO_END)return instruction==D3DSIO_END&&at+1==count;
        if(opcode==D3DSIO_COMMENT){
            const auto length=(instruction&D3DSI_COMMENTSIZE_MASK)>>D3DSI_COMMENTSIZE_SHIFT;
            if((instruction&0x80000000u)||length>count-at-1)return false;
            at+=std::size_t(length)+1;continue;
        }
        if((instruction&0x80000000u)||opcode>D3DSIO_BREAKP||
           opcode==D3DSIO_TEXDEPTH||opcode==D3DSIO_TEXM3x2DEPTH)return false;
        const auto length=(instruction&D3DSI_INSTLENGTH_MASK)>>D3DSI_INSTLENGTH_SHIFT;
        if(length>count-at-1)return false;
        for(std::size_t offset=1;offset<=length;++offset){
            if((opcode==D3DSIO_DEF||opcode==D3DSIO_DEFI||opcode==D3DSIO_DEFB)&&offset>1)break;
            if(opcode==D3DSIO_DCL&&offset==1)continue;
            const DWORD parameter=words[at+offset];
            if(!(parameter&0x80000000u))continue;
            const DWORD type=register_type(parameter);
            if(type==D3DSPR_DEPTHOUT)return false;
        }
        at+=std::size_t(length)+1;
    }
    return false;
}
inline bool current_uses_clip_depth(IDirect3DDevice9* device){
    if(!device)return false;
    IDirect3DPixelShader9* shader=nullptr;
    if(FAILED(device->GetPixelShader(&shader))||!shader)return false;
    struct Lease{IDirect3DPixelShader9* value;~Lease(){value->Release();}}lease{shader};
    UINT bytes=0;
    if(FAILED(shader->GetFunction(nullptr,&bytes))||bytes<8||bytes%4||bytes>1048576)return false;
    std::vector<DWORD> code(bytes/4);
    const HRESULT read=shader->GetFunction(code.data(),&bytes);
    return SUCCEEDED(read)&&bytes==code.size()*4&&uses_clip_depth(code.data(),code.size());
}
}
