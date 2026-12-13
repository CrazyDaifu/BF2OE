#include "../src/tree_layout_bounds.hpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <limits>
using namespace hudanchor;
struct Memory {
 static constexpr uint32_t exe=0x400000,split=0x9377d0,transform=0x935ec8,text=0x9360c0,
  show=0x9386c8,context=0x930088,baseContext=0x94a1d0,effectContext=0x94a448;
 std::map<uint32_t,uint32_t> words;
 Memory(){words[split+0x54]=0x8358f0;words[transform+0x54]=0x82d340;words[transform+0x68]=0x4d2ab0;
  words[text+0x54]=0x82bc60;words[text+0x68]=0x7d39b0;words[show+0x54]=0x835df0;
  for(auto v:{context,baseContext,effectContext}){words[v+0x54]=v==effectContext?0x82c4e0:0x82c240;words[v+0x68]=0x4d2ab0;}}
 bool operator()(uint32_t address,uint32_t& value){auto it=words.find(address);if(it==words.end())return false;value=it->second;return true;}
 void value(uint32_t address,float value){std::memcpy(&words[address],&value,4);}
 void node(uint32_t p,uint32_t v,uint32_t sibling=0){words[p]=v;words[p+4]=sibling;}
 void wrapper(uint32_t p,uint32_t v,uint32_t next){node(p,v,next);words[p+8]=0xdeadbeef;}
 void group(uint32_t p,uint32_t child,uint32_t sibling=0){node(p,split,sibling);words[p+8]=child;}
 void box(uint32_t p,float x,float y,float w,float h,uint32_t sibling=0){node(p,transform,sibling);words[p+8]=p+0x100;
  value(p+12,x);value(p+16,y);value(p+20,w);value(p+24,h);
  wrapper(p+0x100,context,p+0x200);wrapper(p+0x200,effectContext,p+0x300);node(p+0x300,text);}
 TreeLayout inspect(uint32_t node){const float parent[5]={-400,-300,800,600,1};return inspectLayout(node,exe,parent,*this);}
};
static void near(float a,float b){assert(std::fabs(a-b)<.001f);}
static void serverTickets(Memory& m){
 // The real server authored subtree is mixed: two left tickets and a central
 // clock in TimeItems. Real render-context wrappers surround those leaves.
 m.group(0x1000,0x1100,0xdeadbeef);m.wrapper(0x1100,Memory::baseContext,0x1200);m.wrapper(0x1200,Memory::effectContext,0x3000);
 m.box(0x3000,25,442,18,12,0x4000);m.box(0x4000,109,442,18,12,0x5000);
 m.group(0x5000,0x5100);m.node(0x5100,Memory::show,0x6000);m.value(0x5114,1); // binding+8 deliberately absent
 m.box(0x6000,365,8,70,10);
}
int main(){
 // One typed mini-layout classifier is shared by the drawing owner, not by
 // upload/material receipts. Authored horizontal overscan is preserved, just
 // as for ordinary groups. Viewport/aspect delta belongs to Runtime.
 assert(miniMapSide(-395,107,200,175)==-1); // actual escape client mini rectangle
 assert(miniMapSide(197,-300,203,203)==1&&miniMapSide(200,-100,200,200)==1);
 // RECBZ_RUSH's final mini rectangle: its center (-396,-194) lies inside the
 // old canvas, but its left origin is already hand-adjusted beyond that canvas.
 // The old center-only check incorrectly added another whole left edge delta.
 assert(!miniMapSide(-498,-296,204,204));
 assert(!miniMapSide(294,-296,204,204)); // symmetric manually placed right edge
 assert(!miniMapSide(-414,130,160,160)&&!miniMapSide(300,-100,200,200));
 assert(miniMapSide(-400,-300,204,204)==-1&&miniMapSide(196,-300,204,204)==1);
 assert(!miniMapSide(-400.001f,-300,204,204)&&!miniMapSide(196.001f,-300,204,204));
 assert(miniMapSide(-150,0,100,100)==-1&&miniMapSide(0,0,200,100)==1);
 assert(!miniMapSide(-50,0,200,100)&&!miniMapSide(-100,0,100,100));
 assert(!miniMapSide(-451,0,100,100)&&!miniMapSide(351,0,100,100)&&!miniMapSide(-300,251,100,100));
 assert(!miniMapSide(-300,0,401,100)&&!miniMapSide(-300,0,100,401));
 assert(!miniMapSide(-300,0,0,100)&&!miniMapSide(-300,0,100,-1));
 assert(!miniMapSide(std::numeric_limits<float>::quiet_NaN(),0,100,100));
 assert(!miniMapSide(-300,0,std::numeric_limits<float>::infinity(),100));
 Memory m;serverTickets(m);auto visible=m.inspect(0x1000);
 assert(visible.valid&&!visible.fullCanvas&&visible.leaves==3&&visible.left.vertices==8&&!visible.right.vertices);
 assert(!choose(visible.group,1600,900).side&&!authoredSide(visible.group));
 near(visible.left.bounds.left,-375);near(visible.left.bounds.right,-273);near(visible.left.bounds.top,142);near(visible.left.bounds.bottom,154);
 auto permission=chooseSideCluster(visible,-1,1600,900);assert(permission.side==-1);near(permission.ndcOffset,-.25f);
 assert(!chooseSideCluster(visible,1,1600,900).side&&!chooseSideCluster(visible,0,1600,900).side);
 auto friendly=m.inspect(0x3000),enemy=m.inspect(0x4000),clock=m.inspect(0x6000);
 assert(friendly.valid&&enemy.valid&&clock.valid&&friendly.leaves==1&&enemy.leaves==1&&clock.leaves==1);
 assert(choose(friendly.group,1600,900).side==-1&&!choose(enemy.group,1600,900).side);
 assert(authoredSide(enemy.group)==-1&&chooseSideCluster(visible,authoredSide(enemy.group),1600,900).side==-1);
 assert(!authoredSide(clock.group)&&!chooseSideCluster(visible,authoredSide(clock.group),1600,900).side);
 // The cached native Show alpha is already evaluated, including fade. Zero
 // and negative alpha skip the downstream chain; positive fades still draw.
 for(float alpha:{0.f,-.1f}){m.value(0x5114,alpha);auto hidden=m.inspect(0x1000);
  assert(hidden.valid&&hidden.leaves==2&&choose(hidden.group,1600,900).side==-1);
  assert(chooseSideCluster(hidden,-1,1600,900).side==-1);near(hidden.left.bounds.right,-273);}
 m.value(0x5114,.001f);auto fading=m.inspect(0x1000);assert(fading.valid&&fading.leaves==3&&!choose(fading.group,1600,900).side);
 assert(chooseSideCluster(fading,-1,1600,900).side==-1);
 m.value(0x5114,std::numeric_limits<float>::quiet_NaN());assert(!m.inspect(0x1000).valid);m.value(0x5114,1);
 // Visible unknown descendants reject the complete branch even when its
 // previously visited left cluster would otherwise appear usable.
 m.words[0x6300]=0x991000;m.words[0x991054]=0x82bc60;m.words[0x991068]=0x799999;
 auto unknown=m.inspect(0x1000);assert(!unknown.valid&&unknown.left.vertices==8&&!chooseSideCluster(unknown,-1,1600,900).side);
 m.value(0x5114,0);assert(m.inspect(0x1000).valid);m.value(0x5114,1);m.words[0x6300]=Memory::text;
 m.words[Memory::context+0x68]=0x799999;assert(!m.inspect(0x1000).valid);m.words[Memory::context+0x68]=0x4d2ab0;
 // A full-canvas authored drawable vetoes both side clusters, rather than
 // allowing a known corner from an otherwise unsuitable complete branch.
 m.box(0x6000,0,0,800,600);auto full=m.inspect(0x1000);assert(full.valid&&full.fullCanvas&&full.left.vertices==8);
 assert(!chooseSideCluster(full,-1,1600,900).side&&!chooseSideCluster(full,1,1600,900).side);
 // Membership uses the full leaf box: a left-to-center crossing box stays
 // central; an exact right=-100 boundary is wholly left.
 m.box(0x6000,250,8,100,10);auto crossing=m.inspect(0x1000);assert(crossing.valid&&crossing.left.vertices==8);assert(!authoredSide(m.inspect(0x6000).group));
 m.box(0x6000,200,442,100,10);auto boundary=m.inspect(0x1000);assert(boundary.valid&&boundary.left.vertices==12&&authoredSide(m.inspect(0x6000).group)==-1);
 // Right-side aggregation is symmetric, and neither side inherits the
 // opposite side's permission. The clock's root sibling is still excluded
 // when inspected as a smaller Transform subtree.
 m.box(0x6000,365,8,70,10,0x7000);m.box(0x7000,654,495,140,102);auto dual=m.inspect(0x1000);
 assert(dual.valid&&dual.leaves==4&&chooseSideCluster(dual,-1,1600,900).side==-1&&chooseSideCluster(dual,1,1600,900).side==1);
 assert(!authoredSide(m.inspect(0x6000).group)&&authoredSide(m.inspect(0x7000).group)==1);
 auto invalid=dual;invalid.valid=false;assert(!chooseSideCluster(invalid,-1,1600,900).side);
 auto bad=dual.left;bad.closed=false;assert(!authoredSide(bad));bad=dual.left;bad.fault=true;assert(!authoredSide(bad));
 std::puts("PASS complete passive side clusters: server tickets share left authority; visible/hidden/fading clock stays central; typed context chains, full-box membership and unknown/fullcanvas barriers");
}
