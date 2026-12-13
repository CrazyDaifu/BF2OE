// Actual inspectLayout Reader + Runtime plus the exact production
// diagnostic context-gate text extracted into wide_context_gate.inc.
#define main hud_existing_suite_main
#include "group_edge_runtime_test.cpp"
#undef main
#include "../src/text_edge_context.hpp"
#include "../src/wide_picture_context.hpp"
#include "native_color_code_fixture.hpp"

static void applyContextGate(TreeLayout& layout,Memory& memory,uint32_t frame){
 struct Frame {uint32_t ebp;};Frame saved{frame};const Frame* f=&saved;auto& read=memory;const uint32_t exeBase=Memory::exe;
 #include "wide_context_gate.inc"
 (void)textEdgeTreeProof;
}
static TreeLayout inspectWide(Memory& memory,uint32_t root,const float* parent,uint32_t frame,float width=1600,float height=900){
 auto layout=inspectLayout(root,Memory::exe,parent,memory,nullptr,false,0,nullptr,nullptr,width,height);
 applyContextGate(layout,memory,frame);return layout;
}
struct ChangingRead {
 Memory& memory;uint32_t address=0,replacement=0;unsigned hits=0;
 bool operator()(uint32_t a,uint32_t& v){if(a==address&&++hits==2)memory.words[a]=replacement;return memory(a,v);}
};
struct MissingOnce {
 Memory& memory;uint32_t address=0;unsigned hits=0;
 bool operator()(uint32_t a,uint32_t& v){if(a==address&&++hits==1)return false;return memory(a,v);}
};
struct ChangingOther {
 Memory& memory;uint32_t trigger=0,target=0,replacement=0;unsigned hits=0;
 bool operator()(uint32_t a,uint32_t& v){if(a==trigger&&++hits==2)memory.words[target]=replacement;return memory(a,v);}
};
struct CountedRead {
 Memory& memory;uint32_t address=0;bool failFirst=false;unsigned hits=0;
 bool operator()(uint32_t a,uint32_t& v){if(a==address){++hits;if(failFirst&&hits==1)return false;}return memory(a,v);}
};
static void sharedWrapperRead(){
 // This carrier satisfies both probes at entry: it is a bottom-corner
 // Transform and an anchored Picture/Text candidate with 2px text overhang.
 const uint32_t rt=0x900000,wrapper=0x901000,row=0x902000,bg=0x903000,pic=0x904000,txt=0x905000,txtLeaf=0x906000;
 Memory m;m.transform(rt,wrapper,620,550,180,50);m.context(wrapper,Memory::effectContextV,row);m.words[wrapper+8]=0;
 m.transform(row,bg,0,36,180,14);m.transform(bg,pic,0,0,180,14,txt);m.leaf(pic);m.words[pic+0x3c]=0;
 m.transform(txt,txtLeaf,2,-2,180,14);m.leaf(txtLeaf,Memory::textV);
 {CountedRead read{m,wrapper+8};auto l=inspectLayout(rt,Memory::exe,authoredParent,read,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(l.valid&&l.textEdgeSide==1&&l.widePictureSnapshotCount>0&&read.hits==2);}
 {CountedRead read{m,wrapper+8,true};hudtextedge::Evidence why{};
  auto l=inspectLayout(rt,Memory::exe,authoredParent,read,nullptr,false,0,nullptr,&why,1600,900);
  assert(l.valid&&!l.textEdgeSide&&!l.widePictureGuardSide&&why.reason==hudtextedge::Reject::ContextRead&&read.hits==1);}
 // Text-only admission retains its previous one traversal read plus closure.
 {CountedRead read{m,wrapper+8};auto l=inspectLayout(rt,Memory::exe,authoredParent,read);
  assert(l.valid&&l.textEdgeSide==1&&read.hits==2);}
 // With neither probe active the ordinary native reader still never touches
 // wrapper+8: the wrapper's context payload is not a child pointer.
 {Memory legacy=m;legacy.transform(rt,wrapper,10,0,180,50);CountedRead read{legacy,wrapper+8};
  auto l=inspectLayout(rt,Memory::exe,authoredParent,read);assert(l.valid&&!l.textEdgeSide&&read.hits==0);}
 // Wide-only admission retains its previous one traversal read plus closure.
 {const uint32_t outer=0x910000,sp=0x911000,w=0x912000,t=0x913000,p=0x914000;
  Memory only;only.transform(outer,sp,401,563,400,64);only.split(sp,w);only.context(w,Memory::effectContextV,t);only.words[w+8]=0;
  only.transform(t,p,400,-42,105,66);only.leaf(p);only.words[p+8]=0x12345678;only.words[p+0x3c]=0;
  CountedRead read{only,w+8};auto l=inspectLayout(outer,Memory::exe,authoredParent,read,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(l.valid&&!l.textEdgeSide&&l.widePictureGuardSide==1&&read.hits==2);}
}
int main(){
 sharedWrapperRead();
 // The existing runtime SOURCE suite is run separately by the test runner;
 // its renamed main has no explicit return and must not be invoked here.
 const uint32_t root=0x100000,split=0x101000,bg=0x102000,picture=0x103000,text=0x104000,textLeaf=0x105000,icon=0x106000,iconLeaf=0x107000,show=0x108000;
 Memory m;m.transform(root,split,401,563,400,64);m.split(split,show);
 const uint32_t showV=Memory::exe+0x5386c8;m.words[showV+0x54]=Memory::exe+0x435df0;
 m.words[show]=showV;m.words[show+4]=bg;m.words[show+8]=0;m.value(show+0x14,1);
 m.transform(bg,picture,400,-42,105,66,text);m.leaf(picture);m.words[picture+8]=0x12345678;m.words[picture+0x3c]=0;
 m.transform(text,textLeaf,371,-42,120,33,icon);m.leaf(textLeaf,Memory::textV);
 m.transform(icon,iconLeaf,700,-42,105,66);m.leaf(iconLeaf);m.words[iconLeaf+8]=0x12345678;m.words[iconLeaf+0x3c]=0;
 const float inner[5]={1,263,400,64,1};const uint32_t frame=0x300000,ctx=0x310000;
 m.words[frame+0x18]=ctx;m.words[ctx]=0;m.words[ctx+4]=0;m.value(ctx+0xc,1);
 auto whole=m.inspect(root,authoredParent);assert(whole.valid&&whole.leaves==3);near(whole.group.bounds.left,372);near(whole.group.bounds.right,806);
 auto witness=m.inspect(bg,inner);near(witness.group.bounds.left,401);near(witness.group.bounds.right,506);
 auto kind=Runtime::FrameKind::Transform;
 // Baseline uses the real production Runtime and reproduces R57's extra move.
 Runtime before;before.width=1600;before.height=900;before.enter(1,100,{},authoredParent,true);
 before.enter(root,200,whole,authoredParent,false,kind);near(before.top()->ownShift,400.f/3);
 // The mirror scanner now populates the hint itself, with native node reads,
 // closure verification, exact extracted context gate, and no manual boolean.
 auto guardedLayout=inspectWide(m,root,authoredParent,frame);assert(guardedLayout.valid&&guardedLayout.widePictureGuardSide==1&&
  guardedLayout.widePictureGeometrySide==1&&guardedLayout.widePictureGeometryNode==picture&&guardedLayout.widePictureWitnessNode==picture&&guardedLayout.widePictureSnapshotCount>0);
 Runtime guarded;guarded.width=1600;guarded.height=900;guarded.enter(1,100,{},authoredParent,true);
 guarded.enter(root,200,guardedLayout,authoredParent,false,kind);assert(guarded.top()->blocked&&guarded.top()->widePictureVeto&&!guarded.top()->owner&&!guarded.top()->ownShift);
 auto child=m.inspect(bg,inner);guarded.enter(bg,300,child,inner,false,kind);assert(guarded.top()->blocked&&!guarded.top()->ownShift);
 guarded.leave(bg,300,kind);guarded.leave(root,200,kind);auto ordinary=box(380,260,396,280);
 guarded.enter(2,400,ordinary,authoredParent,false);near(guarded.top()->ownShift,400.f/3);
 // Invalid/hidden/fading/rotated/non-default-effect/missing Picture/ctx cannot
 // confer a hint. A valid opaque context still cannot prove texture pixels.
 m.value(show+0x14,0);assert(!inspectWide(m,root,authoredParent,frame).widePictureGuardSide);m.value(show+0x14,.5f);{auto fade=inspectWide(m,root,authoredParent,frame);assert(fade.widePictureGeometrySide==1&&!fade.widePictureGuardSide);}m.value(show+0x14,1);
 m.value(picture+0x24,1);{auto rotated=inspectWide(m,root,authoredParent,frame);assert(rotated.widePictureGeometrySide==1&&!rotated.widePictureWitnessNode&&!rotated.widePictureGuardSide);}m.value(picture+0x24,0);
 m.words[ctx+4]=1;{auto effect=inspectWide(m,root,authoredParent,frame);assert(effect.widePictureGeometrySide==1&&effect.widePictureWitnessNode==picture&&!effect.widePictureGuardSide);}m.words[ctx+4]=0;
 // Color-only effects may be valid for the Picture/Text edge proof, but wide
 // groups can contain other types and must retain the strict no-effect gate.
 {constexpr uint32_t effect=0x320000,vtable=0x330000;m.words[ctx+4]=effect;m.words[effect]=vtable;
  m.words[vtable+0x4c]=Memory::exe+0x3c21f0;m.words[vtable+0x50]=Memory::exe+0x3c22c0;
  testnativecolor::install(m,Memory::exe);
  TreeLayout both=guardedLayout;both.textEdgeSide=1;both.textEdgeOverhang=2;applyContextGate(both,m,frame);
  assert(both.textEdgeSide==1&&!both.widePictureGuardSide);m.words[ctx+4]=0;}
 m.words.erase(picture+0x1c);assert(!inspectWide(m,root,authoredParent,frame).widePictureGuardSide);m.words[picture+0x1c]=picture+0x20;
 // Closure rechecks prevent accepting a candidate if its parent changed
 // between initial geometry reading and close.
 ChangingRead changed{m,root+0xc,0x43c90000};auto stale=inspectLayout(root,Memory::exe,authoredParent,changed,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(!stale.widePictureGuardSide);m.value(root+0xc,401);
 ChangingRead alphaChanged{m,show+0x14,0};auto hiddenAtClose=inspectLayout(root,Memory::exe,authoredParent,alphaChanged,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(!hiddenAtClose.widePictureGuardSide);m.value(show+0x14,1);
 // Context wrapper state must match the actual traversal, not merely two
 // consecutive reads at closure. The replacement occurs after traversal when
 // the root rectangle is rechecked, before the wrapper itself is rechecked.
 {Memory changing=m;const uint32_t wrapper=0x109800;changing.split(split,wrapper);
  changing.context(wrapper,Memory::effectContextV,show);changing.words[wrapper+8]=0x1234;
  ChangingOther afterTraversal{changing,root+0xc,wrapper+8,0x5678};
  auto changedEffect=inspectLayout(root,Memory::exe,authoredParent,afterTraversal,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(changedEffect.valid&&!changedEffect.widePictureGuardSide);}
 // A transient first callback read failure must not be repaired by a later
 // successful read and accidentally grant a previously unproven guard.
 MissingOnce missingSplitCallback{m,Memory::splitV+0x68};auto transient=inspectLayout(root,Memory::exe,authoredParent,missingSplitCallback,nullptr,false,0,nullptr,nullptr,1600,900);
 assert(transient.valid&&!transient.widePictureGuardSide);
 assert(!inspectWide(m,root,authoredParent,frame,800,600).widePictureGuardSide);
 // A subtree may contain only SOME weapon-GUI leaves. The all-weapon
 // out.weaponGui flag alone is insufficient to protect mixed trees.
 {weaponguitreecases::Memory roles;for(const auto& pair:roles.words)m.words.emplace(pair.first,pair.second);
  const uint32_t branch=0x109000;m.split(split,branch);m.split(branch,show,icon);m.words[show+8]=weaponguitreecases::Memory::predicate;m.words[text+4]=0;
  auto mixed=inspectLayout(root,Memory::exe,authoredParent,m,nullptr,false,weaponguitreecases::Memory::model+0xa0,nullptr,nullptr,1600,900);
  assert(mixed.valid&&mixed.leaves==3&&!mixed.weaponGui&&!mixed.widePictureGuardSide);
 }
 // Larger complete groups are deliberately left on the existing path even
 // when they contain an otherwise qualifying Picture: bounded hot-path work.
 {Memory large;const uint32_t rt=0x500000,sp=0x501000,start=0x510000;large.transform(rt,sp,401,563,400,64);large.split(sp,start);
  for(unsigned i=0;i<17;++i){const uint32_t t=start+i*0x1000,p=t+0x100,next=i+1<17?t+0x1000:0;
   large.transform(t,p,i==0?400.f:200.f,-42,i==0?105.f:20.f,10,next);large.leaf(p);large.words[p+8]=0x12345678;large.words[p+0x3c]=0;}
  auto tooMany=inspectLayout(rt,Memory::exe,authoredParent,large,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(tooMany.valid&&tooMany.leaves==17&&!tooMany.widePictureGuardSide);
 }
 // The structural snapshot cap is independent from the existing 256-node
 // scanner bound: do not accept a partial guard when extra wrappers exist.
 {Memory large;const uint32_t rt=0x600000,sp=0x601000,start=0x610000,last=0x700000,pic=0x701000;
  large.transform(rt,sp,401,563,400,64);large.split(sp,start);
  for(unsigned i=0;i<129;++i){const uint32_t at=start+i*0x100,next=i+1<129?at+0x100:last;large.context(at,Memory::baseContextV,next);large.words[at+8]=0;}
  large.transform(last,pic,400,-42,105,66);large.leaf(pic);large.words[pic+8]=0x12345678;large.words[pic+0x3c]=0;
  auto tooDeep=inspectLayout(rt,Memory::exe,authoredParent,large,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(tooDeep.valid&&tooDeep.leaves==1&&!tooDeep.widePictureGuardSide);
 }
 // BF2 actual ammo SOURCE replay, but explicitly enable the proposed reader
 // at 16:9. This real fixture's root is Split, so Transform-only admission
 // must not generate a hint or change its single owner.
 {const AuthoredLeaf leaves[]={{301,64,400,39},{321,78,133,6},{325,73,79,8,Memory::barV},{449,65,30,16,Memory::textV},{449,90,5,7}};
  const AuthoredLeaf count[]={{412,71,34,10},{414,70,34,10,Memory::textV}};const uint32_t rt=0xd0000,countRoot=0xe0000;
  const float p[5]={-63,197,800,600,1};Memory orig;wrappedGroup(orig,rt,leaves,5);wrappedGroup(orig,countRoot,count,2);orig.words[rt+0x5004]=countRoot;orig.words[countRoot+4]=0;
  auto l=inspectLayout(rt,Memory::exe,p,orig,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(l.valid&&l.nativeSplit&&l.leaves==7&&!l.widePictureGuardSide);near(l.group.bounds.left,238);near(l.group.bounds.right,638);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},p,true);r.enter(rt,200,l,p,false);near(r.top()->ownShift,400.f/3);
 }
 // AP vehicle SOURCE replay under a native Transform producing its actual
 // recorded [-398,261,400,39] carrier. The scanner really runs with viewport
 // enabled; all relevant pictures remain inside the old canvas, so no hint.
 {const AuthoredLeaf leaves[]={{149,1,80,35},{233,12,100,6},{250,7,79,8,Memory::barV},
   {149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},
   {149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV},{149,1,8,8,Memory::occupiedV}};
  const uint32_t rt=0x800000,child=0x810000;Memory ap;ap.transform(rt,child,2,561,400,39);wrappedGroup(ap,child,leaves,9);ap.words[child+4]=0;
  auto l=inspectLayout(rt,Memory::exe,authoredParent,ap,nullptr,false,0,nullptr,nullptr,1600,900);
  assert(l.valid&&l.leaves==9&&l.rootCornerSide==-1&&!l.widePictureGuardSide);near(l.group.bounds.left,-249);near(l.group.bounds.right,-65);
  Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},authoredParent,true);r.enter(rt,200,l,authoredParent,false,kind);near(r.top()->ownShift,-400.f/3);
 }
 std::puts("PASS production reader + supplied context seam + Runtime; no final draw or game execution");
}
