// Exact R35 Runtime/centeredRows source; namespace only renamed.
namespace legacy_hudanchor { using namespace hudanchor;

template<class Matrix> bool centeredRows(const Matrix& rows,unsigned width,unsigned height)noexcept {
 Bf2oeHudLayout::Canvas canvas;
 if(!Bf2oeHudLayout::ViewportCanvas(width,height,0,0,canvas))return false;
 const float x=float(Bf2oeHudLayout::CenteredNdcScaleX(canvas));
 return std::fabs(rows[0][0]-x)<1.e-7f&&rows[0][1]==0&&rows[0][2]==0&&std::fabs(rows[0][3])<=2.f/width&&
  rows[1][0]==0&&std::fabs(rows[1][1]+1.f/300.f)<1.e-7f&&rows[1][2]==0&&std::fabs(rows[1][3])<=2.f/height&&
  rows[3][0]==0&&rows[3][1]==0&&rows[3][2]==0&&rows[3][3]==1;
}
struct Runtime {
 enum { Capacity=64 };
 enum class FrameKind : uint32_t { Split, Transform, Map };
 enum class ContainerBoundary : uint32_t { None, ObservedCanvas, CanonicalHud=ObservedCanvas };
 enum class RestoreMode : uint32_t { None, ArgumentPointer, ComposedX };
 enum SidePermission : uint32_t { AllowLeft=1, AllowRight=2 };
 struct Record {uint32_t node=0;uint64_t signature=0;Group group{};uint32_t drawn=0;unsigned stable=0,parentStable=0;float parent[5]{};} records[32]{};
 struct Frame {
  uint32_t node=0,frame=0;FrameKind kind=FrameKind::Split;RestoreMode restoreMode=RestoreMode::None;
  TopologyFailure barrierReason=TopologyFailure::None;
  bool inGame=false,domain=false,owner=false,blocked=false,viewportOwner=false;float ownShift=0,shift=0;uint32_t sidePermissions=0;
  bool passiveAllowed=true,weaponGui=false;int areaSide=0;uint32_t weaponGuiSelector=0;
  hudlayoutplan::Placement placement{};
  uint32_t sourceParent=0;
  uint32_t savedParent=0,savedWord=0,argument=0;float adjusted[5]{};Record observed{};TreeLayout layout{};
 } frames[Capacity]{};unsigned depth=0;
 // Mirrors retained for existing capture and draw diagnostics. Only Frame owns
 // borrowed parent storage; restore its argument before the native sibling tail.
 Record current{};bool active=false,broken=false;float shift=0;uint32_t savedParent=0,argument=0;float adjusted[5]{};
 uint64_t batchGeneration=0;uint32_t batchQuad=0,batchCount=0,batchGroup=0;bool batchMixed=false;
 float width=0,height=0;uint64_t shiftedGroups=0,closedGroups=0,candidateGroups=0,stableGroups=0;TopologyEvidence topologyEvidence{};
 bool viewportScoped=false;hudlayoutplan::Viewport viewport{};
 template<class Sample> bool selectViewport(bool canonicalDomain,Sample&& sample)noexcept {
  if(viewportScoped)return viewport.valid;
  if(!canonicalDomain)return false;
  float w=0,h=0;const bool read=sample(w,h);
  const auto next=read?hudlayoutplan::Viewport::make(w,h):hudlayoutplan::Viewport{};
  width=next.valid?w:0;height=next.valid?h:0;return next.valid;
 }
 Frame* top()noexcept{return depth?frames+depth-1:nullptr;}
 const Frame* top()const noexcept{return depth?frames+depth-1:nullptr;}
 const Frame* companionDomain(uint32_t mapNode,uint32_t& branch)const noexcept {
  branch=0;if(!mapNode||broken)return nullptr;
  for(unsigned i=depth;i>0;--i){const Frame& f=frames[i-1];
   if(!f.inGame||f.owner||f.argument)return nullptr;
   if(f.domain){if(f.blocked)return nullptr;branch=i<depth?frames[i].node:mapNode;return &f;}
   // The typed current Map may cross its ordinary-reader Map barrier only.
   // No other unsafe branch may borrow a companion from an outer domain.
   if(f.blocked&&f.barrierReason!=TopologyFailure::Map)return nullptr;
  }
  return nullptr;
 }
 bool hasBorrowedParent()const noexcept {for(unsigned i=0;i<depth;++i)if(frames[i].argument)return true;return false;}
 void refresh()noexcept {const Frame* f=top();active=f&&f->inGame;shift=f?f->shift:0;argument=savedParent=0;
  for(unsigned i=depth;i>0;--i)if(frames[i-1].argument){argument=frames[i-1].argument;savedParent=frames[i-1].restoreMode==RestoreMode::None?frames[i-1].savedParent:frames[i-1].savedWord;break;}
  if(f)std::memcpy(adjusted,f->adjusted,20);
 }
 bool captureReady(uint32_t node,const float* parent)const noexcept {
  if(!parent)return false;for(const auto& r:records)if(r.node==node&&r.group.vertices>6&&r.parentStable>=2&&!std::memcmp(r.parent,parent,20))return true;return false;
 }
 void enter(uint32_t node,uint32_t frame,const TreeLayout& layout,const float* parent,ContainerBoundary boundary,FrameKind kind=FrameKind::Split,int mapSide=0,
            int areaSide=0,bool passiveAllowed=true,int companionSide=0,uint32_t weaponGuiSelector=0,float companionOffset=0)noexcept {
  if(broken)return;if(depth==Capacity){broken=true;reject();return;}
  const Frame* ancestor=top();
  // Outer canvas authority comes from the current native hook/scene contract.
  // Inside it, only a proven heterogeneous Split partitions into fresh child
  // decisions. A complete passive group retains its single placement owner.
  const bool outerCanvas=boundary==ContainerBoundary::ObservedCanvas&&kind==FrameKind::Split;
  const bool partition=kind==FrameKind::Split&&layout.partitionable&&ancestor&&ancestor->inGame&&
    !ancestor->owner&&!ancestor->blocked;
  const bool scopeRoot=outerCanvas||partition;
  Frame& f=frames[depth++];f=Frame{};f.node=node;f.frame=frame;f.kind=kind;f.layout=layout;
  f.domain=scopeRoot;f.inGame=scopeRoot||(ancestor&&ancestor->inGame);f.owner=ancestor&&ancestor->owner;f.shift=ancestor?ancestor->shift:0;
  f.passiveAllowed=ancestor&&ancestor->inGame?ancestor->passiveAllowed:passiveAllowed;
  f.weaponGuiSelector=ancestor&&ancestor->inGame?ancestor->weaponGuiSelector:f.inGame?weaponGuiSelector:0;
  f.weaponGui=f.inGame&&f.weaponGuiSelector&&((ancestor&&ancestor->weaponGui)||(layout.valid&&layout.weaponGui));
  // Kept in the call signature for native integration compatibility. Area
  // names no longer grant side authority; the live corner canvas does.
  (void)areaSide;f.areaSide=scopeRoot?cornerCanvasSide(parent):ancestor?ancestor->areaSide:0;
  // A native corner carrier can be nested below the observed full canvas.
  // Its current parent still supplies geometry without opening another domain
  // or crossing an existing owner/barrier. The fresh tree root certifies Split.
  if(!scopeRoot&&kind==FrameKind::Split&&layout.valid&&layout.nativeSplit&&f.passiveAllowed&&
     !(ancestor&&(ancestor->owner||ancestor->blocked))){
   const int corner=cornerCanvasSide(parent);if(corner)f.areaSide=corner;
  }
  if(scopeRoot&&!viewportScoped){viewport=hudlayoutplan::Viewport::make(width,height);viewportScoped=true;f.viewportOwner=true;}
  f.blocked=ancestor&&ancestor->blocked;f.barrierReason=ancestor?ancestor->barrierReason:TopologyFailure::None;
  f.sidePermissions=ancestor?ancestor->sidePermissions:0;f.observed.node=node;f.observed.signature=layout.signature;
  if(parent){std::memcpy(f.adjusted,parent,20);std::memcpy(f.observed.parent,parent,20);}else f.observed.group.fault=true;
  auto block=[&](TopologyFailure reason){if(!f.blocked||(f.barrierReason==TopologyFailure::Map&&reason!=TopologyFailure::Map)||
    (f.barrierReason==TopologyFailure::None&&reason!=TopologyFailure::None)){f.blocked=true;f.barrierReason=reason;}};
  if(f.inGame&&!f.passiveAllowed)block(TopologyFailure::InteractionScene);
  // A structural boundary never bypasses disabled/screen/parent failures.
  if(scopeRoot){
   if(!parent)block(TopologyFailure::Parent);
   if(layout.evidence.reason==TopologyFailure::Disabled||layout.evidence.reason==TopologyFailure::Screen||layout.evidence.reason==TopologyFailure::Parent)block(layout.evidence.reason);
  }
  // A mixed native Split holds independently dispatched Map, communication or
  // passive branches. Partition by actual topology instead of container names;
  // one unsupported sibling cannot poison the other native child branches.
  // An inherited unsafe barrier still applies across an observed boundary.
  // Each immediate branch gets an independent decision. Every unsafe branch is a
  // barrier: never peel passive labels out of an interactive or unknown group.
  if(!scopeRoot&&f.inGame){
   if(!parent)block(TopologyFailure::Parent);
   if(kind==FrameKind::Map){
    if(layout.evidence.reason!=TopologyFailure::None&&layout.evidence.reason!=TopologyFailure::Map)block(layout.evidence.reason);
    // The typed Map caller supplies a freshly proven mini side. It may cross
    // only the ordinary reader's Map barrier, never an earlier unknown class,
    // interactive/fullcanvas branch, input failure or already-owned subtree.
    if(!f.owner&&(!f.blocked||f.barrierReason==TopologyFailure::Map)&&(mapSide==-1||mapSide==1)){
     f.placement=hudlayoutplan::Placement::resolve(parent,mapSide,viewport);
     if(f.placement.valid&&f.placement.shift){f.ownShift=f.placement.shift;f.shift+=f.ownShift;f.owner=true;
      std::memcpy(f.adjusted,f.placement.resolved,20);++candidateGroups;++stableGroups;}
    }
    block(TopologyFailure::Map);
   }else{
    if(!layout.valid)block(layout.evidence.reason);
    if(layout.fullCanvas)block(TopologyFailure::None);
   }
   if(kind!=FrameKind::Map&&!f.blocked&&!f.owner){Result result;
    const bool allFlow=layout.flowLeaves&&layout.flowLeaves==layout.leaves;
    if(allFlow&&layout.flowSide){
     // A proved passive communication model owns its authored left origin;
     // the real 505-wide wrapping/clip rectangle remains intact in group.
     Bf2oeHudLayout::Canvas canvas;
     if(Bf2oeHudLayout::ViewportCanvas(viewport.width,viewport.height,0,0,canvas)){
      const float delta=float(Bf2oeHudLayout::EdgeNdcOffset(canvas));if(delta>0)result={layout.flowSide,layout.flowSide*delta,Reason::Edge};
     }
    }else if(!layout.flowLeaves)result=choose(layout.group,viewport.width,viewport.height);
    // Complete single-side overscan components use their actual extent, not
    // a Bottom* role name. A typed current mini may independently bind its
    // complete frame/header/footer companion, including narrow strips.
    const int geometricSide=overscanComponentSide(layout.group);
    const int declaredSide=f.areaSide&&authoredSide(layout.group,0)==f.areaSide?f.areaSide:geometricSide?geometricSide:
      (companionSide==-1||companionSide==1)?companionSide:0;
    if(!layout.flowLeaves&&viewport.valid&&viewport.edge>0&&declaredSide)
     result={declaredSide,0,Reason::Edge};
    if(result.reason==Reason::ManualOrOverscan){
     // A complete authored group is one placement decision. Preserving its
     // manual/overscan X must also preserve its children: otherwise a bar,
     // inset text and background can each receive a different edge delta.
     // An ancestor's side-cluster permission cannot override this decision.
     block(TopologyFailure::None);
    }else{
     const int side=layout.flowLeaves?0:authoredSide(layout.group);
     if(!result.side&&side&&((side<0?AllowLeft:AllowRight)&f.sidePermissions)){
      // A complete passive parent's side cluster already passed the full edge
      // policy. Its wholly same-side child keeps that exact canvas delta even
      // if the child itself is inset farther from the screen edge.
      Bf2oeHudLayout::Canvas canvas;
      if(Bf2oeHudLayout::ViewportCanvas(viewport.width,viewport.height,0,0,canvas)){
       const float delta=float(Bf2oeHudLayout::EdgeNdcOffset(canvas));if(delta>0)result={side,side*delta,Reason::Edge};
      }
     }
     if(result.side){f.placement=hudlayoutplan::Placement::resolve(parent,result.side,viewport);
      // A typed mini's narrow native Bar companion keeps its complete group
      // centred on that map. Compose it with the same single parent owner;
      // descendants never receive a second canvas or centring translation.
      if(f.placement.valid&&viewport.edge>0&&result.side==companionSide&&hudmath::finiteFloat(companionOffset)){
       f.placement.shift+=companionOffset;f.placement.resolved[0]+=companionOffset;
       if(!hudmath::finiteFloat(f.placement.resolved[0]))f.placement.valid=false;
      }
      if(f.placement.valid&&f.placement.shift){++candidateGroups;++stableGroups;f.ownShift=f.placement.shift;f.shift+=f.ownShift;f.owner=true;std::memcpy(f.adjusted,f.placement.resolved,20);}}
     else if(!layout.flowLeaves){
      if(chooseSideCluster(layout,-1,viewport.width,viewport.height).side)f.sidePermissions|=AllowLeft;
      if(chooseSideCluster(layout,1,viewport.width,viewport.height).side)f.sidePermissions|=AllowRight;
     }
    }
   }
   if(f.blocked)f.sidePermissions=0;
  }
  // Full-canvas/manual placement blocks edge movement but does not erase a
  // complete native weapon-HUD role. Unsafe topology or scene barriers do.
  if(!f.passiveAllowed||(f.blocked&&f.barrierReason!=TopologyFailure::None))f.weaponGui=false;
  topologyEvidence=layout.evidence;refresh();
 }
 void enter(uint32_t node,uint32_t frame,const TreeLayout& layout,const float* parent,bool canonicalHud,FrameKind kind=FrameKind::Split,int mapSide=0)noexcept {
  enter(node,frame,layout,parent,canonicalHud?ContainerBoundary::CanonicalHud:ContainerBoundary::None,kind,mapSide);
 }
 bool armRestore(uint32_t address,uint32_t originalWord,RestoreMode mode)noexcept {
  Frame* f=top();if(!f||!address||!f->ownShift||f->argument||mode==RestoreMode::None)return false;
  if((f->kind==FrameKind::Split&&mode!=RestoreMode::ArgumentPointer)||
     ((f->kind==FrameKind::Transform||f->kind==FrameKind::Map)&&mode!=RestoreMode::ComposedX))return false;
  f->argument=address;f->savedWord=f->savedParent=originalWord;f->restoreMode=mode;refresh();return true;
 }
 void restored()noexcept {Frame* f=top();if(!f)return;f->argument=0;f->restoreMode=RestoreMode::None;refresh();}
 void cancelShift()noexcept {
  Frame* f=top();if(!f)return;f->adjusted[0]-=f->ownShift;f->shift-=f->ownShift;f->ownShift=0;
  f->owner=depth>1&&frames[depth-2].owner;f->blocked=true;f->barrierReason=TopologyFailure::Parent;f->sidePermissions=0;f->observed.group.fault=true;refresh();
 }
 // A signature alone has no scope or geometry authority and cannot move.
 void enter(uint32_t node,uint32_t frame,uint64_t signature,const float* parent)noexcept {
  TreeLayout layout;layout.signature=signature;enter(node,frame,layout,parent,false);
 }
 void production(uint64_t generation,uint32_t quad,uint32_t first,uint32_t count)noexcept {
  // Batches may span Split nodes. This is capture completeness, not admission.
  const uint32_t group=active&&top()?top()->node:0;
  if(!first){batchGeneration=generation;batchQuad=quad;batchCount=0;batchGroup=group;batchMixed=false;}
  if(batchGeneration!=generation||batchQuad!=quad||batchCount!=first)batchMixed=true;
  batchCount=first+count;if(active&&batchMixed)reject();
 }
 void vertex(float x,float y)noexcept {if(active)for(unsigned i=0;i<depth;++i)if(frames[i].inGame)frames[i].observed.group.add(x-frames[i].shift,y);}
 void reject()noexcept {for(unsigned i=0;i<depth;++i)if(frames[i].inGame)frames[i].observed.group.fault=true;}
 void draw(uint64_t generation,uint32_t quad,uint32_t count,bool centeredSubmitted)noexcept {
  if(!active)return;if(!centeredSubmitted||batchMixed||batchGeneration!=generation||batchQuad!=quad||batchCount!=count){reject();return;}
  for(unsigned i=0;i<depth;++i)if(frames[i].inGame){auto& r=frames[i].observed;if(r.drawn>UINT32_MAX-count)r.group.fault=true;else r.drawn+=count;}
 }
 void leave(uint32_t node,uint32_t frame,FrameKind kind=FrameKind::Split)noexcept {
  if(!depth)return;Frame& f=frames[depth-1];
  if(f.node!=node||f.frame!=frame||f.kind!=kind){for(unsigned i=0;i<depth;++i)if(frames[i].node==node&&frames[i].frame==frame){broken=true;reject();}return;}
  // A failed restore must keep its recovery record and stop/unload guard.
  // Dropping this frame would lose a live pointer borrowed by native Draw.
  if(f.argument){broken=true;reject();refresh();return;}
  if(f.inGame){current=f.observed;current.group.finish(!broken&&!current.group.fault&&current.drawn==current.group.vertices,true);++closedGroups;
   Record* slot=nullptr;for(auto& r:records)if(r.node==node){slot=&r;break;}if(!slot)for(auto& r:records)if(!r.node){slot=&r;break;}
   if(slot){const unsigned same=slot->node==node&&!std::memcmp(slot->parent,current.parent,20)?(slot->parentStable<2?slot->parentStable+1:2):0;*slot=current;slot->parentStable=same;}
   topologyEvidence=f.layout.evidence;
  }
  if(f.viewportOwner){viewportScoped=false;viewport={};}
  --depth;refresh();
 }
};
}
