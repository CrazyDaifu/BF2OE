#include "../src/communication_list_policy.hpp"
#include "../src/group_edge_runtime.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
using namespace hudanchor;
struct Memory {
 uint32_t exe=0x400000,node=0x10000,manager=0x20000,controller=0x30000,model=0x40000;
 std::map<uint32_t,uint32_t> words;unsigned reads=0;
 explicit Memory(uint32_t image=0x400000):exe(image){
  words[node]=exe+0x538418;words[exe+0x538418+0x54]=exe+0x42bc60;words[exe+0x538418+0x68]=exe+0x3c5c80;
  words[exe+0x610890]=manager;words[manager]=exe+0x526130;words[manager+0x144]=controller;
  words[controller]=exe+0x5339d8;words[controller+0x78]=model;words[model]=exe+0x536880;
  words[node+0x14]=model;words[model+0x10]=node;
  // Native borders are enabled but transparent. Model bytes22/23 retain wrap
  // flags; only byte21 disables the scrollbar. Do not over-read their meaning.
  // R12 session34820's actual rejected field is node+F8=1.0. Earlier gates
  // passed in that log; remaining style defaults here come from exact native
  // construction/CON, not an invented readback of the rest of its live object.
  words[node+0x94]=0x100;words[model+0x20]=0x01010000;words[node+0xf8]=0x3f800000;words[node+0x24]=0x40800000;
  for(uint32_t p=0x48;p<=0x54;p+=4)words[node+p]=0;
  // Exact 796710 builder colors: red RGB/alpha0 background and yellow
  // RGB/alpha0 border. These are not a synthetic all-zero style fixture.
  for(uint32_t p=0xa8;p<=0xc4;p+=4)words[node+p]=(p==0xa8||p==0xb8||p==0xbc)?0x3f800000:0;
 }
 bool operator()(uint32_t address,uint32_t& value){++reads;auto it=words.find(address);if(it==words.end())return false;value=it->second;return true;}
 bool admitted(){const auto original=words;const bool yes=communicationList(node,exe,*this);assert(words==original);return yes;}
};
static unsigned scenarios=0;
static void changed(uint32_t address,uint32_t value){Memory m;m.words[address]=value;assert(!m.admitted());++scenarios;}
static void near(float a,float b){assert(std::fabs(a-b)<.00001f);}
static void identity(){
 Memory normal;assert(normal.admitted());++scenarios;
 Memory relocated(0x12000000);assert(relocated.admitted());++scenarios;
 Memory negativeZero;negativeZero.words[negativeZero.node+0xf8]=0x80000000;assert(negativeZero.admitted());++scenarios;
 Memory otherFlags;otherFlags.words[otherFlags.model+0x20]=0x01010001;assert(otherFlags.admitted());++scenarios;
 const auto node=normal.node,manager=normal.manager,controller=normal.controller,model=normal.model,exe=normal.exe;
 // Actual menu List uses the same node class. Data-model identity, rather than
 // the zero last CON parameter or a node name, keeps it outside this policy.
 changed(node,exe+0x5360c0);changed(exe+0x538418+0x54,exe+0x42c240);changed(exe+0x538418+0x68,exe+0x3d39b0);
 changed(exe+0x610890,0);changed(manager,exe+0x526134);changed(manager+0x144,0);changed(controller,exe+0x5339dc);
 changed(controller+0x78,0);changed(model,exe+0x536884);changed(node+0x14,0x50000);changed(model+0x10,node+4);
 changed(node+0x94,0x101);changed(model+0x20,0x01010100);changed(node+0xf8,0x7fc00000);
 changed(node+0xf8,0x7f800000);changed(node+0xf8,0xff800000);
 for(uint32_t p=0x48;p<=0x54;p+=4)changed(node+p,0x12345678);
 changed(node+0xb4,0x3f800000);changed(node+0xc4,0x3f800000);
 for(uint32_t p=0xa8;p<=0xc4;p+=4)changed(node+p,0x7fc00000);
 Memory tint;tint.words[node+0xa8]=0x3f000000;tint.words[node+0xc4]=0x80000000;assert(tint.admitted());++scenarios;
 // Every required read may fail independently. No partial identity authorizes
 // movement, and the policy never invokes or updates any engine object.
 for(const auto& item:normal.words){if(item.first==node+0x24)continue;Memory missing;missing.words.erase(item.first);assert(!missing.admitted());++scenarios;}
 changed(exe+0x610890,UINT32_MAX-0x144);changed(manager+0x144,UINT32_MAX-0x78);changed(controller+0x78,UINT32_MAX-0x20);
 Memory badNode;badNode.node=UINT32_MAX-0xf8;assert(!badNode.admitted()&&!badNode.reads);++scenarios;
 Memory badExe;badExe.exe=UINT32_MAX-0x610890;assert(!badExe.admitted()&&!badExe.reads);++scenarios;
}
static void sharedConsumers(){
 Memory m;const uint32_t second=0x80000;
 // Replay the two native setter operations for two Lists bound by the same
 // Data3 getter: List+14=model; then model+10=List. Native has no eviction or
 // change to the first List in 7CDD60/7CDD70.
 for(uint32_t p=0;p<=0xf8;p+=4){const auto it=m.words.find(m.node+p);if(it!=m.words.end())m.words[second+p]=it->second;}
 m.words[second+0x14]=m.model;m.words[m.model+0x10]=second;
 assert(m.words[m.node+0x14]==m.model&&m.words[second+0x14]==m.model);
 // The native drawing contract alone is insufficient to relax the layout
 // policy: +F8=0 does not remove its default four-unit mouse strip. Preserve
 // R11's rejection of a displaced/unknown consumer and report its exact gate.
 CommunicationEvidence why;assert(!communicationList(m.node,m.exe,m,&why)&&communicationList(second,m.exe,m));
 assert(why.reason==CommunicationFailure::Consumer&&why.observed==second&&why.expected==m.node);++scenarios;
 m.words.erase(m.model+0x10);assert(!m.admitted()&&!communicationList(second,m.exe,m));++scenarios;
 m.words[m.model+0x10]=second;m.words[second+0x14]=0x90000;assert(!m.admitted()&&!communicationList(second,m.exe,m));++scenarios;
}
static void failures(){
 Memory m;CommunicationEvidence why;
 assert(communicationList(m.node,m.exe,m,&why)&&why.reason==CommunicationFailure::None);++scenarios;
 struct Case {uint32_t address,value,expected;CommunicationFailure reason;};
 const Case cases[]={
  {m.node,m.exe+0x538419,m.exe+0x538418,CommunicationFailure::NodeType},
  {m.exe+0x538418+0x54,m.exe+0x42bc64,m.exe+0x42bc60,CommunicationFailure::Draw},
  {m.exe+0x538418+0x68,0,m.exe+0x3c5c80,CommunicationFailure::Callback},
  {m.exe+0x610890,0,0,CommunicationFailure::Manager},
  {m.manager,m.exe+0x526134,m.exe+0x526130,CommunicationFailure::ManagerType},
  {m.manager+0x144,0,0,CommunicationFailure::Controller},
  {m.controller,m.exe+0x5339dc,m.exe+0x5339d8,CommunicationFailure::ControllerType},
  {m.controller+0x78,0,0,CommunicationFailure::Model},
  {m.model,m.exe+0x536884,m.exe+0x536880,CommunicationFailure::ModelType},
  {m.node+0x14,0x50000,m.model,CommunicationFailure::Binding},
  {m.model+0x10,m.node+4,m.node,CommunicationFailure::Consumer},
  {m.node+0x94,0x101,0,CommunicationFailure::Selection},
  {m.model+0x20,0x01010100,0,CommunicationFailure::Scrollbar},
  {m.node+0xf8,0x7fc00000,0,CommunicationFailure::ScrollOffset},
  {m.node+0x48,0x12345678,0,CommunicationFailure::EventCallback},
  {m.node+0xa8,0x7fc00000,0,CommunicationFailure::Color},
  {m.node+0xb4,0x3f800000,0,CommunicationFailure::BackgroundAlpha},
  {m.node+0xc4,0x3f800000,0,CommunicationFailure::BorderAlpha}
 };
 for(const auto& c:cases){Memory bad;bad.words[c.address]=c.value;assert(!communicationList(bad.node,bad.exe,bad,&why));
  assert(why.reason==c.reason&&why.address==c.address&&why.observed==c.value&&why.expected==c.expected&&why.readable);++scenarios;
  Memory missing;missing.words.erase(c.address);assert(!communicationList(missing.node,missing.exe,missing,&why));
  const auto readFailure=(c.reason==CommunicationFailure::BackgroundAlpha||c.reason==CommunicationFailure::BorderAlpha)?CommunicationFailure::Color:c.reason;
  assert(why.reason==readFailure&&why.address==c.address&&!why.readable);++scenarios;
 }
 m.words[m.node+0x94]=1;m.words[m.node+0x48]=1;assert(!communicationList(m.node,m.exe,m,&why));
 assert(why.reason==CommunicationFailure::Selection&&why.address==m.node+0x94);++scenarios;
}
static void nativeOffsetCoordinates(){
 // Exact native contracts: List callback's backdrop/clip use parent XYWH;
 // 7C7A0C..7C7A1C uses X+W-(List+24+F8), W=List+24 for the scrollbar draw;
 // 7C41B3..7C4216 uses that left edge and X+W-F8 for the mouse strip. This
 // checks translation of the existing formulas, not execution of native input.
 struct Coordinates {float backdropLeft,backdropRight,clipLeft,clipRight,drawLeft,drawRight,hitLeft,hitRight;};
 const auto coordinates=[](float x,float w,float strip,float offset){
  return Coordinates{x-.5f,x+w-.5f,x,x+w,x+w-(strip+offset),x+w-offset,x+w-(strip+offset),x+w-offset};
 };
 const float parent[5]={-400,-300,800,600,1};
 for(float offset:{0.f,1.f,-1.f,.5f,8.f,-16.f}){
  Memory m;uint32_t bits=0;std::memcpy(&bits,&offset,4);m.words[m.node+0xf8]=bits;
  const auto original=m.words;assert(m.admitted()&&m.words==original);++scenarios;
  const auto result=chooseCommunicationOrigin(-400,-295,505,600,1600,900);assert(result.side==-1);
  const float shift=result.ndcOffset*1600*300/900;near(shift,-400.f/3);
  const auto a=coordinates(parent[0],505,4,offset),b=coordinates(parent[0]+shift,505,4,offset);
  const float aa[]={a.backdropLeft,a.backdropRight,a.clipLeft,a.clipRight,a.drawLeft,a.drawRight,a.hitLeft,a.hitRight};
  const float bb[]={b.backdropLeft,b.backdropRight,b.clipLeft,b.clipRight,b.drawLeft,b.drawRight,b.hitLeft,b.hitRight};
  for(unsigned i=0;i<8;++i)assert(std::fabs((bb[i]-aa[i])-shift)<.0001f);
  near(a.drawRight-a.drawLeft,4);near(a.hitRight-a.hitLeft,4);
  near(b.drawRight-b.drawLeft,4);near(b.hitRight-b.hitLeft,4);
  assert(m.words[m.node+0x24]==0x40800000&&m.words[m.node+0xf8]==bits);++scenarios;
 }
 // Both signs and large finite offsets remain author-owned values. The policy
 // validates their type; it neither normalizes them nor writes them to zero.
 for(float offset:{std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()}){
  Memory m;uint32_t bits=0;std::memcpy(&bits,&offset,4);m.words[m.node+0xf8]=bits;assert(m.admitted()&&m.words[m.node+0xf8]==bits);++scenarios;
 }
}
static void origin(){
 const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity(),max=std::numeric_limits<float>::max();
 for(float x:{-400.f,-390.f,-360.f}){
  assert(communicationOriginSide(x,-295,505,600)==-1);auto result=chooseCommunicationOrigin(x,-295,505,600,1600,900);
  assert(result.side==-1&&result.reason==Reason::Edge);near(result.ndcOffset,-.25f);++scenarios;
 }
 // A 505x600 flow capacity crosses the center and is too large for ordinary
 // compact placement. Preserve the real bounds; never synthesize a small box.
 Group capacity;capacity.add(-400,-295);capacity.add(105,-295);capacity.add(105,305);capacity.add(-400,305);capacity.finish(true,true);
 const auto bounds=capacity.bounds;assert(!choose(capacity,1600,900).side);assert(chooseCommunicationOrigin(-400,-295,505,600,1600,900).side==-1);
 assert(capacity.bounds.left==bounds.left&&capacity.bounds.right==bounds.right&&capacity.bounds.top==bounds.top&&capacity.bounds.bottom==bounds.bottom);++scenarios;
 for(float x:{-535.f,-400.01f,-359.99f,-200.f,0.f,100.f,300.f,400.f,401.f}){
  assert(!communicationOriginSide(x,-295,505,600)&&!chooseCommunicationOrigin(x,-295,505,600,1600,900).side);++scenarios;
 }
 assert(chooseCommunicationOrigin(-535,-295,505,600,1600,900).reason==Reason::ManualOrOverscan);++scenarios;
 const float bad[][4]={{nan,0,505,600},{-400,nan,505,600},{-400,0,nan,600},{-400,0,505,nan},{-400,0,0,600},
  {-400,0,-1,600},{-400,0,505,0},{-400,0,505,-1},{-400,0,inf,600},{-400,max,505,max}};
 for(const auto& r:bad){assert(!communicationOriginSide(r[0],r[1],r[2],r[3]));assert(chooseCommunicationOrigin(r[0],r[1],r[2],r[3],1600,900).reason==Reason::Invalid);++scenarios;}
 for(const auto& viewport:{std::pair<float,float>{0.f,900.f},{1600.f,0.f},{nan,900.f},{1600.f,inf},{65537.f,900.f}}){
  assert(chooseCommunicationOrigin(-400,-295,505,600,viewport.first,viewport.second).reason==Reason::Invalid);++scenarios;
 }
 assert(!chooseCommunicationOrigin(-400,-295,505,600,800,600).side);++scenarios;
 assert(!chooseCommunicationOrigin(-400,-295,505,600,800,800).side);++scenarios;
 auto ultra=chooseCommunicationOrigin(-400,-295,505,600,2560,1080);assert(ultra.side==-1);near(ultra.ndcOffset,-.4375f);++scenarios;
}
static void flowOwner(){
 Memory m;const uint32_t split=0x50000,wrapper=0x60000,inner=0x70000;
 const auto splitV=m.exe+0x5377d0,transformV=m.exe+0x535ec8;
 m.words[splitV+0x54]=m.exe+0x4358f0;m.words[transformV+0x54]=m.exe+0x42d340;m.words[transformV+0x68]=m.exe+0xd2ab0;
 m.words[split]=splitV;m.words[split+4]=0xdeadbeef;m.words[split+8]=wrapper;
 m.words[wrapper]=transformV;m.words[wrapper+4]=0;m.words[wrapper+8]=inner;
 m.words[inner]=splitV;m.words[inner+4]=0;m.words[inner+8]=m.node;m.words[m.node+4]=0;
 const auto value=[&](uint32_t p,float f){uint32_t word=0;std::memcpy(&word,&f,4);m.words[p]=word;};
 value(wrapper+12,0);value(wrapper+16,5);value(wrapper+20,505);value(wrapper+24,600);
 const float parent[5]={-400,-300,800,600,1};
 const auto branch=inspectLayout(split,m.exe,parent,m);
 assert(branch.valid&&!branch.fullCanvas&&branch.leaves==1&&branch.flowLeaves==1&&branch.flowSide==-1);
 near(branch.group.bounds.left,-400);near(branch.group.bounds.right,105);near(branch.group.bounds.bottom,305);
 assert(!choose(branch.group,1600,900).side);++scenarios;
 Runtime r;r.width=1600;r.height=900;r.enter(1,100,{},parent,true);
 r.enter(split,200,branch,parent,false);assert(r.top()->owner);near(r.top()->ownShift,-400.f/3);near(r.top()->adjusted[0],-400-400.f/3);
 assert(r.armRestore(0x80000,0x90000,Runtime::RestoreMode::ArgumentPointer));
 float shifted[5];std::memcpy(shifted,r.top()->adjusted,20);
 const auto child=inspectLayout(wrapper,m.exe,shifted,m);assert(child.valid&&child.flowLeaves==1&&!child.flowSide);
 r.enter(wrapper,300,child,shifted,false,Runtime::FrameKind::Transform);
 assert(r.top()->owner&&!r.top()->ownShift&&r.hasBorrowedParent());near(r.top()->shift,-400.f/3);
 const float local[5]={shifted[0],-295,505,600,1};r.enter(inner,400,inspectLayout(inner,m.exe,local,m),local,false);
 assert(r.top()->owner&&!r.top()->ownShift);near(r.top()->shift,-400.f/3);++scenarios;
 r.leave(inner,400);r.leave(wrapper,300,Runtime::FrameKind::Transform);assert(r.top()->savedWord==0x90000&&r.top()->argument==0x80000);
 r.restored();r.leave(split,200);assert(!r.hasBorrowedParent()&&!r.top()->owner&&!r.shift);r.leave(1,100);assert(!r.depth);++scenarios;
 // The inset and manual/center/right placements keep their genuine WH and do
 // not gain the stream's left-origin permission just by sharing its model.
 for(float x:{-135.f,41.f,200.f,500.f}){value(wrapper+12,x);const auto placed=inspectLayout(split,m.exe,parent,m);
  assert(placed.valid&&placed.flowLeaves==1&&!placed.flowSide);Runtime p;p.width=1600;p.height=900;p.enter(1,100,{},parent,true);
  p.enter(split,200,placed,parent,false);assert(!p.top()->owner&&!p.top()->ownShift);++scenarios;
 }
  value(wrapper+12,0);
 const uint32_t other=0xa0000,otherLeaf=0xa0100,textV=m.exe+0x5360c0;
 m.words[wrapper+4]=other;m.words[other]=transformV;m.words[other+4]=0;m.words[other+8]=otherLeaf;
 value(other+12,380);value(other+16,50);value(other+20,40);value(other+24,16);
 m.words[otherLeaf]=textV;m.words[otherLeaf+4]=0;m.words[textV+0x54]=m.exe+0x42bc60;m.words[textV+0x68]=m.exe+0x3d39b0;
 const auto mixed=inspectLayout(split,m.exe,parent,m);assert(mixed.valid&&mixed.leaves==2&&mixed.flowLeaves==1);
 Runtime separate;separate.width=1600;separate.height=900;separate.enter(1,100,{},parent,true);separate.enter(split,200,mixed,parent,false);
 assert(!separate.top()->owner&&!separate.top()->sidePermissions);++scenarios;
 const auto flowChild=inspectLayout(wrapper,m.exe,parent,m);assert(flowChild.valid&&flowChild.leaves==1&&flowChild.flowLeaves==1);
 separate.enter(wrapper,300,flowChild,parent,false,Runtime::FrameKind::Transform);assert(separate.top()->owner);near(separate.top()->ownShift,-400.f/3);++scenarios;
 m.words[textV+0x68]=m.exe+0x399999;const auto unknown=inspectLayout(split,m.exe,parent,m);assert(!unknown.valid);
 Runtime blocked;blocked.width=1600;blocked.height=900;blocked.enter(1,100,{},parent,true);blocked.enter(split,200,unknown,parent,false);
 blocked.enter(wrapper,300,flowChild,parent,false,Runtime::FrameKind::Transform);assert(blocked.top()->blocked&&!blocked.top()->owner);++scenarios;
 m.words[wrapper+4]=0;m.words[m.node+0x48]=0x12345678;const auto rejected=inspectLayout(split,m.exe,parent,m);
 assert(!rejected.valid&&rejected.evidence.reason==TopologyFailure::Callback);
 assert(rejected.evidence.node==m.node&&rejected.evidence.communication.reason==CommunicationFailure::EventCallback&&
  rejected.evidence.communication.address==m.node+0x48&&rejected.evidence.communication.observed==0x12345678&&rejected.evidence.communication.readable);++scenarios;
}
int main(){identity();sharedConsumers();failures();nativeOffsetCoordinates();origin();flowOwner();std::printf("PASS communication List production policy: %u identity/origin scenarios; no engine writes; original wrap bounds retained\n",scenarios);}



