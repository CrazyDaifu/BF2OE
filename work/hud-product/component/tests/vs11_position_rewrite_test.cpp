// Owned bytecode and SDK assembler only; no D3D device or game process.
#include "../src/apply/position_rewrite.hpp"
#include "../src/batch_shader_inspect.hpp"
#include <windows.h>
#include <d3dcompiler.h>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace hudp0;
using namespace hudapply;
namespace {
std::vector<Word> simple() {
    return {0xfffe0101u,
        31,0x80000000u,dst(1,0),31,0x8000000au,dst(1,1),
        31,0x80000005u,dst(1,2),31,0x80010005u,dst(1,3),
        9,dst(4,0,1),src(1,0),src(2,0),9,dst(4,0,2),src(1,0),src(2,1),
        9,dst(4,0,4),src(1,0),src(2,2),9,dst(4,0,8),src(1,0),src(2,3),
        1,dst(5,0),src(1,1),1,dst(6,0,3),src(1,2),1,dst(6,1,3),src(1,3),0xffff};
}
void insert(std::vector<Word>& w,std::initializer_list<Word> add) {w.insert(w.end()-1,add);}
bool rejected(const std::vector<Word>& w,const char* reason) {
    try{inspect(w);return false;}catch(const Error& e){return std::string(e.what())==reason;}
}
bool rewriteRejected(const std::vector<Word>& w,const char* reason,PositionRewriteMode mode=PositionRewriteMode::PreserveYzw) {
    try{rewritePosition(w,Caps{},mode);return false;}catch(const Error& e){return std::string(e.what())==reason;}
}
using Disassemble=HRESULT(WINAPI*)(LPCVOID,SIZE_T,UINT,LPCSTR,ID3DBlob**);
using Assemble=HRESULT(WINAPI*)(LPCVOID,SIZE_T,LPCSTR,const D3D_SHADER_MACRO*,ID3DInclude*,UINT,ID3DBlob**,ID3DBlob**);
void sdkRoundTrip(const std::vector<Word>& w) {
    HMODULE module=LoadLibraryW(L"d3dcompiler_47.dll");assert(module);
    const auto disassemble=reinterpret_cast<Disassemble>(GetProcAddress(module,"D3DDisassemble"));
    const auto assemble=reinterpret_cast<Assemble>(GetProcAddress(module,"D3DAssemble"));assert(disassemble&&assemble);
    ID3DBlob* listing=nullptr;assert(SUCCEEDED(disassemble(w.data(),w.size()*4,0,nullptr,&listing))&&listing);
    ID3DBlob* bytecode=nullptr;ID3DBlob* errors=nullptr;
    const auto hr=assemble(listing->GetBufferPointer(),listing->GetBufferSize(),"owned-vs11-clone",nullptr,nullptr,0,&bytecode,&errors);
    if(FAILED(hr)&&errors)std::fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);
    assert(SUCCEEDED(hr)&&bytecode&&*static_cast<const Word*>(bytecode->GetBufferPointer())==w[0]);
    if(errors)errors->Release();if(bytecode)bytecode->Release();listing->Release();FreeLibrary(module);
}
}
int main(int argc,char** argv) {
    assert(argc==2);unsigned cases=0;auto w=simple();auto p=inspect(w);
    assert(legacy(p)&&p.positionInput==0&&p.positionOutput==0&&p.positionOutputType==4);
    assert(p.slots==7&&p.limits.temps==12&&p.limits.constants==96&&p.limits.slots==128);++cases;
    for(auto mode:{PositionRewriteMode::CanonicalAll,PositionRewriteMode::PreserveYzw}) {
        const auto clone=rewritePosition(w,Caps{},mode);assert(clone.words[0]==0xfffe0101u&&clone.scratchTemp<12&&clone.constantBase+4<=96);
        sdkRoundTrip(clone.words);assert(rewriteRejected(clone.words,"owned_tick_clone_already_present",mode));++cases;
    }
    {auto bad=w;bad[13]=op(9,3);assert(rejected(bad,"bad_instruction_length"));++cases;}
    {auto bad=w;insert(bad,{40,reg(14,0)});assert(rejected(bad,"vs11_unsupported_opcode_40"));++cases;}
    {auto bad=w;insert(bad,{35,dst(0,0),src(1,0)});assert(rejected(bad,"vs11_unsupported_opcode_35"));++cases;}
    {auto bad=w;bad[15]|=0x2000;assert(rejected(bad,"relative_addressing"));++cases;}
    {auto bad=w;insert(bad,{1,dst(0,12),src(1,0)});assert(rejected(bad,"temp_range"));++cases;}
    {auto good=w;insert(good,{1,dst(0,11),src(2,95)});auto clone=rewritePosition(good,Caps{});assert(clone.scratchTemp<11&&clone.constantBase+4<=95);sdkRoundTrip(clone.words);++cases;}
    {auto bad=w;insert(bad,{1,dst(0,0),src(2,96)});assert(rejected(bad,"constant_range"));++cases;}
    {auto bad=w;insert(bad,{1,dst(5,2),src(1,1)});assert(rejected(bad,"vs11_output_range"));++cases;}
    {auto bad=w;insert(bad,{1,dst(6,8),src(1,2)});assert(rejected(bad,"vs11_output_range"));++cases;}
    {auto bad=w;insert(bad,{1,dst(4,1,1),src(1,0)});assert(rejected(bad,"vs11_output_range"));++cases;}
    {auto bad=w;insert(bad,{1,dst(0,0),src(2,0)|0x0b000000u});assert(rejected(bad,"vs11_source_modifier"));++cases;}
    {auto bad=w;insert(bad,{1,dst(0,0)|0x00100000u,src(1,0)});assert(rejected(bad,"vs11_destination_modifier"));++cases;}
    for(unsigned t:{1u,2u}) {auto bad=w;insert(bad,{2,dst(0,0),src(t,0),src(t,1)});assert(rejected(bad,"vs11_read_port_limit"));++cases;}
    {auto bad=w;bad.insert(bad.begin()+1,{31,0x8000000au,dst(1,0)});assert(rejected(bad,"vs11_declaration_mapping"));++cases;}
    {auto bad=w;bad.erase(bad.begin()+1,bad.begin()+13);assert(rejected(bad,"undeclared_input"));++cases;}
    {auto bad=w;insert(bad,{20,dst(0,0),src(1,0),src(2,93)});assert(rejected(bad,"constant_range"));++cases;}
    {auto good=w;insert(good,{20,dst(0,0),src(1,0),src(2,92)});assert(inspect(good).constants[95]);sdkRoundTrip(rewritePosition(good,Caps{}).words);++cases;}
    {auto full=w;for(unsigned i=0;i<12;++i)insert(full,{1,dst(0,i),src(1,0)});assert(rewriteRejected(full,"no_unused_temp"));++cases;}
    {auto full=w;for(unsigned i=0;i<96;++i)insert(full,{1,dst(0,0),src(2,i)});assert(rewriteRejected(full,"no_unused_four_constant_block"));++cases;}
    {auto boundary=w;for(unsigned i=7;i<124;++i)insert(boundary,{0});assert(inspect(rewritePosition(boundary,Caps{}).words).slots==128);
        insert(boundary,{0});assert(rewriteRejected(boundary,"rewritten_instruction_cap",PositionRewriteMode::CanonicalAll));
        assert(hud_batch_shader::inspect(boundary.data(),static_cast<uint32_t>(boundary.size()),Caps{}).reason==hud_batch_shader::SlotBudget);++cases;}
    {auto boundary=w;for(unsigned i=7;i<126;++i)insert(boundary,{0});assert(inspect(rewritePosition(boundary,Caps{},PositionRewriteMode::PreserveYzw).words).slots==128);
        insert(boundary,{0});assert(rewriteRejected(boundary,"rewritten_instruction_cap"));insert(boundary,{0});assert(inspect(boundary).slots==128);
        insert(boundary,{0});assert(rejected(boundary,"original_instruction_cap"));++cases;}
    for(unsigned kind=0;kind<3;++kind) {auto bad=w;
        if(kind==0){bad.erase(bad.begin()+13,bad.begin()+17);bad.insert(bad.begin()+13,{2,dst(4,0,1),src(1,0),src(2,0)});}
        if(kind==1){bad[15]=src(1,0,0x55);}
        if(kind==2){bad.erase(bad.begin()+13,bad.begin()+17);bad.insert(bad.begin()+13,{5,dst(4,0,1),src(1,0),src(1,0)});}
        for(auto mode:{PositionRewriteMode::CanonicalAll,PositionRewriteMode::PreserveYzw})assert(rewriteRejected(bad,"x_mapping_not_proven",mode));++cases;
    }
    for(const char* name:{"zcf-vsFFP-vs_1_1.bin","escape-vsFFP-vs_1_1.bin"}) {
        const std::string file=std::string(argv[1])+"/position_compat/"+name;std::ifstream input(file,std::ios::binary);assert(input);
        std::vector<char> bytes((std::istreambuf_iterator<char>(input)),{});assert(!bytes.empty()&&bytes.size()%4==0);
        std::vector<Word> actual(bytes.size()/4);std::memcpy(actual.data(),bytes.data(),bytes.size());
        assert(legacy(inspect(actual)));for(auto mode:{PositionRewriteMode::CanonicalAll,PositionRewriteMode::PreserveYzw})sdkRoundTrip(rewritePosition(actual,Caps{},mode).words);++cases;
    }
    std::printf("PASS VS1.1 %u cases: same-profile SDK assembly, DCL inputs/implicit outputs, 12/96/128 boundaries, ports and custom-position rejection; no device/game\n",cases);
}
