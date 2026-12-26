// x86 fixture. The input is copied PE data, never an executable mapping.
#include "../work/native/particle_gas/renderer_hooks.hpp"
#include "../work/native/missing_texture/renderer_contract.hpp"
#include "../work/hud-product/component/src/preflight.hpp"
namespace bf2oe_ai_route { struct Operations; }
#include "../work/native/missing_texture_startup/lens_renderer_identity.hpp"
#include "../lens-mvp/source/renderer_profiles.hpp"
#include "../lens-mvp/source/shaderredux_stage_provider.hpp"
#include <cstdlib>
#include <cassert>

static unsigned mappedBytes;
static bool readable(void* base,const void* p,unsigned bytes){
    const auto offset=DWORD(p)-DWORD(base);
    return offset<mappedBytes&&bytes<=mappedBytes-offset;
}
enum { Hud=1,Crosshair=2,Fov=4,Material=8,NativeClear=16,Gas=32,Texture=64 };
static unsigned probe(BYTE* p){
    HMODULE m=HMODULE(p);
    bf2oe_renderer_image::View view{};
    DWORD target=0;
    unsigned flags=0;
    if(hud_preflight::ValidateImage(GetCurrentProcess(),DWORD(p),hud_preflight::ImageKind::ProductRenderer))flags|=Hud;
    if(!bf2oe_renderer_image::crosshair(m,nullptr,readable))flags|=Crosshair;
    if(bf2oe_lens_renderer::compatible(m,readable))flags|=Fov;
    if(bf2oe_material_install::draw_entry(m,target)!=bf2oe_material_install::DrawEntry::Unknown)flags|=Material;
    if(bf2oe_world_thermal_layout::world_clear_matches(m))flags|=NativeClear;
    if(particle_gas::renderer_hooks::profile(m,readable,view))flags|=Gas;
    if(bf2oe_missing_texture::compatibleRenderer(p,readable))flags|=Texture;
    return flags;
}
extern "C" void __stdcall Run(void*,void*,char*,int){
    _set_error_mode(_OUT_TO_STDERR);
    freopen("errors","w",stderr);freopen("out","w",stdout);setvbuf(stdout,nullptr,_IONBF,0);
    using namespace bf2oe_shaderredux_stage;
    static_assert(complete_stages(BeforeWorldClear)==0&&complete_stages(AfterWorldClear|BeforeHud)==BeforeHud);
    static_assert(complete_stages(WorldPair)==WorldPair);
    using bf2oe_renderer::Section;
    Section ranges[]={{32,32,bf2oe_renderer::Code},{64,16,bf2oe_renderer::Data}};
    auto covered=[&](unsigned start,unsigned length){
        return bf2oe_renderer::covers(100,2,[&](unsigned i){return ranges[i];},start,length,bf2oe_renderer::Code);
    };
    assert(covered(32,32)&&!covered(32,0)&&!covered(33,32)&&!covered(0xfffffff0,32));
    ranges[1].rva=56;assert(!covered(32,32));
    for(auto name:{"stock0","stock1","redux0","redux1","v10","v11","legacy0","legacy1"}){
        const bool vulkan=name[0]=='v',legacy=name[0]=='l';
        if(legacy&&GetFileAttributesA(name)==INVALID_FILE_ATTRIBUTES)continue;
        DWORD base=name[strlen(name)-1]=='0'?0x31000000:0x42000000;
        auto file=fopen(name,"rb");assert(file);
        DWORD size=0;assert(fread(&size,sizeof size,1,file)==1);
        mappedBytes=size+(legacy?0x40000:0);
        auto p=(BYTE*)VirtualAlloc((void*)base,mappedBytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
        assert(DWORD(p)==base);
        assert(fread(p,1,size,file)>0x200000);fclose(file);
        auto shift=[&](DWORD at,DWORD delta){
            DWORD word;memcpy(&word,p+at,4);word+=delta;memcpy(p+at,&word,4);
        };
        const auto before=probe(p);
        DWORD target=0;
        const auto entry=bf2oe_material_install::draw_entry(HMODULE(p),target);
        printf("%s flags=%02x entry=%u nativeClear=%u\n",name,before,unsigned(entry),!!(before&NativeClear));
        const unsigned common=Hud|Crosshair|Fov|Material|Gas|Texture;
        assert(before==(vulkan?common:common|NativeClear));
        assert(entry==(vulkan?bf2oe_material_install::DrawEntry::ShaderRedux:legacy?bf2oe_material_install::DrawEntry::R6:bf2oe_material_install::DrawEntry::A8));
        auto change=[&](DWORD at,unsigned rejected){
            p[at]^=1;const auto after=probe(p);p[at]^=1;
            if(after!=(before&~rejected))printf("unexpected %x %x\n",at,after);
            assert(after==(before&~rejected));
        };
        change(0x18908,Texture);change(0x9942,0);change(0xa9ec,0);change(0x1e5fd,0);change(0x8b43a,0);
        change(0xc9c0,Hud|Crosshair);change(0x1c2b80,Fov);change(0xd4320,Gas);
        change(0x4b79d,Material);change(0x30f51,NativeClear);
        for(DWORD site:{0x57f9,0x8c1af,0x8cf9b,0x8d0f5,0x57ff,0x580a,0x20b654,0x1e04b0})change(site,Hud);
        if(vulkan){change(0x2cc200,0);change(target,Material);}
        change(0x18a00,0);change(0x18cf2,Texture);change(0x188e9,Texture);
        if(legacy)change(target+4,Material);
        auto nt=(IMAGE_NT_HEADERS32*)(p+((IMAGE_DOS_HEADER*)p)->e_lfanew);
        change(DWORD(&nt->FileHeader.Machine)-base,before);
        change(DWORD(&nt->FileHeader.TimeDateStamp)-base,0);
        change(DWORD(&nt->OptionalHeader.Magic)-base,before);
        // Grow the optional header and append an empty section without touching code.
        auto* sections=IMAGE_FIRST_SECTION(nt);
        auto& count=nt->FileHeader.NumberOfSections;
        const size_t bytes=sizeof(*sections)*count;
        assert((BYTE*)sections+bytes+16+sizeof(*sections)<=p+nt->OptionalHeader.SizeOfHeaders);
        memmove((BYTE*)sections+16,sections,bytes);
        nt->FileHeader.SizeOfOptionalHeader+=16;
        memset(&IMAGE_FIRST_SECTION(nt)[count],0,sizeof(*sections));++count;
        assert(probe(p)==before);
        --count;nt->FileHeader.SizeOfOptionalHeader-=16;
        memmove(sections,(BYTE*)sections+16,bytes);
        if(vulkan){
            // Move all four state accesses together to a different writable block.
            const DWORD offsets[]={11,25,45,57};
            for(auto pos:offsets)shift(target+pos,0x2000);
            assert(probe(p)==before);
            change(target+25,Material);
            for(auto pos:offsets)shift(target+pos,0u-0x2000);
        }
        if(legacy){
            // Relocate the complete extension in this inert image; adjust the
            // incoming call and the adapter's absolute reference to its state.
            auto& block=sections[count-1];
            const DWORD first=block.VirtualAddress;
            assert(target>=first&&target<first+block.Misc.VirtualSize);
            memmove(p+first+0x40000,p+first,size-first);
            block.VirtualAddress+=0x40000;
            nt->OptionalHeader.SizeOfImage+=0x40000;
            shift(0x4b79e,0x40000);shift(target+0x40004,0x40000);
            assert(probe(p)==before);
            change(target+0x40008,Material);
        }
        nt->FileHeader.Characteristics&=~IMAGE_FILE_DLL;
        assert(probe(p)==0);
        nt->FileHeader.Characteristics|=IMAGE_FILE_DLL;
        assert(probe(p)==before);
        VirtualFree(p,0,MEM_RELEASE);
    }
    fclose(fopen("done","w"));
}
