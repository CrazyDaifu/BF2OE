#define WIN32_LEAN_AND_MEAN
#include "../../../../lens-mvp/source/hud_reticle_scope.hpp"
#include "../src/group_edge_runtime.hpp"
#include "../src/native_hud_show_draw.hpp"
#include "map_companion_cases.hpp"

namespace {
using namespace mapcompanioncases;
using hudanchor::Runtime;
using hudanchor::TopologyFailure;

struct LayoutMemory : Memory {
    uint32_t game=0, observed=0;
    bool useLensIdentity=false;
    bool operator()(uint32_t address,uint32_t& value) noexcept {
        if(!Memory::operator()(address,value))return false;
        if(useLensIdentity)hudnative::normalizeShowDraw(exe,address,value,[&](uint32_t, uint32_t raw){
            const auto original=bf2oe_hud_reticle::BF2OE_ResolveNativeHudShowDraw(game,raw);
            return original==game+hudnative::ShowDrawEntryRva?exe+hudnative::ShowDrawEntryRva:0;
        });
        return true;
    }
    void show(uint32_t n,uint32_t next,float alpha=1){
        data[n]=exe+0x5386c8;
        data[n+4]=next;
        data[exe+hudnative::ShowDrawSlotRva]=observed;
        real(n+0x14,alpha);
    }
    void leaf(uint32_t n,float x,float y,float w,float h,uint32_t sibling,uint32_t type=0x535128){
        box(n,n+0x100,x,y,w,h,sibling);
        data[n+0x100]=exe+type;
    }
    void list(uint32_t n,float x){
        constexpr uint32_t manager=0x30000,controller=0x31000,model=0x32000,leaf=nativeList;
        box(n,leaf,x,5,505,600);
        data[leaf]=exe+0x538418;data[exe+0x538418+0x54]=exe+0x42bc60;
        data[exe+0x538418+0x68]=exe+0x3c5c80;data[exe+0x610890]=manager;
        data[manager]=exe+0x526130;data[manager+0x144]=controller;
        data[controller]=exe+0x5339d8;data[controller+0x78]=model;
        data[model]=exe+0x536880;data[model+0x10]=leaf;data[model+0x20]=0x01010000;
        data[leaf+0x14]=model;data[leaf+0x94]=0x100;real(leaf+0xf8,1);
        for(unsigned i=0x48;i<=0x54;i+=4)data[leaf+i]=0;
        for(unsigned i=0xa8;i<=0xc4;i+=4)data[leaf+i]=0;
    }
    static constexpr uint32_t nativeList=0x33000;
};

unsigned currentGui(){return 0;}

void verifyPlacement(LayoutMemory& m, uint32_t root, const float* rect,float expected){
    m.useLensIdentity=false;
    const auto rejected=inspectLayout(root,exe,rect,m);
    assert(!rejected.valid&&rejected.evidence.reason==TopologyFailure::UnknownDraw);
    m.useLensIdentity=true;
    const auto layout=inspectLayout(root,exe,rect,m);
    assert(layout.valid);
    Runtime placement;placement.width=1600;placement.height=900;
    placement.enter(1,1,{},parent,true);
    placement.enter(root,2,layout,rect,false);
    assert(!placement.top()->blocked);
    assert(std::fabs(placement.top()->ownShift-expected)<.001f);
    placement.leave(root,2);placement.leave(1,1);
    assert(!placement.broken&&!placement.depth&&!placement.hasBorrowedParent());
}
}

int main(){
    using namespace bf2oe_hud_reticle;
    gameBase=static_cast<BYTE*>(VirtualAlloc(nullptr,hudnative::ShowDrawSlotRva+4,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(gameBase);
    LayoutMemory m;m.game=uint32_t(reinterpret_cast<uintptr_t>(gameBase));
    m.observed=uint32_t(reinterpret_cast<uintptr_t>(&cull_paint));
    auto& slot=*reinterpret_cast<uint32_t*>(gameBase+hudnative::ShowDrawSlotRva);
    slot=m.observed;
    assert(!BF2OE_ResolveNativeHudShowDraw(m.game,m.observed));
    active=currentGui;
    assert(BF2OE_ResolveNativeHudShowDraw(m.game,m.observed)==m.game+CullPaint);
    assert(!BF2OE_ResolveNativeHudShowDraw(m.game+1,m.observed));
    assert(!BF2OE_ResolveNativeHudShowDraw(m.game,m.observed+1));
    slot=m.observed+1;
    assert(!BF2OE_ResolveNativeHudShowDraw(m.game,m.observed));
    slot=m.observed;
    uint32_t other=m.observed;
    hudnative::normalizeShowDraw(exe,exe+hudnative::ShowDrawSlotRva+4,other,[](uint32_t,uint32_t){
        assert(false);return 0u;
    });
    assert(other==m.observed);

    constexpr uint32_t root=0x40000,show=0x41000,a=0x42000,b=0x43000,c=0x44000,d=0x45000;
    m.split(root,show);m.show(show,a);
    const float edge=400.f/3.f;
    // Both mods place these minimap children at the same 800x600 coordinates.
    m.leaf(a,602,20,18,12,b);m.leaf(b,772,20,18,12,0);
    verifyPlacement(m,root,parent,edge);
    m.data[exe+0x5360c0+0x54]=exe+0x42bc60;m.data[exe+0x5360c0+0x68]=exe+0x3d39b0;
    m.leaf(a,605,0,49,15,b);m.leaf(b,738,0,49,15,c);
    m.leaf(c,612,2,27,10,d,0x5360c0);m.leaf(d,756,2,27,10,0,0x5360c0);
    verifyPlacement(m,root,parent,edge);

    const float left[5]={-401,263,400,64,1},right[5]={-63,197,600,100,1};
    m.leaf(a,6,12,133,6,b);m.leaf(b,24,7,111,8,0);
    verifyPlacement(m,root,left,-edge);
    m.leaf(a,301,64,400,39,b);m.leaf(b,414,70,34,10,0,0x5360c0);
    verifyPlacement(m,root,right,edge);

    m.list(a,0);verifyPlacement(m,root,parent,-edge);
    m.list(a,-135);verifyPlacement(m,root,parent,0);
    m.show(show,a,0);assert(inspectLayout(root,exe,parent,m).leaves==0);
    m.show(show,a);
    m.data[exe+hudnative::ShowDrawSlotRva]=m.observed+1;
    assert(inspectLayout(root,exe,parent,m).evidence.reason==TopologyFailure::UnknownDraw);
    assert(slot==m.observed);
    VirtualFree(gameBase,0,MEM_RELEASE);
    std::puts("PASS authenticated Lens Show, minimap flags and tickets, lower HUD corners, PoE2 chat and authored bf2 chat");
}
