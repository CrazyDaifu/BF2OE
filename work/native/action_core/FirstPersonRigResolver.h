#pragma once
// Extra capabilities for nonstandard local first-person rigs. The fixed-array
// writers still use RootSkeletonProfile. Only the input owner resolves names.
namespace SemanticRig {
enum : u32 { MaxBones=256, Missing=0xffff };
// Variable chains are read only by the arm envelope. Fixed writers still
// require the canonical names, slots and the audited fixed parent graph.
enum : u32 { MaxArm=8 };
struct Arm {u8 count,slot[MaxArm];};
struct Layout {
 u32 count,camera,root,mesh,revision;
 Arm arms[2];
};
struct Definition {
 void *owner,*skeleton,*pose,*bones;
 u32 serial,count;
 u32 links[MaxBones]; // shared name ID and signed parent, never a BAF track number
};
struct Cache {
 Definition def;
 Layout layout;
 FirstPersonRig::FixedShape fixed;
 u32 observedAt;
 bool retry;
};
static Cache cache={};
static volatile long busy=0;
static u32 sequence=0;
static bool lock(){return _InterlockedCompareExchange(&busy,1,0)==0;}
static void unlock(){_InterlockedExchange(&busy,0);}
static void clear(){if(lock()){cache.def.skeleton=nullptr;unlock();}}
enum class Match { Changed, BusyPose, NewPose, Ready };
static Match match(void* actor,void* sk,const Definition& d){
 if(!actor||!sk||sk!=d.skeleton||actor!=d.owner||field<u32>(actor,0x10)!=d.serial||
    field<void*>(actor,0x288)!=sk||field<u32>(sk,0x14)!=d.count||field<void*>(sk,8)!=d.bones)
  return Match::Changed;
 void* pose=field<void*>(sk,4);
 auto result=!pose||field<u32>(actor,0x2b8)?Match::BusyPose:pose!=d.pose?Match::NewPose:Match::Ready;
 for(u32 i=0;i<d.count;i++){
  if(field<u32>(d.bones,36*i)!=i||field<u32>(d.bones,36*i+4)!=d.links[i])return Match::Changed;
  if(result==Match::Ready&&(field<void*>(pose,72*i+64)||field<u8>(pose,72*i+68)!=255||field<u8>(pose,72*i+69)!=1))
   result=Match::BusyPose;
 }
 return result;
}
static bool same(void* actor,void* sk,const Definition& d){return match(actor,sk,d)==Match::Ready;}
static FirstPersonRig::FixedShape fixedFor(void* actor,void* sk){
 using FirstPersonRig::FixedShape;
 if(!lock())return FixedShape::Invalid;
 const auto shape=cache.fixed!=FixedShape::Invalid&&same(actor,sk,cache.def)?cache.fixed:FixedShape::Invalid;
 unlock();return shape;
}
static bool fixedAllowed(void* actor,void* sk,bool allowDirectHands=true){
 const auto shape=fixedFor(actor,sk);
 return shape==FirstPersonRig::FixedShape::Standard||
        (allowDirectHands&&shape==FirstPersonRig::FixedShape::ShortWrist);
}
// A resolved slot selects a channel through the asset map. Require the
// inverse mapping as well, so that a sparse track number cannot become a slot.
static bool supports(void* clip,const Layout& rig){
 if(!rig.revision)return true;
 if(!clip||!field<u8>(clip,0))return false;
 u32 count=field<u32>(clip,0x28),last=field<u32>(clip,0x34);
 auto* ids=field<unsigned short*>(clip,0x2c);
 auto* map=field<unsigned short*>(clip,0x30);
 if(!count||count>MaxBones||last>=MaxBones||!ids||!map)return false;
 const u32 slots[]={rig.camera,rig.root,rig.mesh};
 for(u32 i:slots)if(i>last||map[i]>=count||ids[map[i]]!=i)return false;
 return true;
}
static Layout standardLayout(){
 return {FirstPersonRig::Bones,0,1,FirstPersonRig::Equipment,0,{}};
}
static bool profile(void* actor,void* sk,Layout& out){
 if(!lock())return false;
 const bool ok=cache.layout.count&&same(actor,sk,cache.def);
 if(ok)out=cache.layout;
 unlock();return ok;
}
// B420 E387. The vector can move during resource loading. Do not borrow
// its string pointers or invoke the interning helper. Copy only inline
// labels from this process, using the existing kernel32 IAT on cold misses.
struct Table {u32 begin,end,limit;};
struct Entry {u32 proxy;char text[16];u32 size,capacity;};
static_assert(sizeof(Entry)==28,"B420 string");
struct Names {
 using Copy=int (__stdcall*)(void*,const void*,void*,u32,u32*);
 Copy copy;
 bool open(){
  using Mod=void* (__stdcall*)(const char*);
  using Proc=void* (__stdcall*)(void*,const char*);
  auto mod=*engine<Mod*>(0x87f148);auto proc=*engine<Proc*>(0x87f14c);
  void* dll=mod&&proc?mod("kernel32.dll"):nullptr;
  copy=dll?(Copy)proc(dll,"ReadProcessMemory"):nullptr;
  return copy!=nullptr;
 }
 bool read(const void* from,void* to,u32 n)const{
  u32 done=0;
  return copy((void*)-1,from,to,n,&done)&&done==n;
 }
 bool table(Table& t)const{
  return read(engine<void*>(0xa33ae8),&t,sizeof(t))&&t.begin&&t.end>t.begin&&t.end<=t.limit&&
   !(t.begin&3)&&(t.end-t.begin)%sizeof(Entry)==0&&(t.end-t.begin)/sizeof(Entry)<=32767;
 }
 // Adjacent IDs usually share a block. Never follow a heap-string pointer.
 struct Block {u32 base,count;Entry values[16];};
 bool entry(const Table& t,u32 id,Block& block,Entry& e)const{
  if(id>=(t.end-t.begin)/sizeof(Entry))return false;
  if(id-block.base>=block.count){
   block.base=id&~15u;block.count=(t.end-t.begin)/sizeof(Entry)-block.base;
   if(block.count>16)block.count=16;
   if(!read((void*)(t.begin+block.base*sizeof(Entry)),block.values,block.count*sizeof(Entry)))return false;
  }
  e=block.values[id-block.base];
  return e.size&&e.size<=255&&
         e.capacity>=e.size&&(e.capacity>=16||(e.capacity==15&&!e.text[e.size]));
 }
};
static bool label(const Entry& e,const char* s){
 if(e.capacity>=16)return false;
 for(u32 i=0;i<e.size;i++){
  char c=e.text[i];if(c>='A'&&c<='Z')c+='a'-'A';
  if(!s[i]||c!=s[i])return false;
 }
 return !s[e.size];
}
// Inline names only. Match whole anatomical tokens, never substrings or
// numeric suffixes (mesh10 is not mesh1). Aliases cannot enable fixed writes.
static const char* const keys[]={"camerabone","torus","mesh1","l_collar","l_arm","l_wrist","r_collar","r_arm","r_wrist"};
static int role(const Entry& e){
 if(e.capacity>=16||e.size<4)return -1;
 for(int k=0;k<9;k++)if(label(e,keys[k]))return k;
 Entry key={};key.capacity=15;
 u32 boundary=0;
 for(u32 i=0;i<e.size;i++){
  char c=e.text[i];
  if(c=='_'||c=='-'||c=='.'||c==' '){
   if(!i||i+1==e.size||boundary)return -1;
   boundary=i;continue;
  }
  key.text[key.size++]=c;
 }
 if(boundary==6&&label(key,"camerabone"))return 0;
 if(boundary==4&&label(key,"mesh1"))return 2;
 static const char* const shortNames[]={"lcollar","larm","lwrist","rcollar","rarm","rwrist"};
 static const char* const fullNames[]={"leftcollar","leftarm","leftwrist","rightcollar","rightarm","rightwrist"};
 for(int i=0;i<6;i++){
  if((!boundary||boundary==1)&&label(key,shortNames[i]))return i+3;
  if((!boundary||boundary==(i<3?4u:5u))&&label(key,fullNames[i]))return i+3;
 }
 return -1;
}
static Arm arm(const Definition& d,u32 root,u32 collar,u32 upper,u32 wrist){
 Arm a={};
 if(collar==Missing||upper==Missing||wrist==Missing)return a;
 u32 p=wrist;
 while(p!=root&&p<d.count&&a.count<MaxArm){
  a.slot[a.count++]=(u8)p;p=d.links[p]>>16;
 }
 if(p!=root||a.count<4||a.slot[a.count-1]!=collar||a.slot[a.count-2]!=upper)return {};
 for(u32 i=0;i<a.count/2u;i++){
  u8 tmp=a.slot[i];a.slot[i]=a.slot[a.count-1-i];a.slot[a.count-1-i]=tmp;
 }
 return a;
}
static bool resolve(const Definition& d,const Names& names,Layout& out,bool& fixedNames){
 const u32 fixed[]={0,1,54,2,3,7,28,29,33};
 u32 roles[9];for(auto& x:roles)x=Missing;
 bool ambiguous[2]={};
 Table t,end;if(!names.table(t))return false;
 Names::Block block={};
 u32 roots=0;
 // The shared table uses nonnegative signed shorts. A 512-entry set
 // stays at most half full even at the asset sampler's 256-slot ceiling.
 unsigned short seen[512]={};
 for(u32 i=0;i<d.count;i++){
  u32 id=d.links[i]&65535,parent=d.links[i]>>16;
  if(parent==Missing)++roots;else if(parent>=i)return false;
  if(id>=32767)return false;
  u32 bucket=(id*2654435761u)>>23;
  while(seen[bucket]){
   if(seen[bucket]==id+1)return false;
   bucket=(bucket+1)&511;
  }
  seen[bucket]=(unsigned short)(id+1);
  Entry e;if(!names.entry(t,id,block,e))return false;
  const int k=role(e);
  if(k>=0){
   if(roles[k]!=Missing){
    if(k<3)return false;
    ambiguous[(k-3)/3]=true;
   }
   roles[k]=i;
  }
 }
 if(roots!=2||roles[0]==Missing||roles[1]==Missing||roles[2]==Missing||
    d.links[roles[0]]>>16!=Missing||d.links[roles[1]]>>16!=Missing||d.links[roles[2]]>>16!=roles[1])return false;
 // Recheck each resolved role. Fixed-slot writers require all nine roles.
 fixedNames=!ambiguous[0]&&!ambiguous[1];
 for(u32 k=0;k<9;k++){
  fixedNames=fixedNames&&roles[k]==fixed[k];
  if(roles[k]==Missing)continue;
  Entry e;block.count=0;
  if(!names.entry(t,d.links[roles[k]]&65535,block,e)||role(e)!=(int)k)return false;
  if(!label(e,keys[k]))fixedNames=false;
 }
 if(!names.table(end)||t.begin!=end.begin||t.end!=end.end||t.limit!=end.limit)return false;
 out={d.count,roles[0],roles[1],roles[2],0,{}};
 for(u32 i=0;i<2;i++)if(!ambiguous[i])out.arms[i]=arm(d,out.root,roles[3+3*i],roles[4+3*i],roles[5+3*i]);
 return true;
}
// Observe a new identity on its first input. Retry failed name lookups at a
// bounded rate, without granting fixed access in the meantime.
static bool observe(void* actor,void* sk,Layout& out,u32 now=0){
 if(!actor||!sk){clear();return false;}
 // A contended read is not an identity change. Never discard a live
 // revision just because a display callback is checking the same owner.
 if(!lock())return false;
 const auto state=match(actor,sk,cache.def);
 if(state==Match::Changed)cache.def.skeleton=nullptr;
 if(state==Match::BusyPose){unlock();return false;}
 if(state==Match::Ready&&(!cache.retry||now-cache.observedAt<250u)){
  out=cache.layout;unlock();return out.count!=0;
 }
 unlock();
 const u32 n=field<u32>(sk,0x14);
 if(n<3||n>MaxBones||!field<void*>(sk,4)||!field<void*>(sk,8))return false;
 Definition d={};d.owner=actor;d.skeleton=sk;d.serial=field<u32>(actor,0x10);d.count=n;
 d.pose=field<void*>(sk,4);d.bones=field<void*>(sk,8);
 for(u32 i=0;i<n;i++)d.links[i]=field<u32>(d.bones,36*i+4);
 if(!same(actor,sk,d))return false;
 Names names;bool fixedNames=false;
 Layout found={};
 const bool resolved=names.open()&&resolve(d,names,found,fixedNames);
 using FirstPersonRig::FixedShape;
 const FixedShape fixed=resolved&&fixedNames?FirstPersonRig::fixedShape(sk):FixedShape::Invalid;
 if(!lock())return false;
 if(!same(actor,sk,d)){unlock();return false;}
 if(fixed!=FixedShape::Invalid)found=standardLayout();
 else if(resolved&&sequence!=0xffffffffu)found.revision=++sequence;
 else found={};
 cache={d,found,fixed,now,!resolved};
 out=found;unlock();return out.count!=0;
}
}
