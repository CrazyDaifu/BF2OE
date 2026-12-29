#pragma once
#include "first_block_diagnostic.hpp"
#include "text_edge_diagnostic.hpp"
#include "text_edge_effect.hpp"
#include "text_edge_native_verify.hpp"
#include "math/group_edge_anchor.hpp"
#include "math/finite_float.hpp"
#include "hud_outer_sibling.hpp"
#include "native_hud_rect.hpp"
#include "communication_list_policy.hpp"
#include "weapon_gui_role.hpp"
#include "wide_picture_guard_native.hpp"
#include "wide_picture_fade_diagnostic.hpp"
#include <algorithm>
#include <cstring>
namespace hudanchor {
// Values are also emitted by the existing diagnostic log. Keep their numbering.
enum class TopologyFailure : uint32_t { None, Parent, Screen, Disabled, Limit, Cycle, HeaderRead, LinkRead, Map, Callback, PayloadRead, UnknownDraw, InteractionScene };
struct TopologyEvidence {TopologyFailure reason=TopologyFailure::None;uint32_t node=0,vptr=0,draw=0,visited=0;CommunicationEvidence communication{};};
struct TreeLayout {
 int vehicleOverlaySide=0;
 Bounds pictureBounds{},rootTransformBounds{};
 Group group{},left{},right{};uint64_t signature=0;uint32_t leaves=0,flowLeaves=0,barLeaves=0,pictureLeaves=0;int flowSide=0,rootCornerSide=0,pictureClusterSide=0,textEdgeSide=0,textEdgeCandidate=0;float textEdgeOverhang=0;bool valid=false,fullCanvas=false,weaponGui=false,anyWeaponGui=false,partitionable=false,nativeSplit=false,independentSides=false;TopologyEvidence evidence{};
 int widePictureGuardSide=0,widePictureGeometrySide=0,widePictureCandidateSide=0;uint32_t widePictureGeometryNode=0,widePictureWitnessNode=0,widePictureSnapshotCount=0;bool widePictureHasBar=false,widePictureColorEligible=false;widepicture::Evidence widePictureEvidence{};
};
// A native corner can carry an already-wide plate. Require actual Picture
// geometry past the old edge, since an inset plate can have an overlong Text
// rectangle that does not establish its anchor.
inline bool clipsAuthoredCornerPlate(const TreeLayout& layout,double half,float shift)noexcept {
 const int side=shift<0?-1:1;
 if(authoredSide(layout.group,0)!=side)return false;
 const auto& group=layout.group.bounds;
 const auto& pictures=layout.pictureBounds;
 return (clipsAlreadyOutboardX(group,half,shift)&&clipsAlreadyOutboardX(pictures,half,shift))||
        (moveHidesHorizontalBounds(group,half,shift)&&moveHidesHorizontalBounds(pictures,half,shift)&&
         overscanComponentSide(layout.group)!=side);
}
// Optional shared budget for one fresh multi-branch inspection. Ordinary
// single-branch callers retain their existing local bounds and cycle checks.
struct LayoutVisitBudget {
 enum { Capacity=1024 };uint32_t seen[Capacity]{};unsigned count=0,limit=Capacity;TopologyFailure failure=TopologyFailure::None;
 bool visit(uint32_t node)noexcept {
  for(unsigned i=0;i<count;++i)if(seen[i]==node){failure=TopologyFailure::Cycle;return false;}
  if(count==Capacity||count>=limit){failure=TopologyFailure::Limit;return false;}
  seen[count++]=node;return true;
 }
};
// Side authority belongs to the complete admitted branch, not to a partial
// draw footprint or an individual inset child. A centered/crossing leaf is
// retained in group but never makes either side cluster appear nearer an edge.
inline Result chooseSideCluster(const TreeLayout& layout,int side,float width,float height)noexcept {
 if(!layout.valid||layout.fullCanvas||(side!=-1&&side!=1))return {};
 const auto result=choose(side<0?layout.left:layout.right,width,height);
 return result.side==side?result:Result{0,0,result.reason};
}
// Split::Draw is the coordinate-preserving native child dispatcher. Both named
// and unnamed Split instances use this ABI; the optional +C name is irrelevant.
// This proves a local structural carrier, never a complete native-tree root or
// the scene's interaction category. The caller still owns those current gates.
template<class Read> bool isNativeHudSplit(uint32_t node,uint32_t exe,Read& read)noexcept {
 uint32_t v=0,draw=0;
 return node&&node<=UINT32_MAX-11&&exe&&exe<=UINT32_MAX-0x4358f0&&
  read(node,v)&&v&&v<=UINT32_MAX-0x54&&read(v+0x54,draw)&&draw==exe+0x4358f0;
}
template<class Read> TreeLayout inspectLayout(uint32_t root,uint32_t exe,const float* parent,Read& read,
                                             LayoutVisitBudget* budget=nullptr,bool stopAtDomains=false,uint32_t weaponGuiSelector=0,
                                             hudfirstblock::SideProof* proof=nullptr,hudtextedge::Evidence* edgeEvidence=nullptr,
                                             float wideWidth=0,float wideHeight=0,bool captureWideEvidence=true,
                                             widefade::Evidence* fadeEvidence=nullptr,unsigned* fadeBudget=nullptr,
                                             Read* fadeRead=nullptr,bool allowOffscreenOccupied=false,
                                             bool (*fadeScene)()=nullptr)noexcept {
 if(proof){*proof={};proof->observed=true;}
 if(edgeEvidence)*edgeEvidence={};
 if(fadeEvidence)fadeEvidence->status=widefade::Status::NotCaptured;
 TreeLayout out;uint64_t hash=1469598103934665603ull;
 using hudnative::Rect;
 struct Work {uint32_t node;unsigned rect,depth;bool weaponGui,nestedSplit;uint32_t nearestSplit;bool knownPosition,effectPosition;};
 // Only live prefixes are read: every push assigns the whole Work, each
 // rectangle is assigned before publishing its index, and seen[count] is
 // written before count advances. Do not clear the unused scratch tails.
 Work todo[256];todo[0]={root,0,1,false,false,0,true,false};Rect rects[257];uint32_t seen[256];
 // A value-only proof for two independently dispatched side subtrees. An
 // immediate Split sibling belongs to its parent's context, never to the
 // preceding Split. The proof is published only after the complete traversal.
 // Indices are local to this fresh traversal. Parents always precede their
 // children, so reverse propagation proves independence in linear time.
 unsigned splitParents[257];uint8_t splitDirect[257],splitSubtree[257];uint32_t splitNodes[257],splitVptrs[257];
 unsigned splitCount=0;bool sideProof=true,haveLeft=false,haveRight=false;
 // This optional, value-only proof describes one complete authored Transform
 // whose Picture background ends at the old canvas edge while Text extends
 // just beyond it.  It never claims that authored rectangles are final pixels.
 int textEdgeCandidate=0;bool textEdgeValid=false,textEdgePicture=false,textEdgeOverflow=false,textEdgeUsesColor=false;widepicture::Recorder wide;wide.captureEvidence=captureWideEvidence;bool wideHasBar=false,wideUnsupportedColorLeaf=false;
 unsigned textEdgePictures=0,textEdgeTexts=0,textEdgeAngleCount=0,textEdgeShowCount=0,textEdgeContextCount=0;
 uint32_t textEdgeAngleNodes[256],textEdgeShowNodes[256],textEdgeShowWords[256],textEdgeContextNodes[256],textEdgeContextWords[256],textEdgeEffectVptrs[256];
 float textEdgeMaxOverhang=0;
 unsigned pending=1,count=0,rectCount=1,weaponGuiLeaves=0;int rootCornerSide=0;TopologyEvidence detail;bool splitRoot=false,failureInChildScope=false,knownButtonBoundary=false;
 auto fail=[&](TopologyFailure reason){if(edgeEvidence&&textEdgeCandidate)edgeEvidence->reject(hudtextedge::Reject::Topology,detail.node,detail.vptr,detail.draw,uint32_t(reason));if(proof)proof->finish(haveLeft,haveRight,out.fullCanvas,out.flowLeaves);detail.reason=reason;detail.visited=count;out.evidence=detail;out.group.fault=true;
  if(wide.active){wide.reject(widepicture::Reject::Topology,widepicture::Stage::Traversal,detail.node,detail.vptr,detail.draw,0,0,uint32_t(reason),false);
   out.widePictureCandidateSide=wide.corner;out.widePictureGeometrySide=wide.geometrySide;out.widePictureGeometryNode=wide.geometryNode;out.widePictureWitnessNode=wide.witness.node;out.widePictureSnapshotCount=wide.size;out.widePictureEvidence=wide.evidence;}
  // Only a passive structural Split may partition a heterogeneous subtree.
  // A bounded frontier contributes no partial geometry. A callback failure
  // can partition this level only when a separate native child Split owns it;
  // that child itself must reject its complete input component at its hook.
  // Failure of this node itself, unreadable state and cycles remain barriers.
  out.partitionable=splitRoot&&detail.node!=root&&
   (reason==TopologyFailure::Map||reason==TopologyFailure::UnknownDraw||reason==TopologyFailure::Limit||
    (reason==TopologyFailure::Callback&&(failureInChildScope||knownButtonBoundary)));return out;};
 auto mix=[&](uint32_t word){hash^=word;hash*=1099511628211ull;};
 auto value=[&](uint32_t address,float& target){uint32_t word=0;if(!read(address,word))return false;mix(word);std::memcpy(&target,&word,4);return hudmath::finiteFloat(target);};
 auto validRect=[](const Rect& r){return hudmath::finiteFloat(r.x)&&hudmath::finiteFloat(r.y)&&hudmath::finiteFloat(r.w)&&hudmath::finiteFloat(r.h)&&r.w>=0&&r.h>=0&&hudmath::finiteFloat(r.x+r.w)&&hudmath::finiteFloat(r.y+r.h);};
 if(!parent)return fail(TopologyFailure::Parent);
 rects[0]={parent[0],parent[1],parent[2],parent[3]};if(!validRect(rects[0]))return fail(TopologyFailure::Parent);
 while(pending){const Work work=todo[--pending];const uint32_t node=work.node;detail.node=node;detail.vptr=detail.draw=0;detail.communication={};failureInChildScope=work.nestedSplit;
  if(!node||node>UINT32_MAX-0x28||count==256||work.depth>32)return fail(TopologyFailure::Limit);
  if(budget&&!budget->visit(node))return fail(budget->failure);
  if(count&&std::find(seen,seen+count,node)!=seen+count)return fail(TopologyFailure::Cycle);
  seen[count++]=node;
  HudOuterSibling header;
  if(!readHudOuterSibling(node,read,header))return fail(TopologyFailure::HeaderRead);
  const uint32_t v=header.vptr,draw=header.draw;
  uint32_t sibling=header.next,child=0,childSplit=work.nearestSplit;unsigned childRect=work.rect;bool childWeaponGui=work.weaponGui,childScope=work.nestedSplit;
  bool siblingPosition=work.knownPosition,siblingEffect=work.effectPosition;
  detail.vptr=v;detail.draw=draw;mix(node);mix(v);mix(sibling);
  const uint32_t wideSibling=sibling;uint32_t wideCallback=0,wideWords[4],wideContextEffect=0;
  if(node==root)out.nativeSplit=splitRoot=draw==exe+0x4358f0;
  if(v==exe+0x530188)return fail(TopologyFailure::Map);
  if(draw==exe+0x4358f0||draw==exe+0x42d340){
   if(draw==exe+0x4358f0&&node!=root)childScope=true;
   if(draw==exe+0x4358f0){childSplit=0;
    // The common native Draw visits +8, then invokes its own +0x68 callback
    // before the +4 sibling. Only an empty callback proves this dispatcher
    // has no independent drawing of its own. This applies to every vtable,
    // including derived classes that use the exact same native Draw function.
    if(sideProof||textEdgeValid||wide.active){uint32_t callback=0;const bool callbackReadable=read(v+0x68,callback);wideCallback=callback;
     if(!callbackReadable||callback!=exe+0xd2ab0){if(edgeEvidence&&textEdgeValid)edgeEvidence->reject(callbackReadable?hudtextedge::Reject::SplitCallback:hudtextedge::Reject::SplitCallbackRead,node,v,draw,callback);if(proof&&sideProof)proof->splitCallbackFailure(node,v,callbackReadable,callback);sideProof=false;textEdgeValid=false;if(wide.active){wide.reject(callbackReadable?widepicture::Reject::SplitCallback:widepicture::Reject::SplitCallbackRead,widepicture::Stage::Traversal,node,v,draw,v+0x68,exe+0xd2ab0,callback,callbackReadable);wide.valid=false;}}
     else if(sideProof){childSplit=++splitCount;splitParents[childSplit]=work.nearestSplit;splitDirect[childSplit]=splitSubtree[childSplit]=0;
      if(proof){splitNodes[childSplit]=node;splitVptrs[childSplit]=v;}}}}
   if(!read(node+8,child))return fail(TopologyFailure::LinkRead);mix(child);
   if(draw==exe+0x42d340){uint32_t callback=0;
    if(!read(v+0x68,callback)||callback!=exe+0xd2ab0)return fail(TopologyFailure::Callback);wideCallback=callback;
    auto transformWord=[&](uint32_t address,uint32_t& bits){if(!read(address,bits))return false;mix(bits);return true;};
    Rect local;
    if(!hudnative::readTransformRect(node,transformWord,local,wide.active||node==root?wideWords:nullptr))
     return fail(TopologyFailure::PayloadRead);
    local=hudnative::composeTransform(rects[work.rect],local);
    if(!validRect(local))return fail(TopologyFailure::PayloadRead);
    // A corner Transform receives the full canvas as its input, while its
    // children receive this composed rectangle. Classify the proven root's
    // actual output, not its incoming canvas; publish only after a complete
    // passive subtree has passed inspection below.
    if(node==root){const float composed[4]={local.x,local.y,local.w,local.h};rootCornerSide=cornerCanvasSide(composed);wide.start(wideWidth,wideHeight,rootCornerSide);
     out.rootTransformBounds={local.x,local.y,local.x+local.w,local.y+local.h};
     // Establish a native rectangle at one old-canvas edge before inspecting
     // children. A 1/4 logical-unit allowance covers coordinate rounding, not
     // arbitrary authored widescreen overscan.
     const float edge=local.x+local.w,bottom=local.y+local.h;
     if(local.w>0&&local.w<=320&&local.h>0&&local.h<=150&&local.y>=150&&bottom<=300){
      if(local.x>=100&&std::fabs(edge-400.f)<=.25f)textEdgeCandidate=1;
      else if(edge<=-100&&std::fabs(local.x+400.f)<=.25f)textEdgeCandidate=-1;
      // Domain-only inspections serve the existing map-companion reader and
      // never consume this optional placement proof. Disable it before its
      // first extra read so a sticky reader cannot lose the old map path.
      textEdgeValid=!stopAtDomains&&textEdgeCandidate!=0;out.textEdgeCandidate=textEdgeCandidate;
     }}
    // Transform's width/height replace the incoming dimensions. Its sibling
    // still receives the original parent rectangle, not this local rectangle.
    if(child){if(rectCount==257)return fail(TopologyFailure::Limit);childRect=rectCount;rects[rectCount++]=local;}
   }
  }else if(draw==exe+0x435df0){
   // Native Draw skips its entire downstream +4 chain when cached alpha<=0.
   // Positive fades still draw. +8 is its predicate, never a child pointer.
   // A recognized GuiIndex predicate marks only this downstream +4 chain;
   // cached alpha still owns visibility, including fades and unknown predicates.
   float alpha=0;uint32_t alphaBits=0;
   const auto show=readHudShowAlpha(node,read,alphaBits,alpha);
   if(show==HudShowAlpha::Unreadable)return fail(TopologyFailure::PayloadRead);
   mix(alphaBits);
   if(show==HudShowAlpha::Invalid)return fail(TopologyFailure::PayloadRead);
   if(wide.active){wideWords[0]=alphaBits;wideWords[1]=wideWords[2]=wideWords[3]=0;}
   if(textEdgeValid){
    // An active fading Show can introduce an effect context. In the native
    // alpha>=1 path the existing context is forwarded unchanged. Hidden
    // branches remain skipped, but their alpha must be rechecked at closure.
    if((show==HudShowAlpha::Visible&&alpha<1.f)||textEdgeShowCount==256){if(edgeEvidence)edgeEvidence->reject(textEdgeShowCount==256?hudtextedge::Reject::ShowCapacity:hudtextedge::Reject::ShowFade,node,v,draw,alphaBits);textEdgeValid=false;}
    else {textEdgeShowNodes[textEdgeShowCount]=node;textEdgeShowWords[textEdgeShowCount++]=alphaBits;}
   }
   if(show==HudShowAlpha::Visible){child=sibling;
    const bool needWidePredicate=!stopAtDomains&&wide.active&&wide.valid&&alpha<1.f;
    if(weaponGuiSelector||needWidePredicate){uint32_t predicate=0;bool readFault=false;
     const bool gotPredicate=read(node+8,predicate);
     if(!gotPredicate){if(weaponGuiSelector)return fail(TopologyFailure::PayloadRead);
      if(needWidePredicate){wide.reject(widepicture::Reject::ShowFade,widepicture::Stage::Traversal,node,v,draw,node+8,0,0,false);wide.valid=false;}}
     else {if(weaponGuiSelector)mix(predicate);
      if(needWidePredicate){wideWords[1]=predicate;wideWords[2]=1;}
      if(weaponGuiSelector){const bool weapon=isWeaponGuiPredicate(predicate,weaponGuiSelector,exe,read,&readFault);
       if(readFault)return fail(TopologyFailure::PayloadRead);childWeaponGui=childWeaponGui||weapon;}}
    }
   }sibling=0;
  }else if(draw==exe+0x42c240||draw==exe+0x42c4e0){
   // These native render-context wrappers delegate to shared Draw82BC60
   // with the same parent rectangle. +8 is context data, not a child. The
   // actual wrapper callback must remain empty; +4 follows below unchanged.
   uint32_t callback=0;
   if(!read(v+0x68,callback)||callback!=exe+0xd2ab0)return fail(TopologyFailure::Callback);wideCallback=callback;
   mix(callback);
   uint32_t effect=0;const bool effectReadable=!(wide.active||textEdgeValid)||read(node+8,effect);
   if(wide.active){if(!effectReadable){wide.reject(widepicture::Reject::ContextRead,widepicture::Stage::Traversal,node,v,draw,node+8,0,0,false);wide.valid=false;}else wideContextEffect=effect;}
   if(textEdgeValid){
    // 82c240 installs a non-null effect. Accept it only when both native
    // Text/Picture methods prove color-only behavior, rechecked at closure.
    // 82c4e0 passes through unchanged when incoming context alpha is 1; the
    // entry hook checks that invariant and accepted paths preserve it.
    hudtextedge::ColorEffectStamp stamp{};
    const bool colorOnly=effectReadable&&(!effect||draw==exe+0x42c4e0||hudtextedge::captureColorEffect(effect,exe,read,stamp));
    if(!effectReadable||!colorOnly||textEdgeContextCount==256){if(edgeEvidence)edgeEvidence->reject(!effectReadable?hudtextedge::Reject::ContextRead:textEdgeContextCount==256?hudtextedge::Reject::ContextCapacity:hudtextedge::Reject::ContextEffect,node,v,draw,effect);textEdgeValid=false;}
    else {textEdgeContextNodes[textEdgeContextCount]=node;textEdgeContextWords[textEdgeContextCount]=effect;textEdgeEffectVptrs[textEdgeContextCount++]=stamp.vptr;if(stamp.vptr)textEdgeUsesColor=true;}
   }
   if(wide.active&&effectReadable&&draw==exe+0x42c240&&effect)wide.effect(node,effect,exe,read);
   if(allowOffscreenOccupied&&siblingPosition){
    uint32_t localEffect=0;
    partialalpha::Effect stamp{};
    siblingPosition=read(node+8,localEffect)&&
      (!localEffect||partialalpha::capture(localEffect,exe,read,stamp));
    siblingEffect=siblingEffect||localEffect!=0;
   }
  }else if(draw==exe+0x42bc60){
   uint32_t callback=0;if(!read(v+0x68,callback)||!callback)return fail(TopologyFailure::Callback);mix(callback);wideCallback=callback;
   const bool picture=v==exe+0x535128&&callback==exe+0x3acab0;
   const bool bar=v==exe+0x538f70&&callback==exe+0x3d1450;
   const bool text=(v==exe+0x5360c0||v==exe+0x539a70)&&callback==exe+0x3d39b0;
   const bool compass=v==exe+0x538b10&&callback==exe+0x3d0230;
   const bool occupied=v==exe+0x5369e8&&callback==exe+0x3c8d10;
   const bool flow=v==exe+0x538418&&callback==exe+0x3c5c80&&communicationList(node,exe,read,&detail.communication);
   if(wide.active){if(bar)wideHasBar=true;
    if(callback!=exe+0xd2ab0&&!picture&&!text&&!bar)wideUnsupportedColorLeaf=true;}
   if(callback!=exe+0xd2ab0&&!picture&&!bar&&!text&&!compass&&!occupied&&!flow){
    // The stock Button paints its own picture and continues the native sibling
    // chain; it does not authorize moving its interactive parent. A Split may
    // partition around this exact typed leaf so a separately hooked Map branch
    // can make its own decision. A Transform containing it remains blocked.
    knownButtonBoundary=v==exe+0x538c88&&callback==exe+0x3d0d20;
    return fail(TopologyFailure::Callback);
   }
   if(picture||bar){uint32_t absolute=0;
    // Relative-center Picture rotation is X-translation equivariant: parent
    // vertices and their center move together. Angle bindings stay engine-owned
    // and do not change these authored bounds. An absolute center does not move.
    if(!read(node+0xc,absolute))return fail(TopologyFailure::PayloadRead);
    mix(absolute);if(absolute&255)return fail(TopologyFailure::Callback);
    if(picture&&textEdgeValid){float angle=0;uint32_t anglePointer=0,extraMode=0;
     // Native Picture::Draw uses the fixed angle at +24, or the bound angle
     // at +1c when the fixed angle is zero. The self +20 sentinel is the
     // unbound path; a live binding cannot prove rotation stays at zero. The
     // +3c byte enables an additional draw path beyond this rectangle.
     const bool addressOk=node<=UINT32_MAX-0x3f;
     const bool angleReadable=addressOk&&value(node+0x24,angle);
     const bool bindingReadable=angleReadable&&angle==0.f&&read(node+0x1c,anglePointer);
     const bool modeReadable=bindingReadable&&anglePointer==node+0x20&&read(node+0x3c,extraMode);
     if(!addressOk||!angleReadable||angle!=0.f||!bindingReadable||anglePointer!=node+0x20||
        !modeReadable||(extraMode&255)||textEdgeAngleCount==256){
      if(edgeEvidence){uint32_t bits=0;std::memcpy(&bits,&angle,4);
       const auto why=!addressOk?hudtextedge::Reject::PictureAddress:!angleReadable?hudtextedge::Reject::PictureAngleRead:
        angle!=0.f?hudtextedge::Reject::PictureAngle:!bindingReadable?hudtextedge::Reject::PictureBindingRead:
        anglePointer!=node+0x20?hudtextedge::Reject::PictureBinding:!modeReadable?hudtextedge::Reject::PictureModeRead:
        (extraMode&255)?hudtextedge::Reject::PictureMode:hudtextedge::Reject::PictureCapacity;
       edgeEvidence->reject(why,node,v,draw,bits,anglePointer,node+0x20,extraMode);
      }textEdgeValid=false;
     }
     else textEdgeAngleNodes[textEdgeAngleCount++]=node;
    }
   }
   if(picture||bar||text||compass||occupied||flow){Rect r=rects[work.rect];
    if(occupied){uint32_t drawable=0,xPointer=0,yPointer=0,xWord=0,yWord=0;int32_t x=0,y=0;
     const Rect seatParent=r;
     // Occupied::Draw adds cached integer seat coordinates to the incoming
     // parent X/Y, then draws its own float dimensions. Unlike Picture it has
     // no absolute-centre path. Read current values; never call its bindings.
     if(!read(node+8,drawable))return fail(TopologyFailure::PayloadRead);mix(drawable);
     if(!drawable)r.w=r.h=0;
     else {
      if(!read(node+0x1c,xPointer)||!xPointer||!read(xPointer,xWord)||
         !read(node+0x20,yPointer)||!yPointer||!read(yPointer,yWord)||!value(node+0x24,r.w)||!value(node+0x28,r.h))return fail(TopologyFailure::PayloadRead);
      mix(xPointer);mix(yPointer);mix(xWord);mix(yWord);std::memcpy(&x,&xWord,4);std::memcpy(&y,&yWord,4);r.x+=float(x);r.y+=float(y);
     }
     if(!validRect(r))return fail(TopologyFailure::PayloadRead);
     // The native seat leaf can read non-geometric data from an unused binding.
     // A far-below-screen tiny seat cannot become visible from a horizontal shift.
     // Leave rendering intact and exclude only this rectangle from edge bounds.
     if(allowOffscreenOccupied&&!stopAtDomains&&work.knownPosition&&drawable&&
        seatParent.x>=-402.f&&seatParent.x+seatParent.w<=402.f&&seatParent.y>=150.f&&seatParent.y<=300.f&&
        r.w>0&&r.w<=32.f&&r.h>0&&r.h<=32.f&&r.y>1324.f&&y>=1024&&
        (!work.effectPosition||partialalpha::verifyPartialCode(exe,false,read))){
      r.w=r.h=0;
      sideProof=false;
     }
    }
    // Empty structural 800x600 Transforms do not contribute coverage; only
    // proven drawable leaves do. Text/Bar inherit their authored wrapper rect.
    // Text may add one Y unit depending on live bindings; Compass scrolls its
    // texture inside the parent clip. No binding is invoked or guessed here.
    // These are authored layout bounds, not exact glyph or rotated-pixel bounds.
   if(textEdgeValid&&!picture&&!text){if(edgeEvidence)edgeEvidence->reject(hudtextedge::Reject::LeafType,node,v,draw,unsigned(picture),unsigned(text));textEdgeValid=false;}
    if(r.w>0&&r.h>0){
     if(picture)wide.picture(node,r.x,r.y,r.w,r.h,read);
     if(textEdgeValid){
      // Only the original, unrotated Picture bounds may touch the edge;
      // every other nonempty drawable must be Text. All current leaves stay
      // in one bottom-side area. A text rectangle may overhang by at most
      // 2.25 logical units, but pictures and the opposite edge may not.
      const float right=r.x+r.w,bottom=r.y+r.h;
      const bool area=r.y>=150.f&&bottom<=300.f&&
       (textEdgeCandidate>0?r.x>=100.f:right<=-100.f);
      const bool inCanvas=r.x>=-400.f&&right<=400.f;
      if(!area||(!picture&&!text)){if(edgeEvidence){const float b[4]={r.x,r.y,right,bottom};edgeEvidence->reject(!area?hudtextedge::Reject::LeafArea:hudtextedge::Reject::LeafType,node,v,draw,unsigned(picture),unsigned(text),0,0,b);}textEdgeValid=false;}
      else if(picture){
       if(!inCanvas){if(edgeEvidence){const float b[4]={r.x,r.y,right,bottom};edgeEvidence->reject(hudtextedge::Reject::PictureBounds,node,v,draw,0,0,0,0,b);}textEdgeValid=false;}
       else {++textEdgePictures;if(textEdgeCandidate>0?std::fabs(right-400.f)<=.25f:std::fabs(r.x+400.f)<=.25f)textEdgePicture=true;}
      }else{
       ++textEdgeTexts;const float over=textEdgeCandidate>0?right-400.f:-400.f-r.x;
       if((textEdgeCandidate>0?r.x< -400.f:right>400.f)||over>2.25f){if(edgeEvidence){const float b[4]={r.x,r.y,right,bottom};uint32_t bits=0;std::memcpy(&bits,&over,4);edgeEvidence->reject(hudtextedge::Reject::TextBounds,node,v,draw,bits,0,0,0,b);}textEdgeValid=false;}
       else if(over>0.f){textEdgeOverflow=true;if(over>textEdgeMaxOverhang)textEdgeMaxOverhang=over;}
      }
     }
     auto rectangle=[&](Group& g){g.add(r.x,r.y);g.add(r.x+r.w,r.y);g.add(r.x+r.w,r.y+r.h);g.add(r.x,r.y+r.h);};
     rectangle(out.group);
     if(r.x+r.w<=-100)rectangle(out.left);else if(r.x>=100)rectangle(out.right);
     ++out.leaves;
     if(picture){
      if(!out.pictureLeaves)out.pictureBounds={r.x,r.y,r.x+r.w,r.y+r.h};
      else{
       out.pictureBounds.left=std::fmin(out.pictureBounds.left,r.x);
       out.pictureBounds.top=std::fmin(out.pictureBounds.top,r.y);
       out.pictureBounds.right=std::fmax(out.pictureBounds.right,r.x+r.w);
       out.pictureBounds.bottom=std::fmax(out.pictureBounds.bottom,r.y+r.h);
      }
      ++out.pictureLeaves;
     }
     if(bar)++out.barLeaves;
     if(work.weaponGui)++weaponGuiLeaves;
     if(flow){const int side=communicationOriginSide(r.x,r.y,r.w,r.h);
      if(!out.flowLeaves)out.flowSide=side;else if(out.flowSide!=side)out.flowSide=0;
      ++out.flowLeaves;
     }
     // The usual bounds do not include relative-centre Picture/Bar rotation.
     // Its circumscribed circle proves that every rotation stays on one side.
     // The conservative proof cannot authorize a centre/crossing/flow or
     // weapon-GUI leaf, nor can two sides share the same native Split owner.
     if(sideProof){
      if(!work.nearestSplit||flow||work.weaponGui){if(proof){const float pr[4]={r.x,r.y,r.w,r.h};proof->leaf(node,v,work.nearestSplit,work.nearestSplit?splitNodes[work.nearestSplit]:0,work.nearestSplit?splitVptrs[work.nearestSplit]:0,flow,work.weaponGui,0,pr);}sideProof=false;}
      else {
       const double cx=double(r.x)+double(r.w)*.5;
       const double rx=double(r.w)*.5,ry=double(r.h)*.5;
       const double radiusSquared=rx*rx+((picture||bar)?ry*ry:0.0);
       const double leftDistance=-100.0-cx,rightDistance=cx-100.0;
       const int side=std::isfinite(cx)&&std::isfinite(radiusSquared)?
        (leftDistance>=0&&leftDistance*leftDistance>=radiusSquared?-1:
         rightDistance>=0&&rightDistance*rightDistance>=radiusSquared?1:0):0;
       if(!side){if(proof){const float pr[4]={r.x,r.y,r.w,r.h};proof->leaf(node,v,work.nearestSplit,splitNodes[work.nearestSplit],splitVptrs[work.nearestSplit],false,false,side,pr);}sideProof=false;}
       else {
        splitDirect[work.nearestSplit]|=side<0?1:2;
        if(side<0)haveLeft=true;else haveRight=true;
       }
      }
     }
     if(r.x<=-400&&r.y<=-300&&r.x+r.w>=400&&r.y+r.h>=300)out.fullCanvas=true;
    }
   }
  }else return fail(TopologyFailure::UnknownDraw);
  wide.add(node,v,draw,wideSibling,(draw==exe+0x42c240||draw==exe+0x42c4e0)?wideContextEffect:child,wideCallback,
           draw==exe+0x42d340||draw==exe+0x435df0?wideWords:nullptr);
  // Native Split exit runs before its sibling tail. This candidate's sibling
  // belongs to its parent and must never affect admission or coverage.
  if(node!=root&&sibling){if(pending==256)return fail(TopologyFailure::Limit);todo[pending++]={sibling,work.rect,work.depth,work.weaponGui,work.nestedSplit,work.nearestSplit,siblingPosition,siblingEffect};}
  if(child){if(pending==256)return fail(TopologyFailure::Limit);todo[pending++]={child,childRect,work.depth+1,childWeaponGui,childScope,childSplit,work.knownPosition,work.effectPosition};}
 }
 out.group.finish(true,true);out.left.finish(true,true);out.right.finish(true,true);
 // A full-screen overlay and independent corner components need different
 // canvas policies. Partition their common Split, not their individual leaves.
 out.partitionable=splitRoot&&out.fullCanvas&&out.leaves>1;
 out.valid=true;out.rootCornerSide=rootCornerSide;out.weaponGui=out.leaves&&weaponGuiLeaves==out.leaves;out.anyWeaponGui=weaponGuiLeaves!=0;out.signature=hash;out.evidence.visited=count;
 out.widePictureCandidateSide=wide.active?wide.corner:0;out.widePictureGeometrySide=wide.geometrySide;out.widePictureGeometryNode=wide.geometryNode;out.widePictureWitnessNode=wide.witness.node;out.widePictureSnapshotCount=wide.size;out.widePictureHasBar=wideHasBar;out.widePictureColorEligible=wide.active&&!wideUnsupportedColorLeaf;
 // Closure work remains bounded; large, mixed or incomplete groups use the
 // previous placement policy, never a partially observed wide witness.
 if(wide.active){
  if(out.leaves>16)wide.reject(widepicture::Reject::LeafLimit,widepicture::Stage::Prerequisite,root,0,0,0,16,out.leaves,true);
  else if(weaponGuiLeaves)wide.reject(widepicture::Reject::WeaponGui,widepicture::Stage::Prerequisite,root,0,0,0,0,weaponGuiLeaves,true);
  else if(out.flowLeaves)wide.reject(widepicture::Reject::Flow,widepicture::Stage::Prerequisite,root,0,0,0,0,out.flowLeaves,true);
  else if(out.fullCanvas)wide.reject(widepicture::Reject::FullCanvas,widepicture::Stage::Prerequisite,root);
  else if(authoredSide(out.group,0)!=wide.corner)wide.reject(widepicture::Reject::GroupSide,widepicture::Stage::Prerequisite,root);
 }
 if(out.leaves<=16&&!weaponGuiLeaves&&!out.flowLeaves&&!out.fullCanvas&&authoredSide(out.group,0)==wide.corner)out.widePictureGuardSide=wide.finish(exe,read,wideHasBar,wideUnsupportedColorLeaf,!stopAtDomains);
 out.widePictureEvidence=wide.evidence;
 // This optional observation consumes only a separately supplied reader and
 // never influences the finished layout. It is forbidden to domain-only
 // callers, whose readers may retain sticky failures for their own policy.
 // The owner supplies a process-lifetime budget; clamp an accidental larger
 // value before the helper's own one-per-attempt decrement.
 if(!stopAtDomains&&fadeEvidence&&fadeBudget&&fadeRead&&fadeRead!=&read&&wide.evidence.reason==widepicture::Reject::ShowFade&&
    wide.geometryNode&&wide.witness.node&&*fadeBudget&&(!fadeScene||fadeScene())){
  if(*fadeBudget>4)*fadeBudget=4;
  widefade::capture(wide,exe,*fadeBudget,*fadeRead,*fadeEvidence);
 }
 if(edgeEvidence&&textEdgeCandidate){edgeEvidence->pictures=textEdgePictures;edgeEvidence->texts=textEdgeTexts;
  edgeEvidence->angleCount=textEdgeAngleCount;edgeEvidence->showCount=textEdgeShowCount;edgeEvidence->contextCount=textEdgeContextCount;
  edgeEvidence->pictureAnchor=textEdgePicture;edgeEvidence->overhang=textEdgeOverflow;edgeEvidence->weaponGui=weaponGuiLeaves!=0;
  edgeEvidence->flow=out.flowLeaves!=0;edgeEvidence->fullCanvas=out.fullCanvas;edgeEvidence->maxOverhang=textEdgeMaxOverhang;
  if(textEdgeValid&&(!textEdgePicture||!textEdgeOverflow||!textEdgePictures||!textEdgeTexts||weaponGuiLeaves||out.flowLeaves||out.fullCanvas))
   edgeEvidence->reject(hudtextedge::Reject::MissingPrerequisite,root);
 }
 if(textEdgeValid&&textEdgePicture&&textEdgeOverflow&&textEdgePictures&&textEdgeTexts&&!weaponGuiLeaves&&!out.flowLeaves&&!out.fullCanvas){
  // Recheck every accepted Picture's angle inputs after the complete tree is
  // traversed. This prevents granting the proof from an earlier stale angle
  // observation, without calling game bindings or keeping cross-frame state.
  for(unsigned i=0;i<textEdgeAngleCount;++i){uint32_t angleWord=0,pointer=0,extraMode=0;float angle=0;
   const bool angleOk=read(textEdgeAngleNodes[i]+0x24,angleWord),pointerOk=angleOk&&read(textEdgeAngleNodes[i]+0x1c,pointer),modeOk=pointerOk&&read(textEdgeAngleNodes[i]+0x3c,extraMode);
   if(!angleOk||!pointerOk||!modeOk){if(edgeEvidence)edgeEvidence->reject(hudtextedge::Reject::PictureRecheckRead,textEdgeAngleNodes[i],0,0,unsigned(angleOk),unsigned(pointerOk),unsigned(modeOk));textEdgeValid=false;break;}
   std::memcpy(&angle,&angleWord,4);
   if(!hudmath::finiteFloat(angle)||angle!=0.f||pointer!=textEdgeAngleNodes[i]+0x20||(extraMode&255)){if(edgeEvidence)edgeEvidence->reject(hudtextedge::Reject::PictureRecheckChanged,textEdgeAngleNodes[i],0,0,angleWord,pointer,textEdgeAngleNodes[i]+0x20,extraMode);textEdgeValid=false;break;}
  }
  for(unsigned i=0;textEdgeValid&&i<textEdgeShowCount;++i){uint32_t alphaWord=0;
   const bool ok=read(textEdgeShowNodes[i]+0x14,alphaWord);
   if(!ok||alphaWord!=textEdgeShowWords[i]){if(edgeEvidence)edgeEvidence->reject(ok?hudtextedge::Reject::ShowRecheckChanged:hudtextedge::Reject::ShowRecheckRead,textEdgeShowNodes[i],0,0,alphaWord,textEdgeShowWords[i]);textEdgeValid=false;}
  }
  for(unsigned i=0;textEdgeValid&&i<textEdgeContextCount;++i){uint32_t effect=0;
   const bool ok=read(textEdgeContextNodes[i]+8,effect);
   if(!ok||effect!=textEdgeContextWords[i]){if(edgeEvidence)edgeEvidence->reject(ok?hudtextedge::Reject::ContextRecheckChanged:hudtextedge::Reject::ContextRecheckRead,textEdgeContextNodes[i],0,0,effect,textEdgeContextWords[i]);textEdgeValid=false;}
   else if(textEdgeEffectVptrs[i]){hudtextedge::ColorEffectStamp current{};
    if(!hudtextedge::captureColorEffect(effect,exe,read,current)||current.vptr!=textEdgeEffectVptrs[i]){if(edgeEvidence)edgeEvidence->reject(hudtextedge::Reject::ContextRecheckChanged,textEdgeContextNodes[i],0,0,effect);textEdgeValid=false;}}
  }
  // stopAtDomains is used by the older map-companion reader, which does not
  // consume this optional placement proof. Do not let optional code reads
  // contaminate that caller's failure state or its bounded read budget.
  if(textEdgeValid&&textEdgeUsesColor&&(stopAtDomains||!hudtextedge::verifyNativeColorCode(exe,read))){
   if(edgeEvidence)edgeEvidence->reject(hudtextedge::Reject::NativeColorCode,root);textEdgeValid=false;
  }
  if(textEdgeValid){out.textEdgeSide=textEdgeCandidate;out.textEdgeOverhang=textEdgeMaxOverhang;}
 }
 // A Split directly owning one side cannot be moved independently of its
 // opposite-side descendants. Sibling subtrees may have different depths.
 for(unsigned i=splitCount;sideProof&&i;--i){
  const uint8_t direct=splitDirect[i],all=uint8_t(direct|splitSubtree[i]);
  if(direct==3||(direct==1&&(all&2))||(direct==2&&(all&1))){if(proof)proof->conflict(i,splitParents[i],direct,splitSubtree[i],splitNodes[i],splitVptrs[i]);sideProof=false;}
  if(splitParents[i])splitSubtree[splitParents[i]]|=all;
 }
 out.independentSides=sideProof&&haveLeft&&haveRight&&!out.fullCanvas&&!out.flowLeaves;
 if(proof)proof->finish(haveLeft,haveRight,out.fullCanvas,out.flowLeaves);
 (void)stopAtDomains;return out;
}
// Diagnostic compatibility; layout admission always uses the fresh rectangles.
template<class Read> uint64_t topology(uint32_t root,uint32_t exe,Read& read,TopologyEvidence* evidence=nullptr)noexcept {
 const float parent[5]={-400,-300,800,600,1};const auto result=inspectLayout(root,exe,parent,read);if(evidence)*evidence=result.evidence;return result.signature;
}
}
