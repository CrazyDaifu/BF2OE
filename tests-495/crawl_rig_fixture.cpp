#define P17_FIXTURE
#include "../work/crawl/directional.cpp"
#include <cstdio>
#include <cstring>

static u32 actor[0x2bc/4],weapon[0x1a8/4],weaponTemplate[0x24c/4];
static u32 component[2],context[0x64/4],skeleton[6],renderer[0x17c/4],ammo[0x40/4];
static u32 defs[70][36/4],sentinel[1],node[3],instance[0x4c/4];
static LM palette[70],native[70];
static u32 checks;
#define CHECK(condition) do { ++checks; if(!(condition))return __LINE__; } while(0)

template<class T> static void set(void* object,u32 offset,T value){
 std::memcpy(static_cast<unsigned char*>(object)+offset,&value,sizeof(value));
}
static void parent(u32 bone,short value){set(defs[bone],6,value);}
static void profile(short left,short right){
 for(u32 bone=0;bone<70;++bone){
  defs[bone][0]=bone;
  parent(bone,(short)RootParents[bone]);
 }
 parent(7,left);
 parent(33,right);
}
static bool near(const LM& a,const LM& b){
 for(u32 i=0;i<16;++i)if(LA(a.v[i]-b.v[i])>.00001f)return false;
 return true;
}
static void setup(){
 weapon[0]=0x8ed768;
 set(weapon,0x14,static_cast<void*>(weaponTemplate));
 set(weapon,0x1a4,static_cast<void*>(component));
 weaponTemplate[0x248/4]=2;
 component[0]=0x8f6ca0;
 set(component,4,static_cast<void*>(context));
 set(context,0x14,.5f);
 set(context,0x20,.6f);
 actor[0x230/4]=2;
 set(actor,0x38,static_cast<void*>(renderer));
 set(actor,0x288,static_cast<void*>(skeleton));
 set(skeleton,8,static_cast<void*>(defs));
 set(skeleton,0x10,static_cast<void*>(palette));
 skeleton[0x14/4]=70;
 set(renderer,0x174,static_cast<void*>(palette));
 renderer[0x178/4]=70;
 LM world;
 MI(world);
 set(actor,0x88,world);
 for(u32 bone=0;bone<70;++bone){
  MI(native[bone]);
  SP(native[bone],V(.03f*bone, .02f*bone,-.01f*bone));
 }
 native[0].v[5]=native[0].v[10]=.8f;
 native[0].v[6]=.6f;
 native[0].v[9]=-.6f;
 native[69].v[15]=0; // Missing attachment is passed through.
 std::memcpy(palette,native,sizeof(palette));
 PlaneFixtureActor=actor;PlaneFixtureWeapon=weapon;PlaneFixtureRenderer=renderer;
 CrawlEnabled=1;CrawlMode=1;

 set(context,0x60,static_cast<void*>(sentinel));
 set(sentinel,0,static_cast<void*>(node));
 set(node,0,static_cast<void*>(sentinel));
 set(node,8,static_cast<void*>(instance));
 clones[0].context=(u32)context;
 set(instance,8,static_cast<void*>(clones[0].bundle));
 set(instance,0x20,1.0f);set(instance,0x24,1.0f);set(instance,0x28,1.0f);
}
// Structural checks are independent of the native nine-role receipt.
static bool nameConflict;
static u32 __cdecl lookupRig(void* current,void* sk){
 if(current!=actor||sk!=skeleton||nameConflict)return 0;
 return (u32)ClassifyCrawlRig(sk);
}
static int verify(){
 setup();
 profile(6,32);
 CHECK(CurrentCrawlRig(actor,skeleton)==CrawlRig::Invalid);
 CrawlRigQuery=lookupRig;
 CHECK(CurrentCrawlRig(actor,skeleton)==CrawlRig::Standard);
 CHECK(CurrentCrawlRig(weapon,skeleton)==CrawlRig::Invalid);
 CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Standard);
 const short left[]={4,5,6},right[]={30,31,32};
 for(short l:left)for(short r:right){
  profile(l,r);
  CHECK(ClassifyCrawlRig(skeleton)==(l==6&&r==32?CrawlRig::Standard:CrawlRig::ShortWrist));
 }
 profile(4,30);
 for(u32 bone=0;bone<70;++bone){
  if(bone==7||bone==33)continue;
  parent(bone,123);
  CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Invalid);
  parent(bone,(short)RootParents[bone]);
 }
 parent(7,3);CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Invalid);parent(7,4);
 parent(33,7);CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Invalid);parent(33,30);
 defs[21][0]=20;CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Invalid);defs[21][0]=21;
 skeleton[0x14/4]=69;CHECK(ClassifyCrawlRig(skeleton)==CrawlRig::Invalid);skeleton[0x14/4]=70;

 PlanePre(actor);
 PlaneSlot* slot=PlaneFind(actor);
 CHECK(slot&&slot->pending&&PlaneTelemetry.staged==1&&ExtraRecoveryAttempts==0);
 CHECK(PlaneLifetimeTelemetry.fallbackFrames==1&&CrawlBlendTelemetry.lastMode==1);
 CHECK(near(palette[0],native[0])&&!near(palette[54],native[54]));
 CHECK(near(MM(palette[33],Inverse(palette[54])),MM(native[33],Inverse(native[54]))));
 CHECK(near(MM(palette[7],Inverse(palette[54])),MM(native[7],Inverse(native[54]))));
 CHECK(near(palette[69],native[69]));
 PlanePost(actor);
 CHECK(!slot->pending&&PlaneTelemetry.bindings==1);
 CHECK(Field<LM*>(renderer,0x174)==slot->display);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0);

 extrasReady=true;slot->gripValid=1;slot->gripPadding[0]=1;
 for(auto& finger:slot->fingerLocal)MI(finger);
 MI(slot->grip);
 PlaneFixtureTick+=16;
 PlanePre(actor);
 CHECK(slot->pending&&!slot->gripValid&&PlaneTelemetry.staged==2);
 CHECK(PlaneLifetimeTelemetry.fallbackFrames==2);
 CHECK(near(MM(palette[33],Inverse(palette[54])),MM(native[33],Inverse(native[54]))));
 PlanePost(actor);

 profile(6,32);
 slot->gripValid=1;slot->gripPadding[0]=1; CHECK(ScopedRig(actor,weapon,context)); // Seed existing stock calibration.
 PlaneFixtureTick+=16;
 PlanePre(actor);
 CHECK(slot->pending&&slot->gripValid&&PlaneLifetimeTelemetry.fallbackFrames==2);
 CHECK(PlanePartPointer(actor,renderer,2,palette+56)==slot->display+56);
 CHECK(!ScopedRig(actor,weapon,context));
 CHECK(!near(MM(palette[33],Inverse(palette[54])),MM(native[33],Inverse(native[54]))));
 PlanePost(actor);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0);

 u32 parts=0;
 CHECK(ScopedRig(actor,weapon,context,&parts)&&parts==2);
 profile(4,30);
 ammo[0]=0x8f5798;
 set(weapon,0x194,static_cast<void*>(ammo));
 PlanePre(actor);
 CHECK(!slot->pending&&PlaneTelemetry.scopeDenied==1);
 CHECK(Field<LM*>(renderer,0x174)==palette);
 CrawlMode=2;
 PlaneFixtureTick+=16;
 PlanePre(actor);
 CHECK(slot->pending&&CrawlBlendTelemetry.lastMode==2&&PlaneLifetimeTelemetry.fallbackFrames==2);
 PlanePost(actor);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0);

 parent(21,123);
 PlanePre(actor);
 CHECK(!slot->pending&&PlaneTelemetry.rigDenied==1);
 CHECK(Field<LM*>(renderer,0x174)==palette);
 parent(21,(short)RootParents[21]);
 // Identical topology with a negative semantic receipt: no replacement,
 // no new display, and any staged source must be returned unchanged.
 set(weapon,0x194,static_cast<void*>(nullptr));CrawlMode=1;profile(6,32);
 slot->gripValid=1;slot->gripPadding[0]=1;
 CHECK(ScopedRig(actor,weapon,context));
 nameConflict=true;
 CHECK(!ScopedRig(actor,weapon,context)&&DirectionTelemetry.lastScopeReason==6);
 PlanePre(actor);
 CHECK(!slot->pending&&Field<LM*>(renderer,0x174)==palette);
 CHECK(!slot->gripValid&&!slot->gripPadding[0]);
 nameConflict=false;profile(4,30);
 CHECK(!ScopedRig(actor,weapon,context)&&DirectionTelemetry.lastScopeReason==6);
 PlanePre(actor);CHECK(slot->pending);
 const u32 bindings=PlaneTelemetry.bindings;
 nameConflict=true;PlanePost(actor);
 CHECK(!slot->pending&&PlaneTelemetry.bindings==bindings);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0&&Field<LM*>(renderer,0x174)==palette);
 nameConflict=false;
 PlanePre(actor);CHECK(slot->pending);
 profile(6,32);PlanePost(actor);
 CHECK(!slot->pending&&PlaneTelemetry.bindings==bindings);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0);
 CrawlEnabled=0;
 PlanePre(actor);
 CHECK(!slot->pending&&PlaneTelemetry.off==1);
 CHECK(std::memcmp(palette,native,sizeof(palette))==0);
 return 0;
}

extern "C" void __stdcall Run(void*,void*,char*,int){
 const int line=verify();
 if(FILE* result=std::fopen("result.txt","w")){
  std::fprintf(result,"%d %u\n",line,checks);
  std::fclose(result);
 }
}
