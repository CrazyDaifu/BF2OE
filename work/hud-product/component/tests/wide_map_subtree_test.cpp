#include "../src/wide_map_subtree/subtree_proof.hpp"
#include <cassert>
#include <cstdio>
#include <map>

struct Reader {
 std::map<uint32_t,uint8_t> bytes;
 void put(uint32_t p,uint32_t v){for(unsigned j=0;j<4;++j)bytes[p+j]=uint8_t(v>>(8*j));}
 bool operator()(uint32_t p,uint32_t& v){v=0;for(unsigned j=0;j<4;++j){auto i=bytes.find(p+j);if(i==bytes.end())return false;v|=uint32_t(i->second)<<(8*j);}return true;}
 template<size_t N,size_t R> void install(uint32_t exe,uint32_t rva,const uint8_t (&data)[N],const uint16_t (&relocs)[R],unsigned n){
  for(unsigned i=0;i<N;++i)bytes[exe+rva+i]=data[i];
  for(unsigned j=0;j<n;++j){auto x=relocs[j];uint32_t preferred=0;for(unsigned k=0;k<4;++k)preferred|=uint32_t(data[x+k])<<(8*k);put(exe+rva+x,exe+(preferred-0x400000));}
 }
};
struct Counting {Reader& reader;unsigned reads=0;bool operator()(uint32_t p,uint32_t& v){++reads;return reader(p,v);}};
struct Flipping {Reader& reader;uint32_t address=0;unsigned visits=0;uint32_t mask=1;bool operator()(uint32_t p,uint32_t& v){if(!reader(p,v))return false;if(p==address&&++visits==2)v^=mask;return true;}};
uint32_t bits(float f){uint32_t n;std::memcpy(&n,&f,4);return n;}
void compassCases(uint32_t exe){using namespace compass_candidate_native;Reader r;
 r.install(exe,CompassRva,CompassBytes,CompassRelocs,CompassCount);r.install(exe,QuadRva,QuadBytes,QuadRelocs,QuadCount);r.install(exe,FloorThunkRva,FloorThunkBytes,FloorThunkRelocs,FloorThunkCount);
 const uint32_t floor=0x77770000;r.put(exe+0x47f498,floor);r.put(exe+0x57f548,0x42652ee0);r.put(exe+0x4fa410,0x3b360b61);r.put(exe+0x4ee510,0x3f000000);
 const uint32_t node=0x100000,frame=0x120000,ctx=0x130000,v=exe+0x538b10;
 float parent[5]={-484,274,93,18,0};r.put(node,v);r.put(v+0x54,exe+0x42bc60);r.put(v+0x68,exe+0x3d0230);
 r.put(node+8,0x110000);r.put(node+0x8c,1);r.put(node+0xc0,0);r.put(node+0x98,bits(parent[2]));r.put(node+0x9c,bits(parent[3]));
 r.put(frame+0x18,ctx);r.put(ctx,0);r.put(ctx+4,0);r.put(ctx+0xc,bits(1));
 assert(compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0x8c,2);assert(compass_candidate::prove(node,exe,frame,parent,floor,r));
 r.put(node+0x8c,0);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0x8c,1);
 r.put(node+0xc0,0x100);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0xc0,0);
 r.put(node+0x98,bits(94));assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0x98,bits(93));
 r.put(ctx+0xc,bits(.5f));assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(ctx+0xc,bits(1));
 r.put(node+0x8c,3);r.put(node+0x98,bits(100));r.put(node+0x9c,bits(25));r.put(node+0x88,0x160000);r.put(0x160000,bits(1.58f));r.put(node+0x70,75);r.put(node+0xac,0);
 for(uint32_t flags:{0x0000u,0x0100u,0x0200u,0xff00u,0xa5a50200u}){
  r.put(node+0xc0,flags);
  assert(compass_candidate::prove(node,exe,frame,parent,floor,r));
 }
 r.put(node+0xc0,0x0201);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0xc0,0x0200);
 r.put(node+0x70,101);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(node+0x70,75);
 r.bytes[exe+0x3d0533]^=1;assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.bytes[exe+0x3d0533]^=1;
 r.put(0x160000,0x7fc00000);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(0x160000,bits(1.58f));
 r.put(exe+0x47f498,floor+1);assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.put(exe+0x47f498,floor);
 r.bytes[exe+CompassRva]^=1;assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));r.bytes[exe+CompassRva]^=1;
 r.bytes[exe+QuadRva]^=1;assert(!compass_candidate::prove(node,exe,frame,parent,floor,r));
}
void effectCases(){Reader r;const uint32_t exe=0x400000,node=0x100000,v=0x110000,e=0x120000,ev=0x130000;
 r.put(node,v);r.put(node+4,0);r.put(node+8,e);r.put(v+0x54,exe+0x42c240);r.put(v+0x68,exe+0xd2ab0);
 r.put(e,ev);r.put(ev+0x40,exe+0x3c2190);r.put(ev+0x44,exe+0x2b5900);r.put(ev+0x4c,exe+0x3c21f0);r.put(ev+0x50,exe+0x3c22c0);
 candidate_effect::Wrapper s;assert(candidate_effect::wrapper(node,exe,r,s));assert(candidate_effect::sameWrapper(s,exe,r));
 r.put(ev+0x50,exe+123);assert(!candidate_effect::sameWrapper(s,exe,r));r.put(ev+0x50,exe+0x3c22c0);
 r.put(v+0x68,exe+123);assert(!candidate_effect::sameWrapper(s,exe,r));r.put(v+0x68,exe+0xd2ab0);
 r.put(v+0x54,exe+0x42c4e0);r.put(ev+0x40,exe+0x3960b0);r.put(ev+0x44,exe+0x40d430);r.put(ev+0x4c,exe+0x434f10);r.put(ev+0x50,exe+0x434f70);
 assert(candidate_effect::wrapper(node,exe,r,s));assert(candidate_effect::sameWrapper(s,exe,r));
 r.put(node+8,0);assert(!candidate_effect::sameWrapper(s,exe,r));
 const uint32_t show=0x140000,sv=0x150000;r.put(show,sv);r.put(sv+0x54,exe+0x435df0);r.put(show+4,0x160000);
 candidate_effect::Show sh;r.put(show+0x14,bits(1));assert(candidate_effect::show(show,exe,r,sh));assert(candidate_effect::sameShow(sh,exe,r));
 r.put(show+0x14,bits(.5f));assert(!candidate_effect::sameShow(sh,exe,r));assert(!candidate_effect::show(show,exe,r,sh));
 r.put(show+0x14,bits(0));assert(candidate_effect::show(show,exe,r,sh));
 assert(!candidate_effect::code(exe,false,r)); // no native code is not proof
}
void installAll(Reader& r,uint32_t exe){
 {using namespace compass_candidate_native;
 #define C(x) r.install(exe,x##Rva,x##Bytes,x##Relocs,x##Count)
 C(Compass);C(Quad);C(ColorWrapper);C(Split);C(Transform);C(ContextScalar);C(ScalarCompare);C(Picture);C(FloorThunk);
 #undef C
 }
 {using namespace fadepredicate_native;
 #define P(x) r.install(exe,x##Rva,x##Bytes,x##Relocs,x##RelocCount)
 P(ShowDraw);P(AlphaWrapper);P(SharedDraw);P(DefaultCallback);P(AlphaText);P(AlphaPicture);P(AlphaSetter);P(AlphaGetter);
 #undef P
 }
 {using namespace widepicture::nativecode;
 #define W(x) r.install(exe,x##Rva,x##Bytes,x##Relocs,x##RelocCount)
 W(BarDraw);W(BarJump);W(Setter);W(Getter);
 #undef W
 }
 {using namespace hudtextedge::nativecode;const uint16_t relocs[]={0x2f,0x4d,0x68,0x83};const uint16_t none[]={0};
 r.install(exe,TextRva,TextBytes,relocs,4);r.install(exe,PictureRva,PictureBytes,relocs,4);
 r.install(exe,WriterRva,WriterBytes,none,0);r.install(exe,TextDispatchRva,TextDispatchBytes,none,0);
 r.install(exe,PictureDispatchRva,PictureDispatchBytes,none,0);r.install(exe,TextChainRva,TextChainBytes,none,0);r.install(exe,PictureChainRva,PictureChainBytes,none,0);
 }
 r.put(exe+0x47fe78,bits(1));r.put(exe+0x53c850,bits(0));r.put(exe+0x54a0bc,bits(-3));r.put(exe+0x49c3a8,bits(3));
 r.put(exe+0x57f548,0x42652ee0);r.put(exe+0x4fa410,0x3b360b61);r.put(exe+0x4ee510,0x3f000000);r.put(exe+0x47f498,0x77770000);
}
void subtreeCases(uint32_t exe){Reader r;const uint32_t root=0x100000,tr=0x101000,rgb=0x102000,alpha=0x103000,show=0x104000,pic=0x105000,bar=0x106000,compass=0x107000;
 const uint32_t splitV=0x110000,transformV=0x111000,rgbV=0x112000,alphaV=0x113000,showV=0x114000,ev=0x115000,ea=0x116000,eva=0x117000,frame=0x120000,ctx=0x130000,parentPtr=0x140000;
 installAll(r,exe);candidate_subtree::Hooks hooks{0x700000,0x700100,0x700200,0x700300,0x77770000,true};
 auto patch=[&](uint32_t site,uint32_t target,unsigned length){r.bytes[site]=0xe9;r.put(site+1,target-(site+5));for(unsigned i=5;i<length;++i)r.bytes[site+i]=0x90;};
 patch(exe+0x42d386,hooks.transformEntry,5);patch(exe+0x42d404,hooks.transformExit,6);patch(exe+0x435904,hooks.splitEntry,6);patch(exe+0x43591a,hooks.splitExit,6);
 float parent[5]={-400,-300,800,600,0};r.put(frame+0x10,parentPtr);for(unsigned i=0;i<5;++i)r.put(parentPtr+4*i,bits(parent[i]));r.put(frame+0x18,ctx);r.put(ctx,0);r.put(ctx+4,0);r.put(ctx+0xc,bits(1));
 auto init=[&](uint32_t node,uint32_t v,uint32_t d,uint32_t sibling,uint32_t child){r.put(node,v);r.put(node+4,sibling);r.put(node+8,child);r.put(v+0x54,exe+d);r.put(v+0x68,exe+0xd2ab0);};
 init(root,splitV,0x4358f0,0,tr);init(tr,transformV,0x42d340,0,rgb);
 const float t[6]={-84,574,93,18,0,0};for(unsigned i=0;i<6;++i)r.put(tr+0xc+4*i,bits(t[i]));
 init(rgb,rgbV,0x42c240,alpha,ev);r.put(ev,ea);r.put(ea+0x40,exe+0x3c2190);r.put(ea+0x44,exe+0x2b5900);r.put(ea+0x4c,exe+0x3c21f0);r.put(ea+0x50,exe+0x3c22c0);
 init(alpha,alphaV,0x42c4e0,show,eva);r.put(eva,0x118000);r.put(0x118040,exe+0x3960b0);r.put(0x118044,exe+0x40d430);r.put(0x11804c,exe+0x434f10);r.put(0x118050,exe+0x434f70);
 const uint32_t p1=0x119000,p2=0x11a000,pic2=0x11b000,bt=0x11c000;
 r.put(show,showV);r.put(showV+0x54,exe+0x435df0);r.put(show+4,p1);r.put(show+0x14,bits(1));
 auto transform=[&](uint32_t node,uint32_t sibling,uint32_t child,float x,float y,float w,float h){init(node,transformV,0x42d340,sibling,child);float a[6]={x,y,w,h,0,0};for(unsigned i=0;i<6;++i)r.put(node+0xc+4*i,bits(a[i]));};
 transform(p1,p2,pic,-2,-132,27,23);transform(p2,bt,pic2,-2,-117,27,23);transform(bt,compass,bar,-51,-139,195,15);
 auto picture=[&](uint32_t node,uint32_t v,uint32_t cb,uint32_t sibling){r.put(node,v);r.put(node+4,sibling);r.put(node+8,0x150000);r.put(v+0x54,exe+0x42bc60);r.put(v+0x68,exe+cb);r.put(node+0xc,0);r.put(node+0x1c,node+0x20);r.put(node+0x24,bits(0));r.put(node+0x3c,0);};
 picture(pic,exe+0x535128,0x3acab0,0);picture(pic2,exe+0x535128,0x3acab0,0);picture(bar,exe+0x538f70,0x3d1450,0);
 for(unsigned i=0;i<4;++i)r.put(bar+0x64+4*i,0);r.put(bar+0x74,1);r.put(bar+0x8c,0);r.put(bar+0x88,0x160000);r.put(0x160000,bits(1));
 r.put(compass,exe+0x538b10);r.put(compass+4,0);r.put(compass+8,0x150000);r.put(exe+0x538b10+0x54,exe+0x42bc60);r.put(exe+0x538b10+0x68,exe+0x3d0230);
 r.put(compass+0x8c,3);r.put(compass+0xc0,0x100);r.put(compass+0x98,bits(500));r.put(compass+0x9c,bits(25));r.put(compass+0x88,0x170000);r.put(0x170000,bits(1.58f));r.put(compass+0x70,0);r.put(compass+0xac,2);
 auto good=candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r);if(!good.valid)std::fprintf(stderr,"subtree failure=%u node=%08x\n",unsigned(good.failure),good.node);assert(good.valid&&good.visited==12&&good.bars==1&&good.compasses==1&&good.wrappers==2&&good.shows==1&&good.pictureGeometryWitnesses==2);
 auto uninstalled=hooks;uninstalled.installed=false;assert(candidate_subtree::inspect(root,exe,frame,parent,uninstalled,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Code);
 auto foreign=hooks;foreign.splitEntry+=1;assert(candidate_subtree::inspect(root,exe,frame,parent,foreign,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Code);
 auto foreignFloor=hooks;foreignFloor.crtFloor+=1;assert(candidate_subtree::inspect(root,exe,frame,parent,foreignFloor,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Code);
 r.bytes[exe+0x42d409]^=1;assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Code);r.bytes[exe+0x42d409]^=1;
 r.put(tr+0xc,bits(884));r.put(p1+0xc,bits(2));r.put(p2+0xc,bits(2));r.put(bt+0xc,bits(51));
 assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,133.33333f,r).valid);
 r.put(tr+0xc,bits(-84));r.put(p1+0xc,bits(-2));r.put(p2+0xc,bits(-2));r.put(bt+0xc,bits(-51));
 Counting measured{r};auto measuredProof=candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,measured);assert(measuredProof.valid);std::printf("synthetic subtree reader operations=%u (not game FPS or runtime latency)\n",measured.reads);
 r.put(pic2+8,0);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Picture);r.put(pic2+8,0x150000);
 r.put(pic+0x24,bits(1));assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Picture);r.put(pic+0x24,bits(0));
 r.put(p2+0x10,bits(-132));assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Picture);r.put(p2+0x10,bits(-117));
 r.put(p2+0xc,bits(-60));assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Picture);r.put(p2+0xc,bits(-2));
 r.put(p2+8,pic);assert(!candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).valid);r.put(p2+8,pic2);
 assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,133.33333f,r).failure==candidate_subtree::Failure::Picture);
 assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-100.f,r).failure==candidate_subtree::Failure::Input);
 r.put(compass+0x8c,0);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Compass);r.put(compass+0x8c,3);
 r.put(compass+0xc0,0x101);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Compass);
 for(uint32_t flags:{0x0000u,0x0200u}){
  r.put(compass+0xc0,flags);
  const auto result=candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r);
  assert(result.valid&&result.compasses==1&&result.pictureGeometryWitnesses==2);
 }
 Flipping movingWrap{r,compass+0xc0,0,0x100};
 assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,movingWrap).failure==candidate_subtree::Failure::Changed);
 r.put(compass+0xc0,0x100);
 r.put(bar+0x64,20);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Bar);r.put(bar+0x64,0);
 r.put(0x160000,0x7fc00000);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Bar);r.put(0x160000,bits(1));
 Flipping movingShow{r,show+0x14};assert(!candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,movingShow).valid);
 Flipping movingCompass{r,compass+0x8c};assert(!candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,movingCompass).valid);
 Flipping movingHeading{r,0x170000};assert(!candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,movingHeading).valid);
 Flipping movingEffect{r,ea+0x50};assert(!candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,movingEffect).valid);
 r.put(ea+0x50,exe+1);assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Effect);r.put(ea+0x50,exe+0x3c22c0);
 r.put(show+0x14,bits(.5f));assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Show);r.put(show+0x14,bits(1));
 r.put(show+0x14,bits(0));r.put(compass+0x8c,0);auto hidden=candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r);assert(!hidden.valid&&hidden.failure==candidate_subtree::Failure::Picture);r.put(compass+0x8c,3);r.put(show+0x14,bits(1));
 r.put(ctx+0xc,bits(.5f));assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Context);r.put(ctx+0xc,bits(1));
 r.bytes[exe+compass_candidate_native::TransformRva]^=1;assert(candidate_subtree::inspect(root,exe,frame,parent,hooks,1600,900,-133.33333f,r).failure==candidate_subtree::Failure::Code);
}
int main(){compassCases(0x400000);compassCases(0x500000);effectCases();subtreeCases(0x400000);subtreeCases(0x500000);std::puts("PASS bounded mixed subtree and restricted effect/compass contracts; not a Map association or final draw proof");return 0;}
