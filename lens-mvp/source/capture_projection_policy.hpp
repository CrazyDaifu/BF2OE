#pragma once
#include <d3d9.h>
#include <cstddef>
#include <cstring>
#include <cmath>
namespace bf2oe_capture_projection {
// D3D perspective rows: z.xyz = scale*w.xyz, z.w = scale*w.w - near*scale.
// Match measured projection families separately. Never widen the scale
// interval between a finite first-person frustum and an effectively infinite one.
using NearViewCheck=bool (*)(const float*,const float*) noexcept;

// Additional projection families need the current native near view. The
// renderer stores the view-projection columns in row-major memory, while
// the shader receives those columns as registers c80 and c81.
inline bool matches_near_view(const float* z,const float* w,const float* vp,
                              float depth,float nearZ) noexcept {
    if(!(depth>=1.f&&depth<10.f&&nearZ>0.f&&nearZ<1.f))return false;
    double norm=0;
    for(unsigned i=0;i<4;++i){
        if(!std::isfinite(z[i])||!std::isfinite(w[i])||
           !(std::abs(vp[4*i+2]-z[i])<=1e-5f)||!(std::abs(vp[4*i+3]-w[i])<=1e-5f))return false;
        if(i<3){
            norm+=double(w[i])*w[i];
            if(std::abs(double(z[i])-double(depth)*w[i])>1e-5)return false;
        }
    }
    return norm>=1e-12&&std::abs(double(z[3])-double(depth)*(double(w[3])-nearZ))<.002;
}

inline bool first_person_rows(const float* z,const float* w,NearViewCheck live=nullptr) noexcept {
    double dot=0,norm=0;
    for(unsigned i=0;i<3;++i){
        if(!std::isfinite(z[i])||!std::isfinite(w[i]))return false;
        dot+=double(z[i])*w[i];norm+=double(w[i])*w[i];
    }
    if(norm<1e-12||!std::isfinite(z[3])||!std::isfinite(w[3]))return false;
    const double scale=dot/norm;
    constexpr double stock=15.0/(15.0-.01),extended=15.0/(15.0-.04);
    const bool standard=std::abs(scale-stock)<=5e-6;
    if(standard||std::abs(scale-extended)<=5e-6){
        for(unsigned i=0;i<3;++i)if(std::abs(double(z[i])-scale*w[i])>1e-5)return false;
        if(std::abs(double(z[3])-scale*w[3]+(standard?.01:.04*extended))<.002)return true;
    }
    // Very large far planes can round the multiplier to exactly one.
    if(z[0]==w[0]&&z[1]==w[1]&&z[2]==w[2]&&
       std::abs((double(z[3])-w[3])+.01)<.0005)return true;
    return live&&scale>=1.-1e-6&&live(z,w);
}
inline unsigned reg_type(DWORD p){return ((p&D3DSP_REGTYPE_MASK)>>D3DSP_REGTYPE_SHIFT)|((p&D3DSP_REGTYPE_MASK2)>>D3DSP_REGTYPE_SHIFT2);}
inline int reg_slot(DWORD p){const unsigned t=reg_type(p),n=p&D3DSP_REGNUM_MASK;return t==D3DSPR_TEMP&&n<32?int(n):t==D3DSPR_OUTPUT&&n<12?int(32+n):t==D3DSPR_RASTOUT&&n<3?int(44+n):t==D3DSPR_INPUT&&n<16?int(47+n):-1;}
struct Source {DWORD token=0,version[4]{};};
struct Tag {unsigned row=0;Source source;};
inline bool same(const Source& a,const Source& b){return a.token==b.token&&std::memcmp(a.version,b.version,sizeof a.version)==0;}
// Conservative straight-line witness: final POSITION xyzw must be four DP4s
// from the SAME source value and c78/c79/c80/c81. MOV/swizzle propagation only;
// a changed source, later output overwrite, branch or unsupported body is unknown.
// GetFunction supplies an already-created shader; this is not a bytecode validator.
inline bool position_uses_78_81(const DWORD* code,std::size_t count) noexcept {
    if(!code||count<2||count>16384||(code[0]!=D3DVS_VERSION(2,0)&&code[0]!=D3DVS_VERSION(3,0)))return false;
    Tag values[63][4]{};DWORD generation[63][4]{};DWORD serial=0;
    const bool sm3=code[0]==D3DVS_VERSION(3,0);int position=sm3?-1:44;
    for(std::size_t at=1;at<count;){
        const DWORD opword=code[at],op=opword&D3DSI_OPCODE_MASK;
        if(op==D3DSIO_END){if(opword!=D3DSIO_END||at+1!=count||position<0)return false;
            const auto& first=values[position][0];if(first.row!=1)return false;
            for(unsigned i=1;i<4;++i)if(values[position][i].row!=i+1||!same(first.source,values[position][i].source))return false;
            return true;}
        if(op==D3DSIO_COMMENT){const auto n=(opword&D3DSI_COMMENTSIZE_MASK)>>D3DSI_COMMENTSIZE_SHIFT;if(n>count-at-1)return false;at+=n+1;continue;}
        const unsigned n=(opword&D3DSI_INSTLENGTH_MASK)>>D3DSI_INSTLENGTH_SHIFT;
        if(n>count-at-1||(opword&0x90000000u))return false;
        // No control-flow proof or predicated value merging is attempted.
        if(op==D3DSIO_CALL||op==D3DSIO_CALLNZ||op==D3DSIO_LOOP||op==D3DSIO_RET||op==D3DSIO_ENDLOOP||
           op==D3DSIO_LABEL||op==D3DSIO_REP||op==D3DSIO_ENDREP||op==D3DSIO_IF||op==D3DSIO_IFC||
           op==D3DSIO_ELSE||op==D3DSIO_ENDIF||op==D3DSIO_BREAK||op==D3DSIO_BREAKC||op==D3DSIO_BREAKP)return false;
        if(op==D3DSIO_DCL){if(n!=2)return false;const DWORD usage=code[at+1],dst=code[at+2];
            if(sm3&&(usage&D3DSP_DCL_USAGE_MASK)==D3DDECLUSAGE_POSITION&&
               (usage&D3DSP_DCL_USAGEINDEX_MASK)==0&&reg_type(dst)==D3DSPR_OUTPUT){if(position!=-1)return false;position=reg_slot(dst);}}
        else if(op==D3DSIO_DEF){if(n!=5)return false;const DWORD dst=code[at+1];
            // Shader-local constants shadow SetVertexShaderConstantF data.
            if(reg_type(dst)==D3DSPR_CONST&&(dst&D3DSP_REGNUM_MASK)>=78&&(dst&D3DSP_REGNUM_MASK)<=81)return false;}
        else if(op!=D3DSIO_DEFI&&op!=D3DSIO_DEFB&&op!=D3DSIO_NOP){
            if(!n||!(code[at+1]&0x80000000u))return false;
            const DWORD dst=code[at+1];const int slot=reg_slot(dst);Tag next[4]{};
            if(op==D3DSIO_MOV&&n==2){const DWORD src=code[at+2];const int source=reg_slot(src);
                if(source>=0&&!(src&(D3DSHADER_ADDRESSMODE_MASK|D3DSP_SRCMOD_MASK)))
                    for(unsigned i=0;i<4;++i)next[i]=values[source][(src>>(D3DVS_SWIZZLE_SHIFT+2*i))&3u];}
            else if(op==D3DSIO_DP4&&n==3){DWORD src=code[at+2],constant=code[at+3];
                // Dot products commute: some valid BF2/HLSL programs put the constant first.
                if(reg_type(src)==D3DSPR_CONST){const DWORD swap=src;src=constant;constant=swap;}
                const int source=reg_slot(src);const unsigned c=constant&D3DSP_REGNUM_MASK;
                if(source>=0&&(reg_type(src)==D3DSPR_TEMP||reg_type(src)==D3DSPR_INPUT)&&
                   !(src&(D3DSHADER_ADDRESSMODE_MASK|D3DSP_SRCMOD_MASK))&&reg_type(constant)==D3DSPR_CONST&&c>=78&&c<=81&&
                   !(constant&(D3DSHADER_ADDRESSMODE_MASK|D3DSP_SRCMOD_MASK))&&(constant&D3DVS_SWIZZLE_MASK)==D3DVS_NOSWIZZLE){
                    Source key;key.token=src;for(unsigned i=0;i<4;++i)key.version[i]=generation[source][(src>>(D3DVS_SWIZZLE_SHIFT+2*i))&3u];
                    for(auto& tag:next){tag.row=c-77;tag.source=key;}}}
            if(slot>=0){++serial;const DWORD mask=(dst&D3DSP_WRITEMASK_ALL)>>16;
                for(unsigned i=0;i<4;++i)if(mask&(1u<<i)){values[slot][i]=(dst&(D3DSP_DSTMOD_MASK|D3DSP_DSTSHIFT_MASK))?Tag{}:next[i];generation[slot][i]=serial;}}
        }
        at+=n+1;
    }
    return false;
}
inline bool packed24(IDirect3DDevice9* d){
    IDirect3DVertexDeclaration9* decl=nullptr;if(!d||FAILED(d->GetVertexDeclaration(&decl))||!decl)return false;
    struct Lease{IDirect3DVertexDeclaration9* p;~Lease(){p->Release();}}lease{decl};UINT n=0;
    if(FAILED(decl->GetDeclaration(nullptr,&n))||n!=6)return false;
    D3DVERTEXELEMENT9 got[6];const D3DVERTEXELEMENT9 expected[]={{0,0,D3DDECLTYPE_SHORT4,0,D3DDECLUSAGE_POSITION,0},{0,8,D3DDECLTYPE_DEC3N,0,D3DDECLUSAGE_NORMAL,0},{0,12,D3DDECLTYPE_D3DCOLOR,0,D3DDECLUSAGE_BLENDINDICES,0},{0,16,D3DDECLTYPE_SHORT2,0,D3DDECLUSAGE_TEXCOORD,0},{0,20,D3DDECLTYPE_DEC3N,0,D3DDECLUSAGE_TANGENT,0},D3DDECL_END()};
    if(FAILED(decl->GetDeclaration(got,&n))||n!=6||std::memcmp(got,expected,sizeof got))return false;
    IDirect3DVertexBuffer9* vb=nullptr;UINT offset=0,stride=0,frequency=0;const HRESULT h=d->GetStreamSource(0,&vb,&offset,&stride);if(vb)vb->Release();
    return SUCCEEDED(h)&&vb&&stride==24&&SUCCEEDED(d->GetStreamSourceFreq(0,&frequency))&&frequency==1;
}
} // namespace bf2oe_capture_projection
