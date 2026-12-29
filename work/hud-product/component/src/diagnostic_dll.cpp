#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <d3d9.h>
#include <cmath>
#include "batch_observation.hpp"
#include "apply/apply_manager.hpp"
#include "diagnostic_api.hpp"
#include "transaction.hpp"
#include "preflight.hpp"
#include "product_binding.hpp"
#include "hud_monitor_product_binding.hpp"
#include "product_log_path.hpp"
#include "applied_position_log.hpp"
#include "device_trace.hpp"
#include "layout_sample_bucket.hpp"
#include "capture_scene.hpp"
#include "group_edge_runtime.hpp"
#include "leaf_layout.hpp"
#include "hud_layout_viewport.hpp"
#include "text_edge_context.hpp"
#include "wide_picture_context.hpp"
#include "wide_picture_diagnostic.hpp"
#include "wide_map_runtime_bridge.hpp"
#include "map_context_diag.hpp"
#include "wide_map_receipt.hpp"
#include "map_draw_evidence.hpp"
#include "wide_map_subtree/subtree_proof.hpp"
#include "side_picture_cluster_bridge.hpp"
#include "math/finite_float.hpp"
#include "map_companion.hpp"
#include "map_anchor_diagnostic.hpp"
#include "outboard_runtime_diagnostic.hpp"
#include "right_owner_diagnostic.hpp"
#include "deployment_draw_diagnostic.hpp"
#include "deployment_origin_diagnostic.hpp"
#include "deployment_cursor_phase.hpp"
#include "picture_draw_source.hpp"
#include "deployment_background.hpp"
#include "vehicle_hud_bindings.hpp"
#include "hud_scene_state.hpp"
#include "native_hud_show_draw.hpp"
#include "group_capture.hpp"
#include "root_draw_receipt.hpp"
static hudroot::Journal rootReceipt;
static huddeploymentorigin::Receipt deploymentOriginReceipt;
static phaseprobe::Probe deploymentCursorPhase;
static hudanchor::Runtime edgeGroups;
static hudcapture::Declaration drawDeclaration;
static hudlayout::Receipt layoutIntervals;
static hudlayout::SplitStack splitScopes;
#include "../abi/live_stubs.hpp"
#if !defined(_M_IX86)
#error x86 only
#endif
extern "C" {
volatile LONG HudStubActive=0;
DWORD ContinueSplitEntry=0,ContinueSplitExit=0;
DWORD ContinueEntry=0,ContinueSibling=0,ContinueEpilogue=0,ContinueDrawEnd=0;
DWORD ContinueSlow=0,ContinueUploadNull=0,ContinueUploadCopy=0;
}
static_assert(static_cast<unsigned>(hudapply::AdmissionReason::Count)==6,"Update separate reason histograms");
static_assert(static_cast<unsigned>(hudapply::ProtectionReason::Count)==18,"Update protection histogram");
// Read-only diagnostic DATA export: no new Config field or protocol-6 change.
extern "C" { __declspec(dllexport) hudmon::Page HudMonitorPageV1; __declspec(dllexport) hudmon::PageV2 HudMonitorPageV2; __declspec(dllexport) hudmon::PageV3 HudMonitorPageV3; }
static hudmon::Monitor runtimeMonitor;
// At most eight distinct original-VS/policy/map-scope/viewport receipts per process.
// Reuses BF2OE.HudProduct.log; no thread, per-frame I/O or new telemetry ABI.
static std::wstring appliedPositionLog;
struct AppliedKey {DWORD shader,kind,scope,width,height,group;};
static hudcapture::Window captureWindow;
static hudcapture::GroupCapture groupCapture;
static hudapply::PositionProbe groupProbe,groupSnapshots[hudcapture::GroupCapture::MaxSnapshots];
static unsigned groupSnapshotReceipts[hudcapture::GroupCapture::MaxSnapshots]{},groupSnapshotCount=0,groupReceipt=1000;
static hudreport::Context groupContext;
static bool groupDraw=false,groupScissorValid=false;static DWORD groupScissorEnabled=0;static RECT groupScissor{};
static hudcapture::Scene ReadCaptureScene(bool diagnosticHistory=true)noexcept;
static void RefreshCaptureScene();
static bool LayoutCaptureOpen(){return captureWindow.open(GetTickCount());}static bool nonMapBuckets[4]{};
static AppliedKey appliedKeys[2][4]{},lastAppliedKey{};static unsigned appliedCounts[2]{},appliedCount=0;
static hudapply::PositionProbe appliedProbe;
static hudreport::Clock::time_point appliedProbeStart;
static void ConfigureAppliedLog(HMODULE self)noexcept {
 try {wchar_t modulePath[32768];const DWORD n=GetModuleFileNameW(self,modulePath,32768);std::wstring directory;
  if(n&&n<32768)hud_product_log_path::product_paths(modulePath,directory,appliedPositionLog);
 }catch(...){appliedPositionLog.clear();}
}
static hudapply::PositionProbe* BeginAppliedProbe(DWORD shader,DWORD kind,DWORD scope,DWORD width,DWORD height){
 if(groupDraw){groupContext.kind=kind;groupContext.mapScope=scope;return &groupProbe;}

 const unsigned lane=scope?1:0; // reserve four Map receipts so startup GUI cannot consume them
 if(appliedPositionLog.empty()||appliedCounts[lane]>=4||!LayoutCaptureOpen())return nullptr;
 DWORD group=layoutIntervals.splitSize?layoutIntervals.splits[layoutIntervals.splitSize-1].node:0;
 if(!scope&&(kind==DWORD(hudapply::Kind::FullCanvas)||kind==DWORD(hudapply::Kind::OverscanCanvas)))return nullptr; // reserve outside-domain slot for custom GUI branches
 const unsigned bucket=scope?4:hudlayout::sampleBucket(layoutIntervals);
 if(!scope&&(bucket==4||nonMapBuckets[bucket]))return nullptr;
 for(unsigned i=0;scope&&i<appliedCounts[lane];++i){const auto& k=appliedKeys[lane][i];if(k.shader==shader&&k.kind==kind&&k.scope==scope&&k.width==width&&k.height==height&&k.group==group)return nullptr;}
 // The producer polls the scene. Recheck only when a new receipt is due.
 RefreshCaptureScene();
 if(!LayoutCaptureOpen())return nullptr;
 lastAppliedKey={shader,kind,scope,width,height,group};appliedKeys[lane][appliedCounts[lane]++]=lastAppliedKey;++appliedCount;
 if(!scope)nonMapBuckets[bucket]=true;
 appliedProbeStart=hudreport::Clock::now();
 appliedProbe=hudapply::PositionProbe{};return &appliedProbe;
}
static void RecordAppliedProbe(const hudapply::PositionProbe* probe,const hudapply::Outcome& outcome,const hudbatchmath::Source& source,const hud_batch::Draw& draw,uint64_t generation,uint32_t fieldMask){
 if(!probe)return;
 if(probe==&groupProbe)return; // whole-group writer emits once after draw handling
 const auto& identity=runtimeMonitor.data();const auto& key=lastAppliedKey;hudreport::Context c;
 c.pid=identity.pid;c.creation=(uint64_t(identity.creationHigh)<<32)|identity.creationLow;c.serial=appliedCount;
 c.declaration=drawDeclaration;c.captureScene=static_cast<uint32_t>(captureWindow.scene);
 c.kind=key.kind;c.mapScope=key.scope;c.width=key.width;c.height=key.height;c.nativeRows=hudmath::sourceRows(source.world,source.view,source.projection);
 c.drawOrdinal=uint32_t(identity.ordinaryDraws);c.generation=uint32_t(generation);c.quad=draw.quad;c.count=draw.count;c.fieldMask=fieldMask;
 c.layout=layoutIntervals.matches(generation,draw.quad,draw.count)?&layoutIntervals:nullptr;
 if(!hudreport::write(appliedPositionLog.c_str(),c,*probe,outcome,appliedProbeStart))appliedPositionLog.clear(); // reporting failure never changes the draw
}
static hud::Core state;
static hud_batch::Core batch;
static hudbatchmath::Emission emission;
// Process-lifetime static storage: constructors only, no runtime enable toggle.
static hudapply::Manager applyOff(false),applyOn(true);
static hudapply::Manager* applyManager=&applyOff;
static bool installModeSelected=false,correctiveRequested=false;
static volatile LONG stopRequested=0;
static hudgui::FastBatchReceipt fastPackets;
static uint64_t scopeSerial=0, scopeSerials[64]={};
static hud_api::Snapshot logData={};
static volatile LONG gate=0, authority=0, cacheLive=0, acquisitionFault=0, activeExports=0, setupGate=0;
// This component is MSVC x86 /volatile:ms: aligned LONG reads acquire and
// stores release. Gate acquisition and shared counters retain Interlocked RMW.
static DWORD owner=0, exeBase=0, rendererBase=0;
// Diagnostic-only: independent armed-player budget for each corner. The normal
// layout log can spend its node budget on unrelated menu/centre HUD branches.
// This gate does not grant layout authority or keep engine object pointers alive.
// CORNER_DIAGNOSTIC_GATE_BEGIN
struct CornerDiagnosticGate {
 struct Entry {uint32_t node=0,state=0;} entries[2][48]{};
 unsigned lines[2]{};
 bool take(uint32_t node,int side,uint32_t stateKey)noexcept {
  if(!node||(side!=-1&&side!=1))return false;
  const unsigned lane=side>0?1:0;if(lines[lane]>=96)return false;
  unsigned slot=0;while(slot<48&&entries[lane][slot].node&&entries[lane][slot].node!=node)++slot;
  if(slot==48||(entries[lane][slot].node&&entries[lane][slot].state==stateKey))return false;
  entries[lane][slot]={node,stateKey};++lines[lane];return true;
 }
};
// CORNER_DIAGNOSTIC_GATE_END
// Diagnostic-only selection for a complete outer right-corner Split. Keep an
// independent, bounded value history: the generic Runtime records can fill
// before the bottom HUD is reached. No pointer or observation grants drawing
// authority; the existing group receipt validates every captured batch.
// CORNER_GROUP_CAPTURE_GATE_BEGIN
struct CornerGroupCaptureGate {
 struct Entry {uint32_t node=0;float parent[4]{};unsigned stable=0;bool populated=false;} entries[16]{};
 static bool eligible(bool armed,bool inGame,bool passive,int corner,bool nested)noexcept {
  return armed&&inGame&&passive&&corner==1&&!nested;
 }
 static bool genericAllowed(bool rightSelected,unsigned groups,uint32_t elapsed)noexcept {
  return rightSelected||(!groups&&elapsed>=5000);
 }
 void observe(uint32_t node,const float* parent,unsigned vertices)noexcept {
  if(!node||!parent)return;
  unsigned slot=0;while(slot<16&&entries[slot].node&&entries[slot].node!=node)++slot;
  if(slot==16||(!entries[slot].node&&vertices<3))return;auto& e=entries[slot];
  const bool same=e.node==node&&!std::memcmp(e.parent,parent,sizeof e.parent);
  if(!same){e.node=node;std::memcpy(e.parent,parent,sizeof e.parent);e.stable=0;}
  else if(e.stable<2)++e.stable;
  e.populated=vertices>=3;
 }
 bool ready(uint32_t node,const float* parent)const noexcept {
  if(!node||!parent)return false;
  for(const auto& e:entries)if(e.node==node)return e.stable>=1&&e.populated&&!std::memcmp(e.parent,parent,sizeof e.parent);
  return false;
 }
};
// CORNER_GROUP_CAPTURE_GATE_END
static CornerGroupCaptureGate cornerGroupCaptureGate;
static bool rightCornerGroupSelected=false;
static hudoutboard::Trace outboardTrace;
static mapdiag::Capture mapContextDiag;
static mapreceipt::Book wideMapReceipts;
static mapreceipt::DrawEvidence mapDrawEvidence;
static mapreceipt::RetainedMapDraws retainedMapDraws;
static mapreceipt::DrawOrigin mapDrawCompanion,mapDrawMini;
static bool mapDrawCompanionRecorded=false,mapDrawMiniRecorded=false;
static uint64_t outboardDomainSerial=0,outboardDomainSerials[hudanchor::Runtime::Capacity]{};
static bool HasRightCornerSplitAncestor(unsigned count)noexcept {
 for(unsigned i=0;i<count;++i){const auto& ancestor=edgeGroups.frames[i];
  if(ancestor.inGame&&ancestor.kind==hudanchor::Runtime::FrameKind::Split&&
     hudanchor::cornerCanvasSide(ancestor.observed.parent)==1)return true;
 }
 return false;
}
struct RawRead { bool operator()(hud::U p,hud::U& v) {__try {v=*reinterpret_cast<volatile hud::U*>(p);return true;} __except(EXCEPTION_EXECUTE_HANDLER){return false;}} };
static uint32_t ResolveLensShowDraw(uint32_t game,uint32_t observed)noexcept {
 using Resolver=uintptr_t (__cdecl*)(uintptr_t,uintptr_t);
 // Look up a changed callback once per reader thread. An authenticated Lens
 // hook pins its own module before publishing the address into the slot.
 static thread_local uint32_t lastDraw=0;
 static thread_local Resolver resolve=nullptr;
 if(lastDraw!=observed){
  lastDraw=observed;
  const HMODULE lens=GetModuleHandleW(L"BF2OE.LensMVP.dll");
  HMODULE drawModule=nullptr;
  resolve=lens&&GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
      reinterpret_cast<LPCWSTR>(observed),&drawModule)&&drawModule==lens?
      reinterpret_cast<Resolver>(GetProcAddress(lens,"BF2OE_ResolveNativeHudShowDraw")):nullptr;
 }
 return resolve?uint32_t(resolve(game,observed)):0;
}
struct Read {
 bool operator()(hud::U p,hud::U& v) {
  if(!RawRead{}(p,v))return false;
  hudnative::normalizeShowDraw(exeBase,p,v,ResolveLensShowDraw);
  return true;
 }
};
// Group the three header loads, keeping external Show normalization outside SEH.
inline bool readHudOuterSibling(uint32_t node,Read& read,hudanchor::HudOuterSibling& link)noexcept {
 const uint32_t slot=exeBase+hudnative::ShowDrawSlotRva;
 if(node==slot||node+4==slot)return hudanchor::readHudOuterSibling<Read>(node,read,link);
 link={node,0,0,0,0};
 __try {
  link.vptr=*reinterpret_cast<volatile uint32_t*>(node);
  if(!link.vptr||link.vptr>UINT32_MAX-0x68u)return false;
  if(link.vptr+0x54u!=slot){
   link.draw=*reinterpret_cast<volatile uint32_t*>(link.vptr+0x54u);
   link.next=*reinterpret_cast<volatile uint32_t*>(node+4u);
   return true;
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 return read(slot,link.draw)&&read(node+4u,link.next);
}

static hudanchor::LeafLayouts leafLayouts;
static void PublishMonitor(DWORD tid) {
 runtimeMonitor.manager(applyManager->monitorStats(),applyManager->isQuarantined());
 if(acquisitionFault)runtimeMonitor.acquisitionFault();
 if(runtimeMonitor.clockNeeded())runtimeMonitor.publish(HudMonitorPageV1,HudMonitorPageV2,HudMonitorPageV3,GetTickCount(),tid,
     hudtx::GetStatus()->installed!=0,authority!=0);
}
static bool ReadWord(DWORD p,DWORD& v){hud::U x=0;RawRead r;if(!r(p,x))return false;v=x;return true;}
static void ReportRootScope(FILE* file,unsigned interval,const char* label,const hudroot::Scope& s)noexcept {
 const auto& id=runtimeMonitor.data();
 std::fprintf(file,"hud_root_scope/v1 session=%u_%llu batch=%u interval=%u scope=%s node=0x%08x frame=0x%08x kind=%u serial=%llu context=0x%08x contextRead=%u parentPointer=0x%08x parentRead=%u parent=%08x,%08x,%08x,%08x,%08x\n",
  id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rootReceipt.batches,interval,label,s.node,s.frame,s.kind,s.serial,s.context,unsigned(s.contextRead),s.parentPointer,unsigned(s.parentRead),s.parent[0],s.parent[1],s.parent[2],s.parent[3],s.parent[4]);
}
static void ReportRootReceipt(const char* event,const hud_batch::Draw* draw=nullptr,const hudapply::Outcome* outcome=nullptr)noexcept {
 if(!rootReceipt.active)return;
 const auto& id=runtimeMonitor.data();FILE* file=appliedPositionLog.empty()?nullptr:_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
 if(file){
  std::fprintf(file,"hud_root_batch/v1 session=%u_%llu batch=%u event=%s generation=%llu quad=0x%08x covered=%u snapshots=%u flags=0x%x uploadSeen=%u uploadCount=%u uploadFrame=0x%08x uploadAccepted=%u vertexReceiptMatched=%u finalCount=%u finalFrame=0x%08x finalValid=%u finalManager=0x%08x disposition=%u submitted=%u diagnosticOnly=1\n",
   id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rootReceipt.batches,event,rootReceipt.generation,rootReceipt.quad,rootReceipt.covered,rootReceipt.size,rootReceipt.flags,
   unsigned(rootReceipt.uploadSeen),rootReceipt.uploadCount,rootReceipt.uploadFrame,unsigned(rootReceipt.uploadSucceeded),unsigned(rootReceipt.vertexReceiptMatched),
   draw?draw->count:0,draw?draw->flushFrame:0,unsigned(draw&&draw->valid),draw?draw->owner.manager:0,outcome?unsigned(outcome->disposition):0,unsigned(outcome&&outcome->submitted));
  for(unsigned i=0;i<rootReceipt.size;++i){const auto& p=rootReceipt.producers[i];const auto& r=p.root;
   std::fprintf(file,"hud_root_producer/v1 session=%u_%llu batch=%u interval=%u generation=%llu quad=0x%08x first=%u count=%u thread=%u status=%u manager=0x%08x managerVptr=0x%08x system=0x%08x systemVptr=0x%08x systemCandidate=%u child=0x%08x childVptr=0x%08x slots50_54_58_6c=%08x,%08x,%08x,%08x frames=%u scopeHealthy=%u childMatches=%u pairedRootCandidate=%u currentIsChild=%u contextIsSystem=%u\n",
    id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rootReceipt.batches,i,rootReceipt.generation,rootReceipt.quad,p.first,p.count,p.thread,unsigned(r.status),r.manager,r.managerVptr,r.system,r.systemVptr,unsigned(r.systemCandidate),r.child,r.childVptr,r.slots[0],r.slots[1],r.slots[2],r.slots[3],
    p.activeFrames,unsigned(p.scopeHealthy),p.rootMatches,unsigned(p.pairedRoot),unsigned(p.currentIsChild),unsigned(p.contextIsSystem));
   const auto& stack=p.paintStack;
   std::fprintf(file,"hud_paint_ancestor/v1 session=%u_%llu batch=%u interval=%u thread=%u status=%u frames=%u rootFrame=0x%08x paintFrame=0x%08x system=0x%08x currentRoot=0x%08x rootAtEntryKnown=0 diagnosticOnly=1\n",
    id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rootReceipt.batches,i,p.thread,unsigned(stack.status),stack.frames,stack.frame,stack.paintFrame,stack.system,stack.currentRoot);
   ReportRootScope(file,i,"current",p.current);ReportRootScope(file,i,"childAncestor",p.rootScope);
  }
  std::fclose(file);
 }
 // A missing file, missing root or exhausted budget is diagnostic unknown only.
 rootReceipt.finish();
}
static bool ReadParentRect(DWORD p,float* parent)noexcept {
 __try {
  for(unsigned i=0;i<5;++i){const DWORD bits=*reinterpret_cast<volatile DWORD*>(p+4*i);std::memcpy(parent+i,&bits,4);}
  return true;
 } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static bool ReadByte(DWORD p,DWORD& v){__try {v=*reinterpret_cast<volatile BYTE*>(p);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static bool WriteStackWord(DWORD p,DWORD value)noexcept {
 __try {*reinterpret_cast<volatile DWORD*>(p)=value;return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static void GroupBoundary(bool begin,bool force=false)noexcept {
 if(!begin&&!groupCapture.ready()&&!force)return;
 const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
 if(file){std::fprintf(file,"hud_group_capture/v1 session=%u_%llu group=%u root=0x%08x frame=0x%08x event=%s produced=%u captured=%u draws=%u loggedVertices=%u complete=%u faults=0x%x\n",
  id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,groupCapture.serial,groupCapture.root,groupCapture.frame,begin?"begin":"end",groupCapture.produced,groupCapture.captured,groupCapture.draws,groupCapture.loggedVertices,unsigned(!begin&&groupCapture.complete()),groupCapture.faults);std::fclose(file);
 }else groupCapture.faults|=hudcapture::GroupCapture::Io;
 if(!begin)groupCapture.finish();
}
using MapScopeEvidence=hudanchor::MiniMapLayout;
static MapScopeEvidence ReadMapLayout(uint32_t node);
// Values in this log are native traversal observations only. They cannot be
// used to move a node, identify an asset, or claim a final submitted draw.
static void WriteOutboardRow(FILE* file,const hudoutboard::Row& row,const char* phase,unsigned attempt)noexcept {
 const auto& id=runtimeMonitor.data();
 std::fprintf(file,"hud_outboard_exit/v2 session=%u_%llu attempt=%u phase=%s domain=0x%08x domainFrame=0x%08x domainSerial=%llu node=0x%08x frame=0x%08x branch=0x%08x nameValid=%u name=%s kind=%u inGame=%u passive=%u owner=%u blocked=%u barrier=%u valid=%u fullCanvas=%u leaves=%u evidence=%u ownShift=%.4f inheritedShift=%.4f bounds=%.4f,%.4f,%.4f,%.4f finalDrawAssociated=0 diagnosticOnly=1\n",
  id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,attempt,phase,row.domain.node,row.domain.frame,row.domain.serial,row.node,row.frame,row.branch,row.nameValid,row.nameValid?row.name:"unknown",row.kind,row.inGame,row.passive,row.owner,row.blocked,row.barrier,
  row.valid,row.fullCanvas,row.leaves,row.evidence,row.ownShift,row.inheritedShift,row.bounds[0],row.bounds[1],row.bounds[2],row.bounds[3]);
}
static mapdiag::Context CaptureDiagContext(uint32_t frame)noexcept {
 Read read;const auto proof=hudtextedge::inspectContext(frame,read,exeBase);
 mapdiag::Context out;out.observed=1;out.clear=unsigned(proof.clear);out.reason=uint32_t(proof.reason);out.node=proof.node;out.count=proof.count;return out;
}
static bool CaptureDiagManager(uint32_t& manager,uint32_t& map)noexcept {
 Read read;return hudanchor::readHudMapOwner(exeBase,read,manager,map);
}
static mapreceipt::Key WideMapKey(unsigned i)noexcept {
 const auto& domain=edgeGroups.frames[i];
 return {domain.node,domain.frame,outboardDomainSerials[i]};
}
static mapreceipt::Current ReadWideMapCurrent(uint32_t mapNode,uint32_t frame,const float* parent)noexcept {
 mapreceipt::Current current;
 const auto map=ReadMapLayout(mapNode);
 if(map.node!=mapNode||map.mask!=12||map.side||!parent||!edgeGroups.viewport.valid||
    edgeGroups.broken||state.invalid||state.stopped||stopRequested||acquisitionFault)return current;
 current.map=mapNode;current.mask=map.mask;current.rect={map.rect[0],map.rect[1],map.rect[2],map.rect[3]};
 if(!CaptureDiagManager(current.manager,current.map)||current.map!=mapNode)return {};
 current.width=uint32_t(edgeGroups.viewport.width);current.height=uint32_t(edgeGroups.viewport.height);
 if(!mapreceipt::validRect(current))return {};
 Read read;
 const auto size=hudanchor::readHudLayoutViewport(exeBase,read);
 current.viewportFresh=size.width==current.width&&size.height==current.height;
 if(!current.viewportFresh)return {};
 current.tid=GetCurrentThreadId();
 current.healthy=!owner||owner==current.tid;
 const auto scene=ReadCaptureScene(false);
 current.scene=hudcapture::hasGameplayPlayer(scene);
 current.passive=current.scene&&hudanchor::readHudScene(exeBase,read)==hudanchor::HudScene::Passive;
 current.observedContextClear=current.passive&&hudtextedge::inspectContext(frame,read).clear;
 current.managerFresh=current.mapFresh=current.parentFresh=true;
 std::memcpy(current.parent,parent,sizeof current.parent);
 return current;
}
static mapreceipt::Scope ReadWideMapScope(unsigned i,uint32_t branch)noexcept {
 mapreceipt::Scope scope;
 const auto& domain=edgeGroups.frames[i];
 scope.key=WideMapKey(i);scope.branch=branch;
 scope.current=domain.domain&&domain.kind==hudanchor::Runtime::FrameKind::Split&&!edgeGroups.broken;
 scope.inGame=domain.inGame;scope.passive=domain.passiveAllowed;
 scope.unowned=!domain.owner&&!domain.argument&&!domain.shift;
 scope.unblocked=!domain.blocked;
 float parent[5];Read read;
 scope.parentFresh=scope.current&&scope.inGame&&scope.passive&&scope.unowned&&scope.unblocked&&
  hudnative::readOriginalHudParent(domain.frame,domain.sourceParent,domain.observed.parent,parent,read);
 if(scope.parentFresh)std::memcpy(scope.parent,parent,sizeof scope.parent);
 return scope;
}
static bool LiveMapReceiptScope(const mapreceipt::Entry& receipt)noexcept {
 if(edgeGroups.broken||edgeGroups.depth<2)return false;
 const auto& map=*edgeGroups.top();
 if(map.kind!=hudanchor::Runtime::FrameKind::Map||map.node!=receipt.map.map||map.frame!=receipt.mapFrame||
    map.shift||map.ownShift||map.argument)return false;
 for(unsigned i=edgeGroups.depth-1;i>0;--i)
  if(mapreceipt::same(WideMapKey(i-1),receipt.domain.key))
   return edgeGroups.frames[i].node==receipt.domain.branch;
 return false;
}
static void BeginWideMapReceipt(const hudanchor::Runtime::Frame& map)noexcept {
 if(!map.inGame||!map.passiveAllowed||map.shift||map.ownShift||map.argument||edgeGroups.depth<2)return;
 const auto current=ReadWideMapCurrent(map.node,map.frame,map.observed.parent);
 if(!mapreceipt::currentValid(current))return;
 unsigned domains=0;
 for(unsigned i=edgeGroups.depth-1;i>0&&domains<mapreceipt::Book::Capacity;--i){
  const auto& f=edgeGroups.frames[i-1];
  if(!f.inGame||!f.passiveAllowed||f.shift||f.owner||f.argument)break;
  if(f.domain){wideMapReceipts.open(ReadWideMapScope(i-1,edgeGroups.frames[i].node),current,map.frame);++domains;}
 }
}
static void BindWideMapReceipt(uint32_t tid,uint32_t node,uint32_t frame,uint64_t serial)noexcept {
 const auto* current=edgeGroups.top();
 if(!current||current->kind!=hudanchor::Runtime::FrameKind::Map)return;
 for(auto& entry:wideMapReceipts.entries)
  if(entry.phase==mapreceipt::Entry::Phase::Pending&&entry.map.map==node&&entry.mapFrame==frame)
   entry.bind(tid,node,frame,serial,LiveMapReceiptScope(entry)&&!state.invalid&&!state.stopped,true);
}
static void ObserveWideMapAppend(const MapScopeEvidence& map,const hud_batch::Production& packet,uint32_t tid)noexcept {
 if(map.mask!=12||!map.node||!state.depth||state.frames[state.depth-1].node!=map.node)return;
 for(auto& entry:wideMapReceipts.entries){
  if(entry.phase!=mapreceipt::Entry::Phase::Active||entry.appendCount||entry.map.map!=map.node||!LiveMapReceiptScope(entry))continue;
  const uint64_t serial=scopeSerials[state.depth-1];
  if(serial!=entry.scopeSerial||!packet.valid||!batch.batch.present||batch.batch.poisoned||
     batch.batch.quad!=packet.quad||batch.batch.thread!=tid||batch.batch.covered!=packet.count||
     (packet.delta!=3&&packet.delta!=6)||!packet.packet||uint64_t(packet.packet)+44*(packet.delta-1)+7>UINT32_MAX)continue;
  Read read;mapreceipt::Append a;
  a.domain=entry.domain.key;a.tid=tid;a.map=map.node;a.mapFrame=entry.mapFrame;a.scopeSerial=serial;
  a.generation=batch.batch.generation;a.quad=packet.quad;a.count=packet.count;a.delta=packet.delta;
  a.scopeCurrent=a.identityUnambiguous=a.packetValid=a.batchPresent=a.batchHealthy=a.batchCovered=a.mapUnshifted=true;
  a.packetReadable=true;
  for(unsigned i=0;i<packet.delta;++i)for(unsigned j=0;j<2;++j){
   uint32_t bits=0;
   if(!read(packet.packet+44*i+4*j,bits)){a.packetReadable=false;break;}
   std::memcpy(a.xy+2*i+j,&bits,4);
  }
  a.observedContextClear=hudtextedge::inspectContext(entry.mapFrame,read).clear;
  entry.append(a);
 }
}
static void SealWideMapReceipt(const hudanchor::Runtime::Frame& map)noexcept {
 if(!state.depth||state.frames[state.depth-1].node!=map.node)return;
 Read read;float parent[5];
 if(!hudnative::readOriginalHudParent(map.frame,map.sourceParent,map.observed.parent,parent,read))return;
 const auto current=ReadWideMapCurrent(map.node,map.frame,parent);
 for(auto& entry:wideMapReceipts.entries)
  if(entry.phase==mapreceipt::Entry::Phase::Active&&entry.map.map==map.node&&entry.mapFrame==map.frame)
   entry.seal(map.frame,scopeSerials[state.depth-1],current,LiveMapReceiptScope(entry),!map.shift&&!map.ownShift&&!map.argument);
}
static mapreceipt::DrawPath MapDrawPath(unsigned index)noexcept {
 return mapreceipt::captureDrawPath(edgeGroups.frames,outboardDomainSerials,edgeGroups.depth,index,
  uint32_t(hudanchor::Runtime::FrameKind::Split),uint32_t(hudanchor::TopologyFailure::Map));
}
static void BindOrdinaryMapDraw(const hudanchor::Runtime::Frame& frame,const MapScopeEvidence& mini,
 uint32_t manager,uint32_t roles,bool layoutUsesMap)noexcept {
 const bool companion=roles!=0;
 auto& origin=companion?mapDrawCompanion:mapDrawMini;
 if(origin.node||!mapDrawEvidence.wants(companion,true,roles)||appliedPositionLog.empty()||!LayoutCaptureOpen()||
    edgeGroups.depth<2||edgeGroups.broken||!frame.inGame||!frame.passiveAllowed||!frame.argument||!frame.ownShift||
    !mini.node||mini.mask!=12||!mini.side)return;
 if(!companion){
  if(frame.kind!=hudanchor::Runtime::FrameKind::Map||frame.node!=mini.node)return;
  Read isolated;uint32_t activeMap=0;
  if(!hudanchor::readHudMapOwner(exeBase,isolated,manager,activeMap)||activeMap!=mini.node)return;
  const auto current=ReadMapLayout(activeMap);
  if(current.side!=mini.side||!hudanchor::sameMiniMap(mini,current))return;
 }
 const auto path=MapDrawPath(edgeGroups.depth-1);
 if(!path.size||!manager)return;
 const auto& nearest=path.ancestors[0];
 origin={nearest.key,{},mini.node,nearest.branch,frame.node,frame.frame,companion,true,manager,roles,mini.side,
   frame.ownShift,{mini.rect[0],mini.rect[1],mini.rect[2],mini.rect[3]}};
 std::memcpy(origin.parent,frame.observed.parent,sizeof origin.parent);
 origin.layoutUsesMap=layoutUsesMap;
 origin.viewportWidth=uint32_t(edgeGroups.viewport.width);
 origin.viewportHeight=uint32_t(edgeGroups.viewport.height);
 (companion?mapDrawCompanionRecorded:mapDrawMiniRecorded)=false;
}
static mapreceipt::DrawOrigin WideMapDrawOrigin(const mapreceipt::Entry& entry,uint32_t node,uint32_t frame,
 bool companion)noexcept {
 const auto& map=entry.map;
 mapreceipt::DrawOrigin origin{entry.domain.key,entry.firstInside,map.map,entry.domain.branch,node,frame,companion};
 origin.manager=map.manager;origin.side=map.side;origin.rect=map.rect;
 origin.viewportWidth=map.width;origin.viewportHeight=map.height;origin.mapCall=entry.scopeSerial;
 origin.layoutUsesMap=true;std::memcpy(origin.parent,map.parent,sizeof origin.parent);
 return origin;
}
static bool SameOrdinaryDrawMap(const mapreceipt::DrawOrigin& origin,uint32_t producerManager)noexcept {
 if(origin.manager!=producerManager)return false;
 const auto& r=origin.rect;
 const MapScopeEvidence expected{12,origin.map,origin.side,{r.x,r.y,r.w,r.h}};
 Read isolated;return hudanchor::sameActiveMiniMap(exeBase,origin.manager,expected,isolated);
}
static bool RecordMapDrawInterval(mapreceipt::DrawOrigin& origin,const mapreceipt::PacketRange& range,
 unsigned scopeIndex,uint32_t tid)noexcept {
 const auto producer=hudroot::pairedProducerScope(edgeGroups,state,scopeSerials,tid);
 if(producer.serial){
  origin.producerScope={producer.node,producer.frame,producer.serial};
  origin.producerInside=producer.stackIndex>=scopeIndex;
  if(origin.ordinary&&!origin.companion&&producer.stackIndex==scopeIndex&&!producer.trailingSplit&&
     producer.node==origin.node&&producer.frame==origin.frame)origin.mapCall=producer.serial;
 }
 return mapDrawEvidence.record(origin,range,tid,fastPackets.mapPositionBits);
}
static void ObserveMapDrawEvidence(const MapScopeEvidence& map,const hud_batch::Production& packet,uint32_t tid)noexcept {
 const bool ordinaryMap=map.node&&map.mask==12&&map.node==mapDrawMini.node&&map.side==mapDrawMini.side&&
   !std::memcmp(map.rect,&mapDrawMini.rect,sizeof map.rect)&&!mapDrawMiniRecorded&&mapDrawEvidence.wants(false,true);
 const bool wideMap=map.node&&!map.side&&mapDrawEvidence.wants(false)&&mapDrawEvidence.wants(true);
 const bool companion=!map.node&&mapDrawCompanion.node&&mapDrawEvidence.wants(true,mapDrawCompanion.ordinary,mapDrawCompanion.roles)&&
   (!mapDrawCompanion.ordinary||!mapDrawCompanionRecorded);
 if((!ordinaryMap&&!wideMap&&!companion)||
    appliedPositionLog.empty()||!LayoutCaptureOpen()||!packet.valid||!packet.guiScope||packet.count<packet.delta||
    state.thread!=tid||edgeGroups.broken||!batch.batch.present||batch.batch.poisoned||batch.batch.quad!=packet.quad||
    batch.batch.thread!=tid||batch.batch.covered!=packet.count||!fastPackets.valid||
    fastPackets.generation!=batch.batch.generation||fastPackets.quad!=packet.quad||fastPackets.covered!=packet.count)return;
 const mapreceipt::PacketRange range{batch.batch.generation,packet.quad,packet.count-packet.delta,packet.delta};
 if(ordinaryMap){
  const auto* frame=edgeGroups.top();
  if(!frame||frame->kind!=hudanchor::Runtime::FrameKind::Map||frame->node!=mapDrawMini.node||frame->frame!=mapDrawMini.frame||
     !frame->argument||frame->ownShift!=mapDrawMini.appliedX)return;
  const auto path=MapDrawPath(edgeGroups.depth-1);
  if(!path.startsAt(mapDrawMini.domain,mapDrawMini.branch))return;
  if(!SameOrdinaryDrawMap(mapDrawMini,packet.producer.manager)){mapDrawMini={};return;}
  auto origin=mapDrawMini;origin.mapPacket=range;origin.path=path;
  mapDrawMiniRecorded=RecordMapDrawInterval(origin,range,edgeGroups.depth-1,tid);
 }else if(wideMap){
  for(const auto& entry:wideMapReceipts.entries){
   if(entry.phase!=mapreceipt::Entry::Phase::Active||!mapreceipt::samePacket(entry.firstInside,range)||
      !LiveMapReceiptScope(entry))continue;
   auto origin=WideMapDrawOrigin(entry,entry.map.map,entry.mapFrame,false);origin.path=MapDrawPath(edgeGroups.depth-1);
   RecordMapDrawInterval(origin,range,edgeGroups.depth-1,tid);
  }
 }else if(companion){
  for(unsigned i=1;i<edgeGroups.depth;++i){const auto& branch=edgeGroups.frames[i];
   if(branch.node!=mapDrawCompanion.node||branch.frame!=mapDrawCompanion.frame)continue;
   const auto path=MapDrawPath(i);
   if(mapDrawCompanion.ordinary){
    if(!branch.argument||branch.ownShift!=mapDrawCompanion.appliedX||
       !path.startsAt(mapDrawCompanion.domain,mapDrawCompanion.branch))break;
    if(!SameOrdinaryDrawMap(mapDrawCompanion,packet.producer.manager)){mapDrawCompanion={};break;}
   }else if(!branch.wideMapVeto||!mapreceipt::same(WideMapKey(i-1),mapDrawCompanion.domain))break;
   auto origin=mapDrawCompanion;origin.path=path;
   mapDrawCompanionRecorded=RecordMapDrawInterval(origin,range,i,tid);
   break;
  }
 }
}
static void WriteMapDrawEvidence(FILE* file,const mapreceipt::DrawInterval& interval,uint32_t thread,
 uint32_t batchCount,bool ticket,mapreceipt::DrawOutcome result,bool truncated)noexcept {
 const auto& id=runtimeMonitor.data();
  const auto& o=interval.origin;const auto& p=interval.packet;const auto& map=o.mapPacket;
  uint32_t rectBits[4];std::memcpy(rectBits,&o.rect,sizeof rectBits);
  std::fprintf(file,"hud_map_draw_evidence/v1 session=%u_%llu domain=%08x frame=%08x serial=%llu role=%s node=%08x nodeFrame=%08x map=%08x branch=%08x ordinary=%u manager=%08x roles=%u side=%d appliedX=%.4f rect=%.4f,%.4f,%.4f,%.4f parentBits=%08x,%08x,%08x,%08x,%08x layoutUsesMap=%u mapGeneration=%llu mapQuad=%08x mapFirst=%u mapCount=%u generation=%llu quad=%08x first=%u count=%u batchCount=%u xyzChecked=%u finalTicket=%u batchOutcome=%u truncated=%u diagnosticOnly=1 tid=%u pathEnd=%u pathCount=%u ancestors=",
   id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,o.domain.node,o.domain.frame,o.domain.serial,
   o.companion?"companion":"map",o.node,o.frame,o.map,o.branch,unsigned(o.ordinary),o.manager,o.roles,o.side,
   o.appliedX,o.rect.x,o.rect.y,o.rect.w,o.rect.h,o.parent[0],o.parent[1],o.parent[2],o.parent[3],o.parent[4],unsigned(o.layoutUsesMap),
   map.generation,map.quad,map.first,map.count,
   p.generation,p.quad,p.first,p.count,batchCount,unsigned(interval.xyzChecked),unsigned(ticket),unsigned(result),unsigned(truncated),
   thread,unsigned(o.path.end),o.path.size);
  if(!o.path.size)std::fputc('-',file);
  for(unsigned i=0;i<o.path.size;++i){const auto& a=o.path.ancestors[i];
   std::fprintf(file,"%s%08x:%08x:%llu:%08x",i?",":"",a.key.node,a.key.frame,a.key.serial,a.branch);
  }
  std::fprintf(file," rectBits=%08x,%08x,%08x,%08x viewport=%ux%u mapCall=%llu producerScope=%08x:%08x:%llu producerInside=%u\n",
   rectBits[0],rectBits[1],rectBits[2],rectBits[3],o.viewportWidth,o.viewportHeight,o.mapCall,
   o.producerScope.node,o.producerScope.frame,o.producerScope.serial,unsigned(o.producerInside));
}
static void ReportMapDrawEvidence(const hud_batch::Draw& draw,bool ticket,const hudapply::Outcome& outcome)noexcept {
 using mapreceipt::DrawOutcome;
 using Lane=mapreceipt::DrawSampleLane;
 if(!draw.ordinary||!mapDrawEvidence.matches(batch.batch.generation,draw.quad,draw.thread))return;
 DrawOutcome submitted=DrawOutcome::Unproven;
 if(!acquisitionFault&&outcome.submitted)
  submitted=SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&outcome.disposition==hudapply::Disposition::Submitted&&
    !applyManager->isQuarantined()?DrawOutcome::Corrected:DrawOutcome::CorrectionFailed;
 else if(!acquisitionFault&&outcome.disposition==hudapply::Disposition::NativeFallback&&applyManager->nativeFallbackSafe())
  submitted=DrawOutcome::NativePending;
 const bool finalTicket=ticket&&!acquisitionFault;
 FILE* file=nullptr;
 bool triedOpen=false;
 mapDrawEvidence.finish(batch.batch.generation,draw,finalTicket,submitted,[&](const auto& interval,DrawOutcome result)noexcept {
  if(interval.lane==Lane::WideMap){
   retainedMapDraws.store(interval,result,draw,finalTicket,mapDrawEvidence.truncated);
   return;
  }
  if(!triedOpen){
   triedOpen=true;
   if(!appliedPositionLog.empty())file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
  }
  if(!file)return;
  if(interval.lane==Lane::WideCompanion){
   auto* map=retainedMapDraws.find(interval.origin,draw.thread);
   if(map&&!map->reported&&mapDrawEvidence.wantsLane(Lane::WideMap)){
    WriteMapDrawEvidence(file,map->interval,map->thread,map->batchCount,map->ticket,map->outcome,map->truncated);
    map->reported=true;
    ++mapDrawEvidence.reported[unsigned(Lane::WideMap)];
   }
  }
  WriteMapDrawEvidence(file,interval,draw.thread,draw.count,finalTicket,result,mapDrawEvidence.truncated);
 },true);
 if(file)std::fclose(file);
}
static bool VerifyOutboardMapFrame(const mapreceipt::Current& current,const hudanchor::Runtime::Frame& candidate,
 const float* candidateParent)noexcept {
 if(!mapreceipt::outboardFrame(current,candidate.layout.group.bounds,candidate.ownShift))return false;
 // The native sibling chain can consume much of the x86 stack before this call.
 MEMORY_BASIC_INFORMATION stack;
 const auto here=reinterpret_cast<uintptr_t>(&stack);
 if(!VirtualQuery(&stack,&stack,sizeof stack)||!stack.AllocationBase||
    here<reinterpret_cast<uintptr_t>(stack.AllocationBase)+64u*1024u)return false;
 const auto crt=GetModuleHandleW(L"msvcr71.dll");
 const auto floor=crt?GetProcAddress(crt,"floor"):nullptr;
 const candidate_subtree::Hooks hooks{reinterpret_cast<DWORD>(&HudEntry),reinterpret_cast<DWORD>(&HudExit),
  reinterpret_cast<DWORD>(&HudSplitEntry),reinterpret_cast<DWORD>(&HudSplitExit),reinterpret_cast<DWORD>(floor),
  hudtx::GetStatus()->installed!=0};
 Read read;
 return candidate_subtree::inspect(candidate.node,exeBase,candidate.frame,candidateParent,
  hooks,float(current.width),float(current.height),candidate.ownShift,read).valid;
}
static bool PreserveObservedMap(const hudanchor::Runtime::Frame& domain,const hudanchor::Runtime::Frame& candidate,
 const float* domainParent,const float* candidateParent)noexcept {
 if(std::memcmp(domainParent,candidateParent,20))return false;
 const auto index=unsigned(&domain-edgeGroups.frames);
 const auto* entry=wideMapReceipts.find(WideMapKey(index));
 if(!entry||!entry->placementReady())return false;
 const auto current=ReadWideMapCurrent(entry->map.map,candidate.frame,candidateParent);
 const auto scope=ReadWideMapScope(index,candidate.node);
 // EdgeLayout has already proved this Split's bounds and clipped outward
 // proposal. An observed Map in the same traversal can veto that proposal
 // without interpreting the companion's own animation effects.
 if(!entry->matchesPlacement(scope,current)||!mapreceipt::outboardFrame(current,candidate.layout.group.bounds,candidate.ownShift))return false;
 const bool matched=entry->matchesPlacement(ReadWideMapScope(index,candidate.node),ReadWideMapCurrent(current.map,candidate.frame,candidateParent));
 if(matched&&entry->phase==mapreceipt::Entry::Phase::Ready&&!mapDrawCompanion.node&&mapDrawEvidence.wants(true)&&!appliedPositionLog.empty()&&LayoutCaptureOpen())
  mapDrawCompanion=WideMapDrawOrigin(*entry,candidate.node,candidate.frame,true);
 return matched;
}
static bool PreserveAuthoredMapFrame(const hudanchor::Runtime::Frame& domain,const hudanchor::Runtime::Frame& candidate,
 const float* domainParent,const float* candidateParent)noexcept {
 // This veto relies on the current candidate's own outboard pictures. The
 // outer tree may have changed draw order, so don't attach a packet receipt.
 if(std::memcmp(domainParent,candidateParent,20))return false;
 uint32_t manager=0,map=0;
 if(!CaptureDiagManager(manager,map)||!map)return false;
 const auto index=unsigned(&domain-edgeGroups.frames);
 const auto current=ReadWideMapCurrent(map,candidate.frame,candidateParent);
 const auto scope=ReadWideMapScope(index,candidate.node);
 if(current.manager!=manager||!mapreceipt::currentValid(current)||!mapreceipt::scopeValid(scope,current)||
    !VerifyOutboardMapFrame(current,candidate,candidateParent))return false;
 const auto after=ReadWideMapCurrent(map,candidate.frame,candidateParent);
 const auto nextScope=ReadWideMapScope(index,candidate.node);
 return mapreceipt::sameCurrent(current,after)&&mapreceipt::same(scope.key,nextScope.key)&&
  scope.branch==nextScope.branch&&mapreceipt::scopeValid(nextScope,after);
}
static bool MapDiagScopeCurrent()noexcept {
 return mapdiag::scopeCurrent(mapContextDiag,edgeGroups.frames,outboardDomainSerials,edgeGroups.depth,
  uint32_t(hudanchor::Runtime::FrameKind::Map),edgeGroups.broken);
}
static void BeginOutboardTrace(const MapScopeEvidence& map,uint32_t frame,const float* parent,bool parentValid)noexcept {
 if(!map.node||map.mask!=12||!LayoutCaptureOpen()||appliedPositionLog.empty())return;
 const uint32_t elapsed=DWORD(GetTickCount()-captureWindow.started);
 if(outboardTrace.active||outboardTrace.exhausted()||(outboardTrace.priorNode&&!outboardTrace.due(elapsed)))return;
 const double x=map.rect[0],y=map.rect[1],w=map.rect[2],h=map.rect[3];
 if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(w)||!std::isfinite(h)||
    !(w>0&&w<=400&&h>0&&h<=400)||!(x< -400||x+w>400))return;
 if(!outboardTrace.due(elapsed)){
  for(unsigned i=0;i<edgeGroups.depth;++i){
   const auto& domain=edgeGroups.frames[i];
   if(domain.domain&&domain.inGame&&domain.passiveAllowed&&domain.kind==hudanchor::Runtime::FrameKind::Split){
    outboardTrace.priorNode=domain.node;break;
   }
  }
  return;
 }
 Read read;const bool armed=ReadCaptureScene(false)==hudcapture::Scene::Armed;
 const bool passive=armed&&hudanchor::readHudScene(exeBase,read)==hudanchor::HudScene::Passive;
 const bool sameMap=passive&&hudanchor::sameMiniMap(map,ReadMapLayout(map.node));
 if(!hudoutboard::Trace::eligible(true,armed,passive,sameMap))return;
 hudoutboard::Scope scopes[hudoutboard::Trace::Scopes]{};unsigned n=0;
 for(unsigned i=edgeGroups.depth;i>0&&n<hudoutboard::Trace::Scopes;--i){const auto& f=edgeGroups.frames[i-1];
  if(f.domain&&f.inGame&&f.passiveAllowed&&f.kind==hudanchor::Runtime::FrameKind::Split&&f.node&&f.frame&&outboardDomainSerials[i-1])
   scopes[n++]={{f.node,f.frame,outboardDomainSerials[i-1]},i<edgeGroups.depth?edgeGroups.frames[i].node:map.node,true};
 }
 if(outboardTrace.begin(elapsed,map.node,map.rect,scopes,n)){
  mapdiag::Map observed;observed.map=map.node;observed.frame=frame;observed.tid=GetCurrentThreadId();observed.parentValid=unsigned(parentValid&&parent);
  observed.managerValid=unsigned(CaptureDiagManager(observed.manager,observed.managerMap));
  if(observed.parentValid)std::memcpy(observed.parent,parent,sizeof observed.parent);std::memcpy(observed.rect,map.rect,sizeof observed.rect);
  observed.context=CaptureDiagContext(frame);mapdiag::Scope recorded[mapdiag::Capture::MaxScopes]{};
  for(unsigned k=0;k<n;++k){recorded[k].key={scopes[k].key.node,scopes[k].key.frame,scopes[k].key.serial};recorded[k].branch=scopes[k].mapBranch;
   for(unsigned j=0;j<edgeGroups.depth;++j){const auto& d=edgeGroups.frames[j];
    if(d.node==recorded[k].key.node&&d.frame==recorded[k].key.frame&&outboardDomainSerials[j]==recorded[k].key.serial){
     Read isolated;recorded[k].parentValid=unsigned(hudnative::readOriginalHudParent(d.frame,d.sourceParent,d.observed.parent,recorded[k].parent,isolated));break;}}
  }
  mapContextDiag.begin(outboardTrace.attempts,observed,recorded,n);
 }
}
static void ObserveOutboardExit(const hudanchor::Runtime::Frame& leaving,float appliedShift)noexcept {
 if(!LayoutCaptureOpen()){outboardTrace.abandon();mapContextDiag.clear();return;}
 if(!leaving.inGame||!leaving.passiveAllowed||(leaving.kind!=hudanchor::Runtime::FrameKind::Split&&leaving.kind!=hudanchor::Runtime::FrameKind::Transform))return;
 if(leaving.domain&&edgeGroups.depth)outboardTrace.closePrior(outboardDomainSerials[edgeGroups.depth-1]);
 if(!outboardTrace.wantsExit())return;
 // Split +0xc / Transform +0x24 are names only for their exact stock classes. Read a bounded
 // copy while this callback's node is live; no name controls placement.
 char name[48]{};bool named=false;Read read;uint32_t v=0,p=0;
 const uint32_t nameOffset=leaving.kind==hudanchor::Runtime::FrameKind::Split?12u:0x24u;
 const uint32_t expectedVptr=exeBase+(leaving.kind==hudanchor::Runtime::FrameKind::Split?0x5377d0u:0x535ec8u);
 if(leaving.node<=UINT32_MAX-nameOffset-3&&read(leaving.node,v)&&v==expectedVptr&&read(leaving.node+nameOffset,p)&&p&&p<=UINT32_MAX-47){
  for(unsigned off=0;off<48&&!named;off+=4){uint32_t word=0;if(!read(p+off,word))break;
   for(unsigned j=0;j<4;++j){const unsigned c=(word>>(8*j))&255u;if(!c){named=true;break;}name[off+j]=(c>32&&c<127)?char(c):'_';}
  }
 }
 for(unsigned i=0;i<edgeGroups.depth;++i){const auto& d=edgeGroups.frames[i];
  if(!d.domain||!d.inGame||!d.passiveAllowed||d.kind!=hudanchor::Runtime::FrameKind::Split||!outboardDomainSerials[i])continue;
  hudoutboard::Row row;row.domain={d.node,d.frame,outboardDomainSerials[i]};row.node=leaving.node;row.frame=leaving.frame;
  row.branch=i+1<edgeGroups.depth?edgeGroups.frames[i+1].node:leaving.node;row.kind=uint32_t(leaving.kind);
  row.inGame=unsigned(leaving.inGame);row.passive=unsigned(leaving.passiveAllowed);row.owner=unsigned(leaving.owner);
  row.blocked=unsigned(leaving.blocked);row.barrier=uint32_t(leaving.barrierReason);row.valid=unsigned(leaving.layout.valid);row.fullCanvas=unsigned(leaving.layout.fullCanvas);
  row.nameValid=unsigned(named);if(named)std::memcpy(row.name,name,sizeof name);
  row.leaves=leaving.layout.leaves;row.evidence=uint32_t(leaving.layout.evidence.reason);
  row.ownShift=appliedShift;row.inheritedShift=leaving.shift;
  row.bounds[0]=leaving.layout.group.bounds.left;row.bounds[1]=leaving.layout.group.bounds.top;
  row.bounds[2]=leaving.layout.group.bounds.right;row.bounds[3]=leaving.layout.group.bounds.bottom;
  if(outboardTrace.active)outboardTrace.append(row);else outboardTrace.observe(row);
 }
 if(leaving.domain&&edgeGroups.depth)mapContextDiag.close({leaving.node,leaving.frame,outboardDomainSerials[edgeGroups.depth-1]});
 if(outboardTrace.active&&leaving.domain&&edgeGroups.depth){bool visible=false;
  if(outboardTrace.finishIfLast({leaving.node,leaving.frame,outboardDomainSerials[edgeGroups.depth-1]},visible)){
   Read finishRead;const bool passive=ReadCaptureScene(false)==hudcapture::Scene::Armed&&hudanchor::readHudScene(exeBase,finishRead)==hudanchor::HudScene::Passive;
   bool written=false;FILE* file=passive?_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO):nullptr;
   if(file){const auto& id=runtimeMonitor.data();
    std::fprintf(file,"hud_outboard_attempt/v2 session=%u_%llu attempt=%u trace=%u elapsedMs=%u map=0x%08x rect=%.4f,%.4f,%.4f,%.4f scopes=%u rows=%u overflow=%u ringOverwrites=%u visibleNearby=%u finalDrawAssociated=0 diagnosticOnly=1\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,outboardTrace.attempts,outboardTrace.traces+unsigned(visible),outboardTrace.attemptElapsed,outboardTrace.miniNode,
      outboardTrace.miniRect[0],outboardTrace.miniRect[1],outboardTrace.miniRect[2],outboardTrace.miniRect[3],outboardTrace.scopeCount,outboardTrace.rowCount,outboardTrace.rowOverflow,outboardTrace.overwrites,unsigned(visible));
    if(visible){for(unsigned i=0;i<outboardTrace.scopeCount;++i){const auto& s=outboardTrace.scopes[i];
      std::fprintf(file,"hud_outboard_scope/v2 session=%u_%llu attempt=%u index=%u domain=0x%08x domainFrame=0x%08x domainSerial=%llu mapBranch=0x%08x diagnosticOnly=1\n",
       id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,outboardTrace.attempts,i,s.key.node,s.key.frame,s.key.serial,s.mapBranch);}
     for(unsigned i=0;i<outboardTrace.rowCount;++i){const auto& saved=outboardTrace.rows[i];WriteOutboardRow(file,saved.row,saved.prior?"prior":"post",outboardTrace.attempts);}}
    written=std::ferror(file)==0;written=(std::fclose(file)==0)&&written;
   }
   outboardTrace.finish(visible&&written);
  }
 }
}
// Read-only, bounded inspection of a current same-domain candidate. It neither
// modifies the production reader nor authorizes a placement decision.
static void CaptureMapCandidate(const hudanchor::Runtime::Frame& candidate)noexcept {
 if(!mapContextDiag.active||appliedPositionLog.empty()||!edgeGroups.depth)return;
 uint32_t branch=0;const auto* domain=edgeGroups.wideMapCandidateDomain(branch);if(!domain||domain<edgeGroups.frames||domain>=edgeGroups.frames+edgeGroups.depth)return;
 const unsigned index=unsigned(domain-edgeGroups.frames);mapdiag::Candidate c;
 c.domain={domain->node,domain->frame,outboardDomainSerials[index]};c.node=candidate.node;c.frame=candidate.frame;c.branch=branch;c.tid=GetCurrentThreadId();
 const auto* mapScope=mapContextDiag.matched(c);if(!mapScope)return;
 c.managerValid=unsigned(CaptureDiagManager(c.manager,c.managerMap));
 c.context=CaptureDiagContext(candidate.frame);Read original;
 c.parentValid=unsigned(hudnative::readOriginalHudParent(candidate.frame,candidate.sourceParent,candidate.observed.parent,c.parent,original));
 c.layoutValid=unsigned(candidate.layout.valid);const auto& b=candidate.layout.group.bounds;
 c.bounds[0]=b.left;c.bounds[1]=b.top;c.bounds[2]=b.right;c.bounds[3]=b.bottom;
 if(c.parentValid){
  Read layoutSource;hudanchor::CompanionRead<Read> boundedLayout{layoutSource};hudanchor::LayoutVisitBudget layoutBudget;layoutBudget.limit=512;
  const auto fresh=hudanchor::inspectLayout(candidate.node,exeBase,c.parent,boundedLayout,&layoutBudget,true,candidate.weaponGuiSelector);
  c.freshEqual=unsigned(fresh.valid&&!fresh.fullCanvas&&!fresh.flowLeaves&&!fresh.anyWeaponGui&&fresh.leaves==candidate.layout.leaves&&
   fresh.barLeaves==candidate.layout.barLeaves&&fresh.pictureLeaves==candidate.layout.pictureLeaves&&
   !std::memcmp(&fresh.group.bounds,&candidate.layout.group.bounds,sizeof(hudanchor::Bounds)));
  c.freshReason=uint32_t(fresh.evidence.reason);c.freshBudgetFailure=uint32_t(layoutBudget.failure);c.freshReadFailed=unsigned(boundedLayout.failed);
  c.freshReadLimited=unsigned(boundedLayout.limited);c.freshVisited=layoutBudget.count;
  Read treeSource;hudanchor::CompanionRead<Read> boundedTree{treeSource};hudanchor::LayoutVisitBudget treeBudget;treeBudget.limit=512;hudanchor::WideMapEvidence why{};
  c.treeAttempted=1;c.treeClear=unsigned(hudanchor::wideGuardNoEffects(candidate.node,exeBase,c.parent,boundedTree,treeBudget,&why));
  c.treeReason=uint32_t(why.reason);c.treeNode=why.node;c.treeReads=boundedTree.reads;c.treeVisited=treeBudget.count;c.treeBudgetFailure=uint32_t(treeBudget.failure);
  c.readFailed=unsigned(boundedTree.failed);c.readLimited=unsigned(boundedTree.limited);
 }
 const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
 if(file){const auto& m=mapContextDiag.map;const auto& a=mapContextDiag.first;
  uint32_t mapWord=0,domainWord=0,candidateWord=0;std::memcpy(&mapWord,m.parent+4,4);std::memcpy(&domainWord,mapScope->parent+4,4);std::memcpy(&candidateWord,c.parent+4,4);
  const int written=std::fprintf(file,"hud_map_context_diag/v1 session=%u_%llu attempt=%u domain=%08x domainFrame=%08x domainSerial=%llu map=%08x mapFrame=%08x mapBranch=%08x mapManager=%u,%08x,%08x candidate=%08x candidateFrame=%08x candidateBranch=%08x candidateManager=%u,%08x,%08x tid=%u mapParentValid=%u mapParent=%.4f,%.4f,%.4f,%.4f,%08x domainParentValid=%u domainParent=%.4f,%.4f,%.4f,%.4f,%08x candidateParentValid=%u candidateParent=%.4f,%.4f,%.4f,%.4f,%08x rect=%.4f,%.4f,%.4f,%.4f bounds=%.4f,%.4f,%.4f,%.4f mapContext=%u,%u,%u,%08x,%u candidateContext=%u,%u,%u,%08x,%u layoutValid=%u freshEqual=%u freshReason=%u freshBudgetFailure=%u freshReadFailed=%u freshReadLimited=%u freshVisited=%u treeAttempted=%u treeClear=%u treeReason=%u treeNode=%08x treeReads=%u treeVisited=%u treeBudgetFailure=%u readFailed=%u readLimited=%u appends=%u appendOverflow=%u firstGeneration=%llu firstCount=%u firstDelta=%u firstQuad=%08x firstMask=%u firstXY=%08x,%08x packetReadable=%u nearestFrame=%08x nearestKind=%u nearestContext=%u,%u,%u,%08x,%u effectContextCoverage=unknown finalDraw=unknown diagnosticOnly=1\n",
   id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,mapContextDiag.attempt,c.domain.node,c.domain.frame,c.domain.serial,m.map,m.frame,mapScope->branch,m.managerValid,m.manager,m.managerMap,c.node,c.frame,c.branch,c.managerValid,c.manager,c.managerMap,c.tid,
   m.parentValid,m.parent[0],m.parent[1],m.parent[2],m.parent[3],mapWord,mapScope->parentValid,mapScope->parent[0],mapScope->parent[1],mapScope->parent[2],mapScope->parent[3],domainWord,
   c.parentValid,c.parent[0],c.parent[1],c.parent[2],c.parent[3],candidateWord,m.rect[0],m.rect[1],m.rect[2],m.rect[3],c.bounds[0],c.bounds[1],c.bounds[2],c.bounds[3],
   m.context.observed,m.context.clear,m.context.reason,m.context.node,m.context.count,c.context.observed,c.context.clear,c.context.reason,c.context.node,c.context.count,
   c.layoutValid,c.freshEqual,c.freshReason,c.freshBudgetFailure,c.freshReadFailed,c.freshReadLimited,c.freshVisited,c.treeAttempted,c.treeClear,c.treeReason,c.treeNode,c.treeReads,c.treeVisited,c.treeBudgetFailure,c.readFailed,c.readLimited,mapContextDiag.appends,unsigned(mapContextDiag.overflow),
   a.generation,a.count,a.delta,a.quad,a.mask,a.firstX,a.firstY,a.packetReadable,a.nearestFrame,a.nearestKind,a.nearestContext.observed,a.nearestContext.clear,a.nearestContext.reason,a.nearestContext.node,a.nearestContext.count);
  const bool writeOk=written>0&&!std::ferror(file);const int closed=std::fclose(file);
  mapContextDiag.finishIo(writeOk&&closed==0);return;
 }
 mapContextDiag.finishIo(false);
}
// A direct canvas is a Transform and one Picture. Neither may consume the
// Lens Show dispatch slot. Keep this protected walk free of external calls.
struct CanvasWord {
 bool operator()(uint32_t address,uint32_t& value)const noexcept {
  if(address==exeBase+hudnative::ShowDrawSlotRva)return false;
  value=*reinterpret_cast<volatile uint32_t*>(address);
  return true;
 }
};
static bool DirectCanvasPicture(uint32_t node,uint32_t frame,bool allowOverscan)noexcept {
 CanvasWord read;
 __try {return hudpicturesource::isDirectCanvasPicture(exeBase,node,frame,read,allowOverscan);}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static unsigned lowerLeftSamples=0;
static bool WantsLowerLeft(const hudanchor::Runtime::Frame& frame)noexcept {
 if(!frame.inGame||!frame.passiveAllowed||lowerLeftSamples>=24||appliedPositionLog.empty())return false;
 const auto& b=frame.layout.group.bounds;
 const auto& p=frame.observed.parent;
 return (b.left<-200&&b.right<=80&&b.top>=200&&b.bottom>b.top)||
        (p[0]<-200&&p[1]>=200&&p[1]<310&&p[2]>0&&p[3]>0);
}
// Keep both native callbacks paired. Ordinary unmodified Transform exits
// need the runtime pop, but no full layout/receipt teardown.
static bool TryPlainTransformExit(const HudSavedFrame* f)noexcept {
 using Kind=hudanchor::Runtime::FrameKind;
 const auto* top=edgeGroups.top();
 if(!top||edgeGroups.broken||top->kind!=Kind::Transform||top->node!=f->esi||top->frame!=f->ebp||
    top->argument||top->domain||outboardTrace.wantsExit()||mapDrawCompanion.node==top->node||
    mapDrawMini.node==top->node||WantsLowerLeft(*top))return false;
 edgeGroups.leave(f->esi,f->ebp,Kind::Transform);
 return true;
}
static void EdgeLayout(const HudSavedFrame* f,bool entering,bool enabled,hudanchor::Runtime::FrameKind kind)noexcept {
 Read read;
 if(entering){
  uint32_t pointer=0;float parent[5]{};
  const bool valid=hudnative::readParentAddress(f->ebp,read,pointer)&&ReadParentRect(pointer,parent)&&hudnative::finiteRect(parent);
  if(kind==hudanchor::Runtime::FrameKind::Split&&groupCapture.active&&(!LayoutCaptureOpen()||(groupCapture.closed&&groupCapture.root==f->esi))){groupCapture.abandon();GroupBoundary(false,true);}
  // Prioritize one populated outer right-corner group using fresh rectangle
  // observations, even when an ancestor blocks correction. After five seconds
  // or one such group, retain the older generic bottom-layer capture route.
  if(kind==hudanchor::Runtime::FrameKind::Split&&enabled&&valid&&groupCapture.available(f->esi)&&LayoutCaptureOpen()){
   const auto* prior=edgeGroups.top();
   const bool right=CornerGroupCaptureGate::eligible(true,prior&&prior->inGame,prior&&prior->passiveAllowed,
     hudanchor::cornerCanvasSide(parent),HasRightCornerSplitAncestor(edgeGroups.depth));
   const bool rightReady=right&&hudanchor::isNativeHudSplit(f->esi,exeBase,read)&&cornerGroupCaptureGate.ready(f->esi,parent);
   const bool genericReady=CornerGroupCaptureGate::genericAllowed(rightCornerGroupSelected,groupCapture.groups,DWORD(GetTickCount()-captureWindow.started))&&
     edgeGroups.depth==1&&parent[1]>=150&&parent[1]<=300&&parent[2]>0&&parent[2]<=800&&parent[3]>0&&parent[3]<=150&&
     edgeGroups.captureReady(f->esi,parent);
   if((rightReady||genericReady)&&groupCapture.begin(f->esi,f->ebp)){
    if(right)rightCornerGroupSelected=true;GroupBoundary(true);
   }
  }
  const auto* ancestor=edgeGroups.top();
  // A current native child dispatcher starts an observed canvas. Its optional
  // resource name supplies no domain or side authority. A local-player scene
  // and the current deployment state keep menu-only dispatchers out; neither
  // an empty hook stack nor the diagnostic capture window proves gameplay.
  const bool inGameRoot=kind==hudanchor::Runtime::FrameKind::Split&&
    (!ancestor||!ancestor->inGame)&&hudanchor::isNativeHudSplit(f->esi,exeBase,read);
  bool passiveAllowed=true;
  if(inGameRoot){
   const auto scene=enabled&&valid?ReadCaptureScene(false):hudcapture::Scene::Unknown;
   passiveAllowed=hudcapture::hasGameplayPlayer(scene)&&
     hudanchor::readHudScene(exeBase,read)==hudanchor::HudScene::Passive;
  }
  const bool sameScreen=edgeGroups.selectViewport(inGameRoot,[&](float& w,float& h)noexcept {
   const auto size=hudanchor::readHudLayoutViewport(exeBase,read);
   if(!size.valid())return false;
   w=float(size.width);h=float(size.height);return true;
  });
  const float width=edgeGroups.viewportScoped?edgeGroups.viewport.width:edgeGroups.width;
  const float height=edgeGroups.viewportScoped?edgeGroups.viewport.height:edgeGroups.height;
  auto passiveViewportCurrent=[&](bool requirePlayerScene)noexcept {
   if(stopRequested||acquisitionFault||state.invalid||edgeGroups.broken||(owner&&owner!=GetCurrentThreadId()))return false;
   if(requirePlayerScene&&!hudcapture::hasGameplayPlayer(ReadCaptureScene(false)))return false;
   if(hudanchor::readHudScene(exeBase,read)!=hudanchor::HudScene::Passive)return false;
   const auto size=hudanchor::readHudLayoutViewport(exeBase,read);
   return size.valid()&&float(size.width)==width&&float(size.height)==height;
  };
  auto freshPassiveViewport=[&]()noexcept {return passiveViewportCurrent(true);};
  const uint32_t weaponGuiSelector=ancestor&&ancestor->inGame?ancestor->weaponGuiSelector:
    enabled&&valid&&sameScreen&&inGameRoot&&passiveAllowed?hudanchor::readWeaponGuiSelector(exeBase,read):0;
  bool deploymentCorner=false,deploymentSight=false;
  bool deploymentHudBackground=ancestor&&ancestor->deploymentHudBackground;
  if(enabled&&valid&&sameScreen&&kind==hudanchor::Runtime::FrameKind::Split&&
     ((inGameRoot&&!passiveAllowed)||(ancestor&&ancestor->inGame&&!ancestor->passiveAllowed&&
       ancestor->barrierReason==hudanchor::TopologyFailure::InteractionScene))){
   Read isolated;
   const auto scene=hudanchor::readHudSceneState(exeBase,isolated);
   if(scene.scene==hudanchor::HudScene::Deployment){
    deploymentCorner=hudbackground::isBottomCarrier(parent)&&hudbackground::isIngameHudSplit(f->esi,exeBase,scene,isolated);
    deploymentHudBackground=deploymentHudBackground||deploymentCorner;
    if((!ancestor||!ancestor->deploymentSight)&&hudnative::isCenteredCanvas(parent)){
     const auto selector=hudanchor::readWeaponGuiSelector(exeBase,isolated);
     deploymentSight=selector&&hudbackground::isWeaponHudSplit(f->esi,exeBase,selector,isolated);
    }
   }
  }
  const bool vehicleFrame=enabled&&valid&&sameScreen&&kind==hudanchor::Runtime::FrameKind::Transform&&
    edgeGroups.viewport.edge>0.f&&ancestor&&ancestor->inGame&&!ancestor->owner&&
    (!ancestor->blocked||ancestor->barrierReason==hudanchor::TopologyFailure::InteractionScene);
  const int armorSide=vehicleFrame?ancestor->armorPanel.sideFor(f->esi):0;
  hudvehicle::ArmorPanel armorPanel{};
  uint32_t armorSelector=0;
  if(enabled&&valid&&sameScreen&&kind==hudanchor::Runtime::FrameKind::Split&&ancestor&&ancestor->inGame&&
     edgeGroups.viewport.edge>0.f&&!ancestor->owner&&((!ancestor->blocked&&ancestor->passiveAllowed)||
       (deploymentHudBackground&&ancestor->barrierReason==hudanchor::TopologyFailure::InteractionScene))&&
     hudbackground::isBottomCarrier(parent)){
   Read isolated;
   armorSelector=weaponGuiSelector?weaponGuiSelector:hudanchor::readWeaponGuiSelector(exeBase,isolated);
   if(armorSelector&&armorSelector<=UINT32_MAX-hudvehicle::ArmorFromSelector)
    armorPanel=hudvehicle::inspectArmorPanel(f->esi,exeBase,parent,armorSelector+hudvehicle::ArmorFromSelector,isolated);
  }
  uint32_t passengerSelector=0;
  if(vehicleFrame&&hudnative::isCenteredCanvas(parent)){
   Read isolated;
   hudnative::Rect local;
   if(hudnative::readTransformRect(f->esi,isolated,local)&&local.y>=400.f&&local.y<=600.f&&
      local.w>0.f&&local.w<=320.f&&local.h>0.f&&local.h<=200.f)
    passengerSelector=hudvehicle::passengerRosterSelector(f->esi,exeBase,isolated);
  }
  auto map=kind==hudanchor::Runtime::FrameKind::Transform?ReadMapLayout(f->esi):MapScopeEvidence{};
  if(map.node)kind=hudanchor::Runtime::FrameKind::Map;
  if(enabled&&valid&&sameScreen&&map.mask==12&&!map.side)BeginOutboardTrace(map,f->ebp,parent,valid);
  if(enabled&&valid&&sameScreen&&map.mask==12&&!map.side){
   uint32_t branch=0;const auto* domain=edgeGroups.companionDomain(map.node,branch);float original[5]{};
   if(domain&&hudnative::readOriginalHudParent(domain->frame,domain->sourceParent,domain->observed.parent,original,read)){
    const auto companion=hudanchor::findMiniMapCompanion(domain->node,branch,map,original,parent,exeBase,float(width),float(height),read);
    if(companion.side&&hudnative::sameOriginalHudParent(domain->frame,domain->sourceParent,original,read)&&
       hudnative::sameOriginalHudParent(f->ebp,pointer,parent,read))map.side=companion.side;
   }
  }
  // The proof is collected in the same fresh traversal as the placement
  // decision, and only while the armed gameplay diagnostic window is open.
  static hudfirstblock::Recorder firstBlockRecorder;
  static hudfirstblock::Recorder firstCanvasRecorder;
  // A small independent read budget observes only an already identified
  // ShowFade refusal. It cannot affect the live layout reader or placement.
  static unsigned wideFadeBudget=4;
  const bool diagnosticTraversal=captureWindow.armed&&enabled&&valid&&sameScreen&&ancestor&&ancestor->inGame&&
    ancestor->passiveAllowed&&!ancestor->owner&&!ancestor->blocked;
  const bool wantsFirstBlock=diagnosticTraversal&&
    (firstBlockRecorder.emitted<hudfirstblock::kMaxRecords||firstCanvasRecorder.emitted<8)&&LayoutCaptureOpen();
  const bool wantsWideFade=diagnosticTraversal&&wideFadeBudget&&kind==hudanchor::Runtime::FrameKind::Transform;
  const bool observeFirstBlock=wantsFirstBlock&&!appliedPositionLog.empty();
  const bool observeWideFade=wantsWideFade&&!appliedPositionLog.empty();
  hudfirstblock::SideProof firstBlockProof;
  hudanchor::TreeLayout layout;
  // Optional first-failure evidence comes from this exact layout traversal;
  // no second scan or cross-frame node lookup is used. Restrict preparation
  // to the already armed game session and native Transform candidates.
  hudtextedge::Evidence textEdgeEvidence;
  const bool observeTextEdge=captureWindow.armed&&kind==hudanchor::Runtime::FrameKind::Transform;
  // EdgeLayout runs under the serialized callback gate. Only capture()
  // populates the large evidence array and resets it before use.
  static widefade::Evidence wideFadeEvidence;
  wideFadeEvidence.status=widefade::Status::NotCaptured;
  Read wideFadeRead;
  auto fadeScene=[]()noexcept{return hudcapture::isAlive(ReadCaptureScene(false));};
  if(!enabled)layout.evidence.reason=hudanchor::TopologyFailure::Disabled;
  else if(!valid)layout.evidence.reason=hudanchor::TopologyFailure::Parent;
  else if(!sameScreen)layout.evidence.reason=hudanchor::TopologyFailure::Screen;
  else if(kind==hudanchor::Runtime::FrameKind::Map)layout.evidence.reason=map.mask?hudanchor::TopologyFailure::Map:hudanchor::TopologyFailure::Callback;
  else if(deploymentCorner||passengerSelector||armorSide||(!inGameRoot&&ancestor&&ancestor->inGame&&!ancestor->owner&&
          (!ancestor->blocked||ancestor->barrierReason==hudanchor::TopologyFailure::Map||
           (weaponGuiSelector&&!ancestor->weaponGui&&ancestor->barrierReason==hudanchor::TopologyFailure::None)))){
   bool safeSeatBounds=false;
   if(((kind==hudanchor::Runtime::FrameKind::Transform&&ancestor->passiveAllowed&&!ancestor->blocked)||deploymentCorner)&&
      width>0&&height>0&&f->ebp>=0x14){
    float composed[5]{};
    Read isolated;
    const bool corner=deploymentCorner||(ReadParentRect(f->ebp-0x14,composed)&&hudanchor::cornerCanvasSide(composed)!=0);
    if(corner)safeSeatBounds=hudtextedge::inspectContext(f->ebp,isolated,exeBase,true).clear;
   }
   const bool passiveTransform=kind==hudanchor::Runtime::FrameKind::Transform&&ancestor&&
       ancestor->passiveAllowed&&!ancestor->owner&&!ancestor->blocked;
   auto* edge=observeTextEdge?&textEdgeEvidence:nullptr;
   auto* fade=observeWideFade?&wideFadeEvidence:nullptr;
   auto* budget=observeWideFade?&wideFadeBudget:nullptr;
   if(passiveTransform&&!observeFirstBlock&&!deploymentCorner&&!ancestor->deploymentCorner&&
      !ancestor->deploymentSight&&!ancestor->weaponGui&&!passengerSelector&&!armorSide&&!safeSeatBounds){
    layout=leafLayouts.inspect(f->esi,exeBase,parent,read,weaponGuiSelector,edge,width,height,
                               fade,budget,wideFadeRead,false,fadeScene);
   }else{
    layout=hudanchor::inspectLayout(f->esi,exeBase,parent,read,nullptr,false,weaponGuiSelector,
      observeFirstBlock?&firstBlockProof:nullptr,edge,passiveTransform?width:0.f,passiveTransform?height:0.f,
      true,fade,budget,observeWideFade?&wideFadeRead:nullptr,safeSeatBounds,fadeScene);
   }
  }
  if(wideFadeEvidence.status!=widefade::Status::NotCaptured&&!appliedPositionLog.empty()){
   const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
   if(file){std::fprintf(file,"hud_wide_fade/v1 session=%u_%llu root=0x%08x status=%u show=0x%08x showVptr=0x%08x alpha=%08x predicate=0x%08x predicateVptr=0x%08x predicateMethod=0x%08x effectsSeen=%u effectsStored=%u failedAddress=0x%08x ancestry=unknown drawAssociation=unknown diagnosticOnly=1\n",
    id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,f->esi,unsigned(wideFadeEvidence.status),wideFadeEvidence.show,
    wideFadeEvidence.showVptr,wideFadeEvidence.alpha,wideFadeEvidence.predicate,wideFadeEvidence.predicateVptr,
    wideFadeEvidence.predicateMethod,wideFadeEvidence.effectsSeen,wideFadeEvidence.effectsStored,wideFadeEvidence.failedAddress);
    for(unsigned i=0;i<wideFadeEvidence.effectsStored&&i<widefade::Evidence::Capacity;++i){const auto& e=wideFadeEvidence.effects[i];
     std::fprintf(file,"hud_wide_fade_effect/v1 session=%u_%llu root=0x%08x index=%u wrapper=0x%08x vptr=0x%08x draw=0x%08x callback=0x%08x object=0x%08x effectVptr=0x%08x slots=%08x,%08x,%08x,%08x ancestry=unknown diagnosticOnly=1\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,f->esi,i,e.wrapper,e.wrapperVptr,e.wrapperDraw,e.wrapperCallback,e.object,e.vptr,e.slots[0],e.slots[1],e.slots[2],e.slots[3]);}
    std::fclose(file);}
  }
  // Apply the new picture/text edge proof only to the current native draw
  // context. 82D790 can call a context effect that moves final geometry;
  // the bounded check is performed only when the tree proof would admit it.
  // WIDE_CONTEXT_GATE_BEGIN
  const bool textEdgeTreeProof=layout.textEdgeSide!=0;
  const bool widePictureClosureProof=layout.widePictureGuardSide!=0;
  hudtextedge::ContextProof textEdgeContext{},widePictureContext{};
  if(textEdgeTreeProof){textEdgeContext=hudtextedge::inspectContext(f->ebp,read,exeBase);
   if(!textEdgeContext.clear){layout.textEdgeSide=0;layout.textEdgeOverhang=0;}}
  if(widePictureClosureProof){widePictureContext=widepicture::inspectContext(f->ebp,read,exeBase,layout.widePictureColorEligible,layout.widePictureHasBar);
   if(!widePictureContext.clear)layout.widePictureGuardSide=0;}
  // WIDE_CONTEXT_GATE_END
  if(layout.widePictureGuardSide&&!passiveViewportCurrent(false))layout.widePictureGuardSide=0;
  auto vehicleOverlayCurrent=[&](bool allowDeployment,Read& read)noexcept{
   const auto scene=hudanchor::readHudScene(exeBase,read);
   const bool expected=ancestor->blocked?
    allowDeployment&&ancestor->barrierReason==hudanchor::TopologyFailure::InteractionScene&&scene==hudanchor::HudScene::Deployment:
    ancestor->passiveAllowed&&scene==hudanchor::HudScene::Passive;
   if(!expected)return false;
   const auto size=hudanchor::readHudLayoutViewport(exeBase,read);
   return size.valid()&&float(size.width)==width&&float(size.height)==height&&
    hudnative::sameOriginalHudParent(f->ebp,pointer,parent,read);
  };
  if(armorSide&&layout.valid&&!layout.fullCanvas&&!layout.flowLeaves&&!layout.anyWeaponGui&&
     hudanchor::authoredSide(layout.group)==armorSide&&
     !std::memcmp(parent,ancestor->observed.parent,sizeof parent)){
   Read isolated;
   if(vehicleOverlayCurrent(ancestor->deploymentHudBackground,isolated)&&
      hudanchor::readWeaponGuiSelector(exeBase,isolated)==ancestor->armorSelector){
    const auto& bounds=layout.group.bounds;
    for(unsigned i=0;i<ancestor->armorPanel.count;++i){
     const auto& member=ancestor->armorPanel.members[i];
     const auto& rect=member.bounds;
     if(member.node==f->esi&&bounds.left==rect.x&&bounds.right==rect.x+rect.w&&
        bounds.top==rect.y&&bounds.bottom==rect.y+rect.h){
      layout.vehicleOverlaySide=armorSide;
      break;
     }
    }
   }
  }
  if(passengerSelector&&layout.valid&&!layout.fullCanvas&&!layout.flowLeaves&&!layout.anyWeaponGui){
   const auto& b=layout.group.bounds;
   const int side=hudanchor::authoredSide(layout.group);
   if(side&&b.left>=-400.f&&b.right<=400.f&&b.top>=100.f&&b.bottom<=340.f&&
      b.right-b.left<=320.f){
    Read isolated;
    if(vehicleOverlayCurrent(true,isolated)&&
       hudvehicle::passengerRosterSelector(f->esi,exeBase,isolated)==passengerSelector)
     layout.vehicleOverlaySide=side;
   }
  }
  // Optional unnamed side-cluster hint. The scanner proves each candidate
  // against the live native stack and rechecks scene, viewport and owners;
  // no names, retained pointers or previous-frame observations grant authority.
  if(enabled&&valid&&sameScreen&&kind==hudanchor::Runtime::FrameKind::Transform&&layout.valid)
   layout.pictureClusterSide=hudsidecluster::resolveCurrent(edgeGroups,layout,f->esi,f->ebp,pointer,parent,exeBase,width,height,read,freshPassiveViewport);
  const int mapSide=enabled&&valid&&sameScreen&&map.mask==12?map.side:0;
  float companionOffset=0;
  hudanchor::MiniMapCompanionObservation companionObservation;
  const int companionSide=enabled&&valid&&sameScreen&&layout.valid&&
    (hudanchor::choose(layout.group,width,height).reason==hudanchor::Reason::ManualOrOverscan||
     (ancestor&&!ancestor->areaSide&&layout.leaves&&layout.barLeaves==layout.leaves))?
      hudanchor::nativeMiniMapCompanionSide(layout,parent,exeBase,read,&companionOffset,
        mapDrawEvidence.wants(true,true)?&companionObservation:nullptr):0;
  const auto boundary=inGameRoot?hudanchor::Runtime::ContainerBoundary::ObservedCanvas:hudanchor::Runtime::ContainerBoundary::None;
  const bool vehicleDeployment=layout.vehicleOverlaySide&&ancestor&&
    ancestor->barrierReason==hudanchor::TopologyFailure::InteractionScene;
  const int backgroundSide=vehicleDeployment?layout.vehicleOverlaySide:
    deploymentCorner?hudbackground::cornerSide(parent,layout,hudlayoutplan::Viewport::make(width,height)):0;
  edgeGroups.enter(f->esi,f->ebp,layout,valid?parent:nullptr,boundary,kind,mapSide,backgroundSide,passiveAllowed,companionSide,weaponGuiSelector,companionOffset,
   backgroundSide!=0,deploymentSight);
  auto* entered=edgeGroups.top();
  if(entered&&entered->node==f->esi&&entered->frame==f->ebp&&entered->kind==kind){
   entered->deploymentHudBackground=deploymentHudBackground;
   entered->armorPanel=armorPanel;
   entered->armorSelector=armorSelector;
  }
  if(observeFirstBlock&&entered&&entered->node==f->esi&&entered->frame==f->ebp&&entered->blocked&&
     (hudanchor::cornerCanvasSide(parent)||ancestor->areaSide||layout.rootCornerSide)&&
     (entered->diagnosticBlockSource==hudfirstblock::Source::ManualOrOverscan||
      (entered->diagnosticBlockSource==hudfirstblock::Source::FullCanvas&&firstCanvasRecorder.emitted<8))&&layout.valid&&layout.leaves&&
     layout.group.bounds.left<-100.f&&layout.group.bounds.right>100.f&&ReadCaptureScene(false)==hudcapture::Scene::Armed){
   hudfirstblock::Event e;e.node=entered->node;e.frame=entered->frame;e.kind=uint32_t(entered->kind);
   e.source=entered->diagnosticBlockSource;e.barrier=uint32_t(entered->barrierReason);e.choice=entered->diagnosticChoice;
   e.inGame=entered->inGame;e.passive=entered->passiveAllowed;e.owner=entered->owner;e.sidePartition=entered->sidePartition;e.areaSide=entered->areaSide;
   e.layoutValid=layout.valid;e.independentSides=layout.independentSides;e.fullCanvas=layout.fullCanvas;e.nativeSplit=layout.nativeSplit;
   e.leaves=layout.leaves;e.flowLeaves=layout.flowLeaves;e.topologyFailure=uint32_t(layout.evidence.reason);
   e.failedNode=layout.evidence.node;e.failedVptr=layout.evidence.vptr;e.failedDraw=layout.evidence.draw;e.visited=layout.evidence.visited;
   e.bounds[0]=layout.group.bounds.left;e.bounds[1]=layout.group.bounds.top;e.bounds[2]=layout.group.bounds.right;e.bounds[3]=layout.group.bounds.bottom;e.side=firstBlockProof;
   e.ancestorTotal=edgeGroups.depth-1;e.ancestorCount=e.ancestorTotal<hudfirstblock::kMaxAncestors?e.ancestorTotal:hudfirstblock::kMaxAncestors;
   for(unsigned i=0;i<e.ancestorCount;++i){const auto& a=edgeGroups.frames[edgeGroups.depth-2-i];auto& d=e.ancestors[i];
    d.node=a.node;d.kind=uint32_t(a.kind);d.barrier=uint32_t(a.barrierReason);d.areaSide=a.areaSide;d.domain=a.domain;d.owner=a.owner;d.blocked=a.blocked;d.sidePartition=a.sidePartition;d.shift=a.shift;}
   auto& recorder=e.source==hudfirstblock::Source::FullCanvas?firstCanvasRecorder:firstBlockRecorder;
   recorder.observe(false,e,[&](const hudfirstblock::Event& captured)noexcept {
    char line[4096];if(!hudfirstblock::format(line,sizeof line,captured))return;
    const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
    if(file){std::fprintf(file,"hud_first_block/v1 session=%u_%llu %s diagnosticOnly=1\n",id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,line);std::fclose(file);}
   });
  }
  if(entered&&entered->node==f->esi&&entered->frame==f->ebp){entered->sourceParent=pointer;
   const unsigned at=edgeGroups.depth-1;outboardDomainSerials[at]=0;
   if(entered->domain&&outboardDomainSerial!=UINT64_MAX){
    outboardDomainSerials[at]=++outboardDomainSerial;
    if(entered->passiveAllowed&&outboardTrace.priorNode==entered->node&&LayoutCaptureOpen())
     outboardTrace.startPrior(DWORD(GetTickCount()-captureWindow.started),entered->node,outboardDomainSerial);
   }
   if(enabled&&valid&&sameScreen&&kind==hudanchor::Runtime::FrameKind::Map&&map.mask==12&&!map.side)
    BeginWideMapReceipt(*entered);
  }
  // Preserve a proven same-domain wide Map companion before any parent write.
  // Failed/unknown checks leave the existing placement untouched.
  if(entered&&entered->node==f->esi&&entered->frame==f->ebp&&kind==hudanchor::Runtime::FrameKind::Split&&enabled&&valid&&sameScreen){
   const float wideMapPlannedShift=entered->ownShift;
   hudanchor::preserveCurrentWideMap(edgeGroups,companionSide,exeBase,read,freshPassiveViewport,
    PreserveObservedMap,PreserveAuthoredMapFrame);
   if(entered->wideMapEvidence.reason==hudanchor::WideMapStatus::OuterChain)CaptureMapCandidate(*entered);
   // This is a bounded pre-write decision record, not evidence of final draw.
   if(captureWindow.armed&&!appliedPositionLog.empty()&&
      (entered->wideMapVeto||entered->wideMapEvidence.reason!=hudanchor::WideMapStatus::None)){
    struct MapDecision {uint32_t node=0,reason=0;bool veto=false;};
    static MapDecision seen[16]{};static unsigned lines=0,ioFailures=0;
    const uint32_t reason=uint32_t(entered->wideMapEvidence.reason);unsigned i=0;
    while(i<16&&seen[i].node&&seen[i].node!=entered->node)++i;
    if(i<16&&lines<32&&ioFailures<4&&(!seen[i].node||seen[i].reason!=reason||seen[i].veto!=entered->wideMapVeto)){
     const auto scene=ReadCaptureScene(false);
     if(hudcapture::isAlive(scene)){
      const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);bool written=false;
      if(file){const int n=std::fprintf(file,"hud_wide_map/v1 session=%u_%llu node=0x%08x reason=%u evidenceNode=0x%08x observed=%08x readable=%u selectorUnknown=%u veto=%u plannedShift=%.4f drawAssociation=unknown diagnosticOnly=1\n",
       id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,entered->node,reason,entered->wideMapEvidence.node,
       entered->wideMapEvidence.observed,unsigned(entered->wideMapEvidence.readable),unsigned(entered->wideMapSelectorUnknown),
       unsigned(entered->wideMapVeto),double(wideMapPlannedShift));const int closed=std::fclose(file);
       if(n>0&&closed==0){seen[i]={entered->node,reason,entered->wideMapVeto};++lines;written=true;}}
      if(!written)++ioFailures;
     }
    }
   }
  }
  if(entered&&entered->node==f->esi&&entered->frame==f->ebp&&kind==hudanchor::Runtime::FrameKind::Map&&captureWindow.armed&&LayoutCaptureOpen()){
   entered->mapDiagnosticCaptured=1;
   entered->mapDiagnosticMask=map.mask;entered->mapDiagnosticSide=map.side;
   entered->mapDiagnosticInputs=(enabled?1u:0u)|(valid?2u:0u)|(sameScreen?4u:0u);
   std::memcpy(entered->mapDiagnosticRect,map.rect,sizeof map.rect);
  }
  if(entered&&entered->node==f->esi&&entered->frame==f->ebp&&entered->kind==kind&&entered->ownShift){
   uint32_t address=f->ebp+hudnative::ParentRectSlot,original=pointer,replacement=reinterpret_cast<DWORD>(entered->adjusted);
   auto mode=hudanchor::Runtime::RestoreMode::ArgumentPointer;
   bool writable=true;
   if(kind!=hudanchor::Runtime::FrameKind::Split){
    mode=hudanchor::Runtime::RestoreMode::ComposedX;writable=f->ebp>=0x14;
    address=f->ebp-0x14;float x=0;
    if(writable)writable=read(address,original);
    std::memcpy(&x,&original,4);x+=entered->ownShift;
    writable=writable&&hudmath::finiteFloat(x);std::memcpy(&replacement,&x,4);
   }
   if(writable&&edgeGroups.armRestore(address,original,mode)){
    InterlockedIncrement(&HudStubActive); // borrowed storage or modified native local stays live until exit
    if(WriteStackWord(address,replacement)){
     ++edgeGroups.shiftedGroups;
     if(layout.vehicleOverlaySide&&!appliedPositionLog.empty()){
      static unsigned vehicleOverlaySamples[2][2]{};
      auto& samples=vehicleOverlaySamples[armorSide!=0][vehicleDeployment];
      if(samples<6){
       ++samples;
       const auto& id=runtimeMonitor.data();
       if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
        std::fprintf(file,"hud_vehicle_overlay/v1 session=%u_%llu role=%s deployment=%u node=%08x x=%.4f side=%d appliedX=%.4f\n",
         id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,armorSide?"armor":"roster",unsigned(vehicleDeployment),
         entered->node,layout.group.bounds.left,layout.vehicleOverlaySide,entered->ownShift);
        std::fclose(file);
       }
      }
     }
     if(mapSide&&kind==hudanchor::Runtime::FrameKind::Map)BindOrdinaryMapDraw(*entered,map,0,0,true);
     else if(companionSide&&companionObservation.roles&&
             entered->ownShift==companionSide*edgeGroups.viewport.edge+companionOffset)
      BindOrdinaryMapDraw(*entered,companionObservation.mini,companionObservation.manager,companionObservation.roles,true);
     else if(kind!=hudanchor::Runtime::FrameKind::Map&&!companionSide&&!mapDrawCompanion.node&&
             entered->inGame&&entered->passiveAllowed&&!entered->deploymentCorner&&
             mapDrawEvidence.wants(true,true)&&!appliedPositionLog.empty()&&LayoutCaptureOpen()){
      // A frame or scoreboard may already have qualified as a normal edge
      // group. Observe its proximity to the typed map after the shift, using
      // the original parent, without granting additional placement authority.
      Read isolated;
      const auto side=hudanchor::nativeMiniMapCompanionSide(layout,parent,exeBase,isolated,nullptr,&companionObservation);
      if(side&&entered->ownShift==side*edgeGroups.viewport.edge)
       BindOrdinaryMapDraw(*entered,companionObservation.mini,companionObservation.manager,companionObservation.roles,false);
     }
    }
    else {InterlockedDecrement(&HudStubActive);edgeGroups.restored();edgeGroups.cancelShift();}
   }else edgeGroups.cancelShift();
  }
  if(enabled&&valid&&sameScreen&&entered&&entered->node==f->esi&&entered->frame==f->ebp&&
     kind==hudanchor::Runtime::FrameKind::Transform&&entered->inGame&&(entered->passiveAllowed||entered->deploymentSight)&&
     !entered->shift&&parent[2]>=800.f&&parent[3]>=600.f){
   const bool nativeSight=entered->weaponGui||entered->deploymentSight;
   entered->directCanvasPicture=DirectCanvasPicture(f->esi,f->ebp,nativeSight);
  }
  // Limited candidate outcomes remain available after the 30-second vertex
  // capture expires, e.g. a player enters a vehicle later. They report only
  // the first tree rejection and context outcome from the same traversal.
  if(captureWindow.armed&&entered&&entered->node==f->esi&&entered->frame==f->ebp&&entered->inGame&&entered->passiveAllowed&&
     layout.textEdgeCandidate&&(layout.leaves||textEdgeEvidence.reason!=hudtextedge::Reject::None)&&!appliedPositionLog.empty()){
   struct EdgeLog {uint32_t node=0,state=0,reject=0,rejectNode=0,contextReason=0;};static EdgeLog seen[2][16]{};static unsigned lines[2]{};
   const unsigned lane=layout.textEdgeCandidate>0?1u:0u;const uint32_t stateKey=(layout.valid?1u:0u)|(textEdgeTreeProof?2u:0u)|
     (textEdgeContext.clear?4u:0u)|(entered->owner?8u:0u)|(entered->blocked?16u:0u)|(entered->sidePartition?32u:0u)|
     (entered->argument?64u:0u)|(uint32_t(layout.evidence.reason)<<8)|(layout.leaves<<16);
   unsigned slot=0;while(slot<16&&seen[lane][slot].node&&seen[lane][slot].node!=f->esi)++slot;
   const uint32_t reject=uint32_t(textEdgeEvidence.reason),contextReason=uint32_t(textEdgeContext.reason);
   if(slot<16&&lines[lane]<32&&(!seen[lane][slot].node||seen[lane][slot].state!=stateKey||seen[lane][slot].reject!=reject||seen[lane][slot].rejectNode!=textEdgeEvidence.node||seen[lane][slot].contextReason!=contextReason)){
    const auto scene=ReadCaptureScene(false);
    if(hudcapture::isAlive(scene)){
     seen[lane][slot]={f->esi,stateKey,reject,textEdgeEvidence.node,contextReason};++lines[lane];const auto& id=runtimeMonitor.data();
     FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
     if(file){std::fprintf(file,"hud_text_edge/v2 session=%u_%llu node=0x%08x side=%d valid=%u leaves=%u pictures=%u treeProof=%u firstReject=%u rejectNode=0x%08x rejectVptr=0x%08x rejectDraw=0x%08x data=%08x,%08x,%08x,%08x rect=%.4f,%.4f,%.4f,%.4f proofCounts=%u,%u,%u,%u,%u pictureAnchor=%u overhang=%u maxOverhang=%.4f weapon=%u flow=%u fullCanvas=%u contextChecked=%u contextClear=%u contextDepth=%u contextReject=%u contextNode=0x%08x contextObserved=%08x contextExpected=%08x owner=%u blocked=%u sidePartition=%u actualShift=%.4f diagnosticOnly=1\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,f->esi,layout.textEdgeCandidate,unsigned(layout.valid),layout.leaves,layout.pictureLeaves,
      unsigned(textEdgeTreeProof),reject,textEdgeEvidence.node,textEdgeEvidence.vptr,textEdgeEvidence.draw,textEdgeEvidence.data0,textEdgeEvidence.data1,textEdgeEvidence.data2,textEdgeEvidence.data3,
      double(textEdgeEvidence.rect[0]),double(textEdgeEvidence.rect[1]),double(textEdgeEvidence.rect[2]),double(textEdgeEvidence.rect[3]),
      textEdgeEvidence.pictures,textEdgeEvidence.texts,textEdgeEvidence.angleCount,textEdgeEvidence.showCount,textEdgeEvidence.contextCount,
      unsigned(textEdgeEvidence.pictureAnchor),unsigned(textEdgeEvidence.overhang),double(textEdgeEvidence.maxOverhang),unsigned(textEdgeEvidence.weaponGui),unsigned(textEdgeEvidence.flow),unsigned(textEdgeEvidence.fullCanvas),
      unsigned(textEdgeTreeProof),unsigned(textEdgeContext.clear),textEdgeContext.count,contextReason,textEdgeContext.node,textEdgeContext.observed,textEdgeContext.expected,unsigned(entered->owner),
      unsigned(entered->blocked),unsigned(entered->sidePartition),entered->argument?entered->ownShift:0.f);std::fclose(file);}
    }
   }
  }
  // Bounded current-traversal evidence. Geometry is not proof of visible
  // texture pixels or final draw, and this record grants no placement.
  const bool authoredCornerVeto=entered&&entered->authoredCornerVeto;
  const int wideDiagnosticSide=authoredCornerVeto?hudanchor::authoredSide(layout.group,0):
   layout.widePictureGeometrySide?layout.widePictureGeometrySide:layout.widePictureCandidateSide;
  if(captureWindow.armed&&entered&&entered->node==f->esi&&entered->frame==f->ebp&&entered->inGame&&entered->passiveAllowed&&
     wideDiagnosticSide&&(authoredCornerVeto||layout.widePictureGeometryNode||
      layout.widePictureEvidence.reason!=widepicture::Reject::None)&&!appliedPositionLog.empty()){
   static widepicturediag::Gate wideGate;static unsigned wideIoFailures=0;widepicturediag::Event event;
   event.root=f->esi;event.geometryNode=layout.widePictureGeometryNode;event.witnessNode=layout.widePictureWitnessNode;
   event.snapshots=layout.widePictureSnapshotCount;event.leaves=layout.leaves;event.side=wideDiagnosticSide;
   event.layoutValid=layout.valid;event.layoutReason=uint32_t(layout.evidence.reason);
   const auto& why=layout.widePictureEvidence;event.reject=uint32_t(why.reason);event.rejectStage=uint32_t(why.stage);
   event.rejectNode=why.node;event.rejectVptr=why.vptr;event.rejectDraw=why.draw;event.rejectAddress=why.address;
   event.rejectExpected=why.expected;event.rejectObserved=why.observed;event.rejectReadable=why.readable;
   event.closure=widePictureClosureProof;event.contextChecked=widePictureClosureProof;event.contextClear=widePictureClosureProof&&widePictureContext.clear;
   event.sceneViewportAccepted=layout.widePictureGuardSide!=0;event.veto=entered->widePictureVeto;
   event.authoredCornerVeto=authoredCornerVeto;
   event.owner=entered->owner;event.blocked=entered->blocked;event.actualShift=entered->argument?entered->ownShift:0.f;
   if(wideIoFailures<4&&wideGate.pending(event,true,true,true)){
    const bool alive=hudcapture::isAlive(ReadCaptureScene(false));
    if(alive){const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);bool written=false;
     if(file){const int n=std::fprintf(file,"hud_wide_picture/v1 session=%u_%llu root=0x%08x geometryNode=0x%08x witnessNode=0x%08x side=%d snapshots=%u leaves=%u layoutValid=%u layoutReason=%u closure=%u contextChecked=%u contextClear=%u sceneViewportAccepted=%u veto=%u owner=%u blocked=%u actualShift=%.4f reject=%u rejectStage=%u rejectNode=0x%08x rejectVptr=0x%08x rejectDraw=0x%08x rejectAddress=0x%08x rejectExpected=%08x rejectObserved=%08x rejectReadable=%u drawAssociation=unknown textureOpacity=unknown diagnosticOnly=1 authoredCornerVeto=%u\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,event.root,event.geometryNode,event.witnessNode,event.side,event.snapshots,event.leaves,
      unsigned(event.layoutValid),event.layoutReason,unsigned(event.closure),unsigned(event.contextChecked),unsigned(event.contextClear),unsigned(event.sceneViewportAccepted),unsigned(event.veto),
      unsigned(event.owner),unsigned(event.blocked),double(event.actualShift),event.reject,event.rejectStage,event.rejectNode,event.rejectVptr,event.rejectDraw,event.rejectAddress,event.rejectExpected,event.rejectObserved,unsigned(event.rejectReadable),unsigned(event.authoredCornerVeto));const int closed=std::fclose(file);
      if(n>0&&closed==0){wideGate.take(event,true,true,true);written=true;}}
     if(!written)++wideIoFailures;
    }
   }
  }
 }else{
  auto* leaving=edgeGroups.top();
  const bool kindMatches=leaving&&(leaving->kind==kind||(kind==hudanchor::Runtime::FrameKind::Transform&&leaving->kind==hudanchor::Runtime::FrameKind::Map));
  const bool closing=kindMatches&&leaving->node==f->esi&&leaving->frame==f->ebp;
  if(closing)kind=leaving->kind;
  const float appliedShift=closing&&leaving->argument?leaving->ownShift:0.f;
  const hudanchor::TreeLayout layout=closing?leaving->layout:hudanchor::TreeLayout{};
  if(closing){
   if(kind==hudanchor::Runtime::FrameKind::Map&&enabled)SealWideMapReceipt(*leaving);
   if(leaving->domain)wideMapReceipts.close(WideMapKey(edgeGroups.depth-1));
   if(mapDrawCompanion.node==leaving->node&&mapDrawCompanion.frame==leaving->frame)mapDrawCompanion={};
   if(mapDrawMini.node==leaving->node&&mapDrawMini.frame==leaving->frame)mapDrawMini={};
   if(outboardTrace.wantsExit())ObserveOutboardExit(*leaving,appliedShift);
  }else {outboardTrace.abandon();mapContextDiag.clear();wideMapReceipts.clear();mapDrawCompanion={};mapDrawMini={};}
  // Independent bounded gameplay evidence for a complete lower-right group
  // whose native parent has actually been replaced. This is before restore,
  // requires an armed passive scene, and never authorizes any movement.
  if(closing&&appliedShift>0&&captureWindow.armed&&LayoutCaptureOpen()&&!appliedPositionLog.empty()&&
     (kind==hudanchor::Runtime::FrameKind::Split||kind==hudanchor::Runtime::FrameKind::Transform)){
   static hudrightowner::Gate rightOwnerGate;static unsigned rightOwnerIoFailures=0;hudrightowner::Event e;
   e.node=leaving->node;e.frame=leaving->frame;e.kind=uint32_t(kind);e.elapsedMs=DWORD(GetTickCount()-captureWindow.started);
   e.inGame=leaving->inGame;e.passive=leaving->passiveAllowed;e.owner=leaving->owner;e.blocked=leaving->blocked;
   e.barrier=uint32_t(leaving->barrierReason);e.layoutValid=layout.valid;e.layoutClosed=layout.group.closed&&layout.group.mappingEquivalent&&!layout.group.fault;
   e.fullCanvas=layout.fullCanvas;e.leaves=layout.leaves;e.viewport[0]=edgeGroups.viewport.width;e.viewport[1]=edgeGroups.viewport.height;
   std::memcpy(e.parent,leaving->observed.parent,sizeof e.parent);
   e.bounds[0]=layout.group.bounds.left;e.bounds[1]=layout.group.bounds.top;e.bounds[2]=layout.group.bounds.right;e.bounds[3]=layout.group.bounds.bottom;
   e.ownShift=leaving->ownShift;e.appliedShift=appliedShift;e.totalShift=leaving->shift;
   e.observedVertices=leaving->observed.group.vertices;e.observedDrawn=leaving->observed.drawn;
   if(rightOwnerIoFailures<4&&rightOwnerGate.pending(e,true,true)&&ReadCaptureScene(false)==hudcapture::Scene::Armed){
    bool recorded=false;
    e.ancestorTotal=edgeGroups.depth-1;e.ancestorCount=e.ancestorTotal<hudrightowner::kMaxAncestors?e.ancestorTotal:hudrightowner::kMaxAncestors;
    for(unsigned i=0;i<e.ancestorCount;++i){const auto& a=edgeGroups.frames[edgeGroups.depth-2-i];auto& d=e.ancestors[i];
     d.node=a.node;d.kind=uint32_t(a.kind);d.barrier=uint32_t(a.barrierReason);d.areaSide=a.areaSide;d.domain=a.domain;
     d.owner=a.owner;d.blocked=a.blocked;d.ownShift=a.ownShift;d.totalShift=a.shift;}
    char line[4096];if(hudrightowner::format(line,sizeof line,e)){
     const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
     if(file){const int written=std::fprintf(file,"hud_right_owner/v1 session=%u_%llu %s drawAssociation=unknown diagnosticOnly=1\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,line);const int closed=std::fclose(file);
      if(written>0&&closed==0){rightOwnerGate.take(e,true,true);recorded=true;}}
    }
    if(!recorded)++rightOwnerIoFailures;
   }
  }
  const bool report=closing&&leaving->inGame&&(appliedShift||
      (kind==hudanchor::Runtime::FrameKind::Split&&(layout.leaves||layout.evidence.reason!=hudanchor::TopologyFailure::None)));
  const bool blocked=closing&&leaving->blocked;const auto barrier=closing?leaving->barrierReason:hudanchor::TopologyFailure::None;
  // Capture left-bottom carriers independently of the armed-player budget.
  if(closing&&WantsLowerLeft(*leaving)){
   static uint32_t sampled[24]{};
   const auto& bounds=layout.group.bounds;
   const auto& parent=leaving->observed.parent;
   unsigned slot=0;
   while(slot<24&&sampled[slot]&&sampled[slot]!=leaving->node)++slot;
   if(slot<24&&!sampled[slot]&&ReadCaptureScene(false)==hudcapture::Scene::AliveUnarmed){
    sampled[slot]=leaving->node;++lowerLeftSamples;
    const auto& identity=runtimeMonitor.data();
    if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
     std::fprintf(file,"hud_vehicle_left/v1 session=%u_%llu node=%08x kind=%u parent=%.4f,%.4f,%.4f,%.4f bounds=%.4f,%.4f,%.4f,%.4f valid=%u reason=%u failed=%08x owner=%u blocked=%u barrier=%u own=%.4f total=%.4f vertices=%u drawn=%u ancestors=",
      identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,leaving->node,unsigned(kind),
      parent[0],parent[1],parent[2],parent[3],bounds.left,bounds.top,bounds.right,bounds.bottom,
      unsigned(layout.valid),unsigned(layout.evidence.reason),layout.evidence.node,unsigned(leaving->owner),unsigned(blocked),unsigned(barrier),
      appliedShift,leaving->shift,leaving->observed.group.vertices,leaving->observed.drawn);
     for(unsigned i=edgeGroups.depth-1,n=0;i>0&&n<10;--i,++n){
      const auto& f=edgeGroups.frames[i-1];
      std::fprintf(file,"%s%08x:%u:%u:%.4f",n?",":"",f.node,unsigned(f.owner),unsigned(f.barrierReason),f.shift);
     }
     std::fputs(" diagnosticOnly=1\n",file);std::fclose(file);
    }
   }
  }
  if(closing&&kind==hudanchor::Runtime::FrameKind::Split&&LayoutCaptureOpen()&&
     CornerGroupCaptureGate::eligible(true,leaving->inGame,leaving->passiveAllowed,
      hudanchor::cornerCanvasSide(leaving->observed.parent),HasRightCornerSplitAncestor(edgeGroups.depth-1)))
   cornerGroupCaptureGate.observe(leaving->node,leaving->observed.parent,leaving->observed.group.vertices);
  // Capture the actual corner carrier independently of the generic 32-node
  // log. Capture is bounded, armed-player-only, and never changes admission.
  if(closing&&kind==hudanchor::Runtime::FrameKind::Split&&captureWindow.armed&&LayoutCaptureOpen()&&!appliedPositionLog.empty()){
   const int corner=hudanchor::cornerCanvasSide(leaving->observed.parent);
   if(corner){
    static CornerDiagnosticGate cornerGate;
    const auto* ancestor=edgeGroups.depth>1?&edgeGroups.frames[edgeGroups.depth-2]:nullptr;
    const uint32_t cornerState=(leaving->inGame?1u:0u)|(leaving->domain?2u:0u)|(leaving->owner?4u:0u)|
     (leaving->blocked?8u:0u)|(leaving->passiveAllowed?16u:0u)|(layout.valid?32u:0u)|
     (layout.partitionable?64u:0u)|(layout.nativeSplit?128u:0u)|(appliedShift!=0?256u:0u)|
     (uint32_t(leaving->areaSide+1)<<9)|(uint32_t(leaving->barrierReason)<<12)|(uint32_t(layout.evidence.reason)<<16)|
     (ancestor&&ancestor->inGame?1u<<20:0u)|(ancestor&&ancestor->domain?1u<<21:0u)|
     (ancestor&&ancestor->owner?1u<<22:0u)|(ancestor&&ancestor->blocked?1u<<23:0u)|
     (ancestor&&ancestor->shift?1u<<24:0u)|(ancestor?uint32_t(ancestor->barrierReason)<<25:0u);
    if(cornerGate.take(leaving->node,corner,cornerState)){
     const hudanchor::Runtime::Frame* domain=nullptr;
     for(unsigned i=edgeGroups.depth-1;i>0;--i)if(edgeGroups.frames[i-1].domain){domain=&edgeGroups.frames[i-1];break;}
     const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
     if(file){
      std::fprintf(file,"hud_corner_runtime/v1 session=%u_%llu node=0x%08x frame=0x%08x depth=%u corner=%d parent=%.4f,%.4f,%.4f,%.4f inGame=%u domain=%u passive=%u areaSide=%d owner=%u blocked=%u barrier=%u plannedShift=%.4f appliedShift=%.4f inheritedShift=%.4f layoutValid=%u partitionable=%u nativeSplit=%u fullCanvas=%u leaves=%u evidence=%u failedNode=0x%08x failedVptr=0x%08x failedDraw=0x%08x visited=%u bounds=%.4f,%.4f,%.4f,%.4f ancestor=0x%08x ancestorInGame=%u ancestorDomain=%u ancestorArea=%d ancestorOwner=%u ancestorBlocked=%u ancestorBarrier=%u ancestorShift=%.4f nearestDomain=0x%08x diagnosticOnly=1\n",
       id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,leaving->node,leaving->frame,edgeGroups.depth,corner,
       leaving->observed.parent[0],leaving->observed.parent[1],leaving->observed.parent[2],leaving->observed.parent[3],
       unsigned(leaving->inGame),unsigned(leaving->domain),unsigned(leaving->passiveAllowed),leaving->areaSide,unsigned(leaving->owner),
       unsigned(leaving->blocked),unsigned(leaving->barrierReason),leaving->ownShift,appliedShift,leaving->shift,
       unsigned(layout.valid),unsigned(layout.partitionable),unsigned(layout.nativeSplit),unsigned(layout.fullCanvas),layout.leaves,
       unsigned(layout.evidence.reason),layout.evidence.node,layout.evidence.vptr,layout.evidence.draw,layout.evidence.visited,
       layout.group.bounds.left,layout.group.bounds.top,layout.group.bounds.right,layout.group.bounds.bottom,
       ancestor?ancestor->node:0,ancestor?unsigned(ancestor->inGame):0,ancestor?unsigned(ancestor->domain):0,ancestor?ancestor->areaSide:0,
       ancestor?unsigned(ancestor->owner):0,ancestor?unsigned(ancestor->blocked):0,ancestor?unsigned(ancestor->barrierReason):0,
       ancestor?ancestor->shift:0.f,domain?domain->node:0);
      std::fclose(file);
     }
    }
   }
  }
  hudmapdiag::Observation mapObservation{};float mapRect[4]{},mapOwn=0,mapInherited=0,mapWidth=0,mapHeight=0;
  if(closing&&kind==hudanchor::Runtime::FrameKind::Map&&leaving->mapDiagnosticCaptured&&LayoutCaptureOpen()){
   mapObservation.node=leaving->node;mapObservation.mask=leaving->mapDiagnosticMask;
   mapObservation.side=uint32_t(leaving->mapDiagnosticSide+1);mapObservation.inputs=leaving->mapDiagnosticInputs;
   mapObservation.sceneAllowed=unsigned(leaving->passiveAllowed);mapObservation.inGame=unsigned(leaving->inGame);
   mapObservation.owner=unsigned(leaving->owner);mapObservation.blocked=unsigned(leaving->blocked);
   mapObservation.barrier=uint32_t(leaving->barrierReason);mapObservation.viewportValid=unsigned(edgeGroups.viewport.valid);
   mapObservation.shifted=unsigned(appliedShift!=0);std::memcpy(mapRect,leaving->mapDiagnosticRect,sizeof mapRect);
   mapOwn=appliedShift;mapInherited=leaving->shift;mapWidth=edgeGroups.viewport.width;mapHeight=edgeGroups.viewport.height;
   std::memcpy(mapObservation.target,mapRect,sizeof mapRect);std::memcpy(&mapObservation.width,&mapWidth,4);std::memcpy(&mapObservation.height,&mapHeight,4);
  }
  // Restore the ORIGINAL argument before the native sibling tail. Even on stop
  // or an unhealthy draw, an installed temporary parent must be unwound.
  if(closing&&leaving->argument){
   if(!WriteStackWord(leaving->argument,leaving->savedWord)){edgeGroups.broken=true;InterlockedExchange(&acquisitionFault,1);}
   else {edgeGroups.restored();InterlockedDecrement(&HudStubActive);}
  }
  edgeGroups.leave(f->esi,f->ebp,kind);
  if(mapObservation.node&&!appliedPositionLog.empty()){
   static hudmapdiag::Gate mapDiagnosticGate;
   if(mapDiagnosticGate.accept(true,mapObservation)){
    const auto& id=runtimeMonitor.data();FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);
    if(file){std::fprintf(file,"hud_map_anchor/v1 session=%u_%llu node=0x%08x mask=%u side=%d inputs=0x%x sceneAllowed=%u inGame=%u owner=%u blocked=%u barrier=%u viewportValid=%u viewport=%.0f,%.0f target=%.4f,%.4f,%.4f,%.4f ownShift=%.4f inheritedShift=%.4f diagnosticOnly=1\n",
     id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,mapObservation.node,mapObservation.mask,int(mapObservation.side)-1,mapObservation.inputs,
     mapObservation.sceneAllowed,mapObservation.inGame,mapObservation.owner,mapObservation.blocked,mapObservation.barrier,mapObservation.viewportValid,
     mapWidth,mapHeight,mapRect[0],mapRect[1],mapRect[2],mapRect[3],mapOwn,mapInherited);std::fclose(file);}
   }
  }
  if(kind==hudanchor::Runtime::FrameKind::Split){groupCapture.exit(f->esi,f->ebp);if(groupCapture.active)GroupBoundary(false);}
  if(report){
   static uint32_t nodes[32]{},states[32]{};static unsigned lines=0;static bool armedEpoch=false;
   if(captureWindow.armed&&!armedEpoch){std::memset(nodes,0,sizeof nodes);std::memset(states,0,sizeof states);lines=0;armedEpoch=true;}
   const auto& current=edgeGroups.current;const auto result=hudanchor::choose(layout.group,edgeGroups.width,edgeGroups.height);
   const uint32_t status=(layout.valid?1u+unsigned(result.reason):100u)+(appliedShift?256u:0u);
   // A topology failure and an unopened screen gate are different failures.
   // Keep the original status field while deduplicating on the actual cause and
   // gameplay epoch, so a menu-era failure cannot hide the armed-player result.
   const uint32_t stateKey=status+(uint32_t(layout.evidence.reason)<<12)+(captureWindow.armed?0x100000u:0u)+
    (uint32_t(layout.evidence.communication.reason)<<21);
   unsigned slot=0;while(slot<32&&nodes[slot]&&nodes[slot]!=f->esi)++slot;
   if(slot<32&&lines<64&&(!nodes[slot]||states[slot]!=stateKey)&&!appliedPositionLog.empty()){
    nodes[slot]=f->esi;states[slot]=stateKey;++lines;const auto& id=runtimeMonitor.data();
    FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(file){
     const int effectiveSide=appliedShift?(appliedShift<0?-1:1):result.side;
     std::fprintf(file,"hud_group_anchor/v1 session=%u_%llu node=0x%08x topology=%llu status=%u side=%d appliedLogicalX=%.4f vertices=%u drawn=%u closed=%u shiftedGroups=%llu bounds=%.4f,%.4f,%.4f,%.4f kind=%u\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,f->esi,layout.signature,status,effectiveSide,appliedShift,current.group.vertices,current.drawn,unsigned(current.group.closed),edgeGroups.shiftedGroups,
      layout.group.bounds.left,layout.group.bounds.top,layout.group.bounds.right,layout.group.bounds.bottom,unsigned(kind));
     const auto& why=layout.evidence;
     const auto& communication=why.communication;
     std::fprintf(file,"hud_group_anchor_detail/v1 session=%u_%llu node=0x%08x firstFailure=%u failedNode=0x%08x vptr=0x%08x draw=0x%08x visited=%u armed=%u candidateGroups=%llu stableGroups=%llu shiftedGroups=%llu blocked=%u barrier=%u depth=%u broken=%u coreInvalid=%u acquisitionFault=%u flowLeaves=%u flowSide=%d communicationFailure=%u communicationAddress=0x%08x communicationObserved=0x%08x communicationExpected=0x%08x communicationReadable=%u\n",
      id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,f->esi,unsigned(why.reason),why.node,why.vptr,why.draw,why.visited,unsigned(captureWindow.armed),edgeGroups.candidateGroups,edgeGroups.stableGroups,edgeGroups.shiftedGroups,
      unsigned(blocked),unsigned(barrier),edgeGroups.depth,unsigned(edgeGroups.broken),unsigned(state.invalid),unsigned(acquisitionFault!=0),layout.flowLeaves,layout.flowSide,
      unsigned(communication.reason),communication.address,communication.observed,communication.expected,unsigned(communication.readable));
     std::fclose(file);
    }
   }
  }
 }
}
struct TrackingRead { bool good=true;bool operator()(uint32_t p,uint32_t& v){Read r;bool ok=r(p,v);good=good&&ok;return ok;} };
// captureSource uses this overload only for the live tracking reader. Read
// all 16 current words in order, stopping at the first fault as before.
inline bool readMatrix(TrackingRead& read,uint32_t address,hudmath::Matrix& value)noexcept {
 if(address>UINT32_MAX-63u)return false;
 if(exeBase+hudnative::ShowDrawSlotRva-address<64u)
  return hudbatchmath::readMatrix<TrackingRead>(read,address,value);
 __try {
  for(auto& row:value)for(float& cell:row){
   const uint32_t bits=*reinterpret_cast<volatile uint32_t*>(address);
   std::memcpy(&cell,&bits,sizeof bits);address+=4;
  }
  return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){read.good=false;return false;}
}
struct ByteRead { bool operator()(uint32_t p,uint32_t& v){DWORD x=0;if(!ReadByte(p,x))return false;v=x;return true;} };
// Same stateless access contract as runtime.cpp local_actor/inspect_weapon and
// action_core/MovementAccess.h aliveAndControlled. No action state or setters.
static hudcapture::Scene ReadCaptureScene(bool diagnosticHistory)noexcept {
 typedef void* (__thiscall* Ptr)(void*);typedef bool (__thiscall* Bool)(void*);
 typedef int (__thiscall* Int)(void*);typedef void* (__thiscall* Current)(void*,DWORD);
 __try {
  auto slot=[](void* object,DWORD offset)->DWORD {if(!object)return 0;DWORD vt=*reinterpret_cast<DWORD*>(object);
   if(!vt)return 0;DWORD fn=*reinterpret_cast<DWORD*>(vt+offset);
   const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(exeBase);
   const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS32*>(exeBase+dos->e_lfanew);
   return fn>=exeBase&&fn-exeBase<nt->OptionalHeader.SizeOfImage?fn:0;};
  void* manager=*reinterpret_cast<void**>(exeBase+0x608f60);DWORD get=slot(manager,0x30);if(!get)return hudcapture::Scene::Unknown;
  void* player=reinterpret_cast<Ptr>(get)(manager);if(!player)return hudcapture::Scene::Unspawned;
  DWORD controlled=slot(player,0x184),actorGet=slot(player,0x44),alive=slot(player,0x68);
  if(controlled!=exeBase+0xfa070||slot(player,0x8c)!=exeBase+0xfa3c0||!actorGet||!alive)return hudcapture::Scene::Unknown;
  void* actor=reinterpret_cast<Ptr>(actorGet)(player);
  if(!actor)return diagnosticHistory&&captureWindow.armed?hudcapture::Scene::Dead:hudcapture::Scene::Unspawned;
  if(!reinterpret_cast<Bool>(alive)(player))return hudcapture::Scene::Dead;
  if(!reinterpret_cast<Bool>(controlled)(player))return hudcapture::Scene::AliveUnarmed;
  void* type=*reinterpret_cast<void**>(reinterpret_cast<BYTE*>(actor)+0x14);DWORD typeGet=slot(type,0x10);
  if(!typeGet||reinterpret_cast<Int>(typeGet)(type)!=*reinterpret_cast<int*>(exeBase+0x51c240))return hudcapture::Scene::AliveUnarmed;
  void* weaponOwner=reinterpret_cast<BYTE*>(actor)+0x154;DWORD weaponGet=slot(weaponOwner,0x74);
  if(!weaponGet)return hudcapture::Scene::Unknown;
  void* weapon=reinterpret_cast<Current>(weaponGet)(weaponOwner,0);
  if(!weapon||!*reinterpret_cast<BYTE*>(reinterpret_cast<BYTE*>(weapon)+0x1cc))return hudcapture::Scene::AliveUnarmed;
  if(reinterpret_cast<Ptr>(actorGet)(player)!=actor||!reinterpret_cast<Bool>(alive)(player))return hudcapture::Scene::Unknown;
  return hudcapture::Scene::Armed;
 }__except(EXCEPTION_EXECUTE_HANDLER){return hudcapture::Scene::Unknown;}
}
static void RefreshCaptureScene(){
 if(captureWindow.armed&&DWORD(GetTickCount()-captureWindow.started)>=30000)return;
 if(appliedCount>=8&&groupCapture.groups==hudcapture::GroupCapture::MaxGroups&&!groupCapture.active)return;
 const auto scene=ReadCaptureScene();captureWindow.observe(scene,GetTickCount());
 // Bounded state transitions in the existing product log explain a missing arm.
 static unsigned previous=UINT32_MAX,records=0;unsigned current=static_cast<unsigned>(scene);
 if(current==previous||records>=12||appliedPositionLog.empty())return;previous=current;++records;
 const auto& id=runtimeMonitor.data();const uint64_t creation=(uint64_t(id.creationHigh)<<32)|id.creationLow;
 FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(!file)return;
 std::fprintf(file,"hud_capture_scene/v1 session=%u_%llu scene=%u armed=%u elapsedMs=%u count=%u\n",id.pid,creation,current,unsigned(captureWindow.armed),captureWindow.armed?DWORD(GetTickCount()-captureWindow.started):0,appliedCount);
 std::fclose(file);
}
// A candidate-only query: no state mutation, no draw, release temporary COM refs.
// SEH isolates driver failures; a fault invalidates authority and cannot authorize.
static void StreamEvidence(DWORD deviceValue,hud_batch::Draw& d) {
 drawDeclaration=hudcapture::Declaration{};
 IDirect3DVertexBuffer9* vb=nullptr;IDirect3DVertexDeclaration9* decl=nullptr;
 bool ok=false;UINT offset=0,stride=0,freq=0,n=MAXD3DDECLLENGTH+1;
 D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH+1]={};
 __try {
  auto device=reinterpret_cast<IDirect3DDevice9*>(deviceValue);
  if(SUCCEEDED(device->GetStreamSource(0,&vb,&offset,&stride))&&vb&&
     SUCCEEDED(device->GetStreamSourceFreq(0,&freq))&&freq==1&&
     SUCCEEDED(device->GetVertexDeclaration(&decl))&&decl&&SUCCEEDED(decl->GetDeclaration(elements,&n))&&n<=MAXD3DDECLLENGTH+1){
   unsigned positions=0;bool ordinary=true;
   for(UINT i=0;i<n;++i){const auto& e=elements[i];if(e.Stream==0xff)break;
    if(e.Stream!=0||e.Method!=D3DDECLMETHOD_DEFAULT)ordinary=false;
    if(e.Usage==D3DDECLUSAGE_POSITION){++positions;if(e.UsageIndex||e.Offset||e.Type!=D3DDECLTYPE_FLOAT3)ordinary=false;}}
   d.streamVB=reinterpret_cast<DWORD>(vb);d.streamOffset=offset;d.streamStride=stride;
   d.declarationFloat3=ordinary&&positions==1;d.ordinaryFrequency=true;ok=true;
  }
 } __except(EXCEPTION_EXECUTE_HANDLER){InterlockedExchange(&acquisitionFault,1);}
 __try {if(decl)decl->Release();} __except(EXCEPTION_EXECUTE_HANDLER){ok=false;InterlockedExchange(&acquisitionFault,1);}
 __try {if(vb)vb->Release();} __except(EXCEPTION_EXECUTE_HANDLER){ok=false;InterlockedExchange(&acquisitionFault,1);}
 d.streamChecked=ok;
 if(ok&&(groupCapture.active||appliedCount<8)&&LayoutCaptureOpen()){drawDeclaration.valid=true;drawDeclaration.count=n;drawDeclaration.vb=d.streamVB;drawDeclaration.offset=offset;drawDeclaration.stride=stride;std::memcpy(drawDeclaration.elements,elements,n*sizeof(D3DVERTEXELEMENT9));}
}
struct ShaderCaptureResult {hud_batch_shader::Result inspection;hud_batch_shader::Diagnostic diagnostic;};
// The four-program protocol snapshot remains a bounded diagnostic log. The
// Manager's eight-entry owning cache serves both inspection and lazy clones.
static ShaderCaptureResult CaptureShader(DWORD tid,DWORD deviceValue) {
 hudapply::ShaderCache::Observation observed;const unsigned previous=logData.shaders.count;
 ++logData.shaders.attempts;logData.shaders.latestShader=0;
 __try {
  observed=applyManager->inspectShader(tid,reinterpret_cast<IDirect3DDevice9*>(deviceValue));
 } __except(EXCEPTION_EXECUTE_HANDLER){applyManager->quarantine();InterlockedExchange(&acquisitionFault,1);}
 ShaderCaptureResult capture;capture.inspection=observed.inspection;capture.diagnostic=observed.diagnostic;
 if(observed.entry&&observed.captured&&!acquisitionFault){
  logData.shaders.latestShader=reinterpret_cast<DWORD>(observed.entry->original);
  if(!observed.entry->snapshotLogged){
   observed.entry->snapshotStored=logData.shaders.add(logData.shaders.latestShader,observed.entry->words.data(),observed.entry->words.size()*sizeof(uint32_t));
   observed.entry->snapshotLogged=true;
  }else if(observed.entry->snapshotStored)++logData.shaders.duplicates;
  else ++logData.shaders.overflow;
 }else if(observed.oversize)++logData.shaders.oversize;
 else {++logData.shaders.failures;if(!capture.diagnostic.error[0])hud_batch_shader::diagnosticError(nullptr,&capture.diagnostic,"shader_capture_unavailable");}
 logData.shaders.latest=capture.inspection;if(capture.inspection.accepted)++logData.shaders.structuralAccepted;else ++logData.shaders.structuralRejected;
 if(logData.shaders.count>previous){auto& p=logData.shaders.programs[previous];p.inspection=capture.inspection;p.caps=observed.caps;p.inspected=observed.captured&&observed.capsOk&&!acquisitionFault;}
 return capture;
}
static void CaptureViewport(DWORD deviceValue,hudbatchmath::DrawEvidence& evidence) {
 IDirect3DSurface9* target=nullptr;D3DVIEWPORT9 viewport={};D3DSURFACE_DESC desc={};
 __try {
  auto device=reinterpret_cast<IDirect3DDevice9*>(deviceValue);
  if(SUCCEEDED(device->GetViewport(&viewport))&&SUCCEEDED(device->GetRenderTarget(0,&target))&&target&&SUCCEEDED(target->GetDesc(&desc))){
   evidence.target=reinterpret_cast<DWORD>(target);evidence.x=viewport.X;evidence.y=viewport.Y;
   evidence.width=viewport.Width;evidence.height=viewport.Height;evidence.targetWidth=desc.Width;evidence.targetHeight=desc.Height;evidence.viewportObserved=true;
  }
 } __except(EXCEPTION_EXECUTE_HANDLER){InterlockedExchange(&acquisitionFault,1);}
 __try {if(target)target->Release();} __except(EXCEPTION_EXECUTE_HANDLER){evidence.viewportObserved=false;InterlockedExchange(&acquisitionFault,1);}
}
static bool CaptureSource(TrackingRead& r,ByteRead& b,uint32_t render,hudbatchmath::Source& source) {
 // Epoch1 is this no-reinstall diagnostic lifetime, never a frame identifier.
 if(!hudbatchmath::captureSource(r,rendererBase,render,1,source))return false;
 source.domainSites=hudbatchmath::captureNativeLayoutSites(r,b,exeBase,reinterpret_cast<DWORD>(&HudEntry));
 return true;
}
// SEH boundary has no C++ unwinding objects. Driver faults quarantine the
// lifetime: no fallback or unload/drain ACK is permitted after uncertain state.
static void ApplySafe(DWORD tid,IDirect3DDevice9* device,const hud_batch::Draw* d,
                      hudapply::Admission* admission,hudapply::Outcome* out,hudapply::PositionProbe* probe=nullptr) {
 __try {*out=applyManager->draw(tid,device,static_cast<D3DPRIMITIVETYPE>(d->type),d->start,d->primitiveCount,*admission,probe);}
 __except(EXCEPTION_EXECUTE_HANDLER){applyManager->quarantine();out->disposition=hudapply::Disposition::RestorationFailed;out->restore=E_FAIL;InterlockedExchange(&acquisitionFault,1);}
}
static hudreport::DeviceTrace deviceTrace;
static void RecordDeviceTransition(const char* stage)noexcept {
 // Bound even a renderer that alternates devices on every callback.
 static unsigned lines=0;
 if(lines>=128||appliedPositionLog.empty())return;
 ++lines;
 LARGE_INTEGER qpc={};QueryPerformanceCounter(&qpc);
 const auto& id=runtimeMonitor.data();
 const auto& stats=applyManager->monitorStats();
 const auto& d=deviceTrace;
 if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
  std::fprintf(file,"hud_device/v1 session=%u_%llu qpc=%lld tid=%u device=%08x observation=%llu stage=%s ready=%u lost=%u lostObserved=%llu recoveryObserved=%llu beforeResetCalls=%llu beforeResetDrained=%llu wired=%u cacheLive=%u fallbackSafe=%u quarantined=%u target=%08llx viewport=%ux%u drawOrdinal=%llu resetGeneration=unknown\n",
   id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,qpc.QuadPart,d.thread,d.device,d.observation,stage,
   unsigned(d.ready),unsigned(stats.lost),stats.lostObserved,stats.recoveryObserved,stats.beforeResetCalls,stats.beforeResetDrained,
   id.beforeResetHookWired,applyManager->cacheLive(),unsigned(applyManager->nativeFallbackSafe()),unsigned(applyManager->isQuarantined()),
   d.target,d.width,d.height,id.ordinaryDraws);
  std::fclose(file);
 }
}
static bool DeviceReadySafe(DWORD tid,DWORD device) {
 __try {return applyManager->deviceReady(tid,reinterpret_cast<IDirect3DDevice9*>(device));}
 __except(EXCEPTION_EXECUTE_HANDLER){applyManager->quarantine();InterlockedExchange(&acquisitionFault,1);return false;}
}
static bool DrainSafe(DWORD tid) {
 if(edgeGroups.hasBorrowedParent())return false; // all ancestor arguments must be restored
 __try {return applyManager->serviceStop(tid)==hudapply::StopStatus::Drained;}
 __except(EXCEPTION_EXECUTE_HANDLER){applyManager->quarantine();InterlockedExchange(&acquisitionFault,1);return false;}
}
static bool GroupDeviceState(IDirect3DDevice9* device,IDirect3DVertexShader9** shader,D3DCAPS9* caps)noexcept {
 __try {return SUCCEEDED(device->GetVertexShader(shader))&&*shader&&SUCCEEDED(device->GetDeviceCaps(caps))&&
  SUCCEEDED(device->GetRenderState(D3DRS_SCISSORTESTENABLE,&groupScissorEnabled))&&SUCCEEDED(device->GetScissorRect(&groupScissor));
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static bool ReadCoverScissor(DWORD deviceValue,DWORD& enabled,RECT& rect)noexcept {
 if(!deviceValue)return false;
 __try {
  auto* device=reinterpret_cast<IDirect3DDevice9*>(deviceValue);
  return SUCCEEDED(device->GetRenderState(D3DRS_SCISSORTESTENABLE,&enabled))&&SUCCEEDED(device->GetScissorRect(&rect));
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static void GroupBefore(hud_batch::Draw& d,DWORD device,DWORD render)noexcept {
 groupDraw=false;if(!groupCapture.active||!d.ordinary)return;
 if(!layoutIntervals.matches(batch.batch.generation,d.quad,d.count))return;
 unsigned members=0;for(unsigned k=0;k<layoutIntervals.size;++k){const auto& a=layoutIntervals.intervals[k];
  for(unsigned i=0;i<a.splitCount;++i)if(layoutIntervals.splits[a.splitIndex[i]].node==groupCapture.root){members+=a.count;break;}}
 if(!members)return;
 if(!groupCapture.reserve(d.count,members)){GroupBoundary(false);return;}
 groupDraw=true;groupProbe=hudapply::PositionProbe{};groupContext=hudreport::Context{};groupScissorValid=false;groupScissorEnabled=0;groupScissor={};
 const auto& id=runtimeMonitor.data();auto& c=groupContext;c.pid=id.pid;c.creation=(uint64_t(id.creationHigh)<<32)|id.creationLow;c.serial=++groupReceipt;
 c.group=groupCapture.serial;c.groupRoot=groupCapture.root;c.compact=true;c.captureScene=static_cast<uint32_t>(captureWindow.scene);
 c.generation=uint32_t(batch.batch.generation);c.quad=d.quad;c.count=d.count;c.drawOrdinal=uint32_t(id.ordinaryDraws);c.layout=&layoutIntervals;
 TrackingRead read;ByteRead bytes;hudbatchmath::Source source;hudbatchmath::DrawEvidence viewport;
 if(!d.valid||!device){groupCapture.faults|=hudcapture::GroupCapture::State;return;}
 StreamEvidence(device,d);c.declaration=drawDeclaration;CaptureViewport(device,viewport);c.width=viewport.width;c.height=viewport.height;
 if(CaptureSource(read,bytes,render,source))c.nativeRows=hudmath::sourceRows(source.world,source.view,source.projection);
 else groupCapture.faults|=hudcapture::GroupCapture::State;
 if(!viewport.viewportObserved||!drawDeclaration.valid||!d.declarationFloat3||!d.ordinaryFrequency||d.streamVB!=d.nativeVB||d.streamOffset||d.streamStride!=44||!layoutIntervals.complete)groupCapture.faults|=hudcapture::GroupCapture::State;
 if(!layoutIntervals.uploaded||!layoutIntervals.verticesComplete)groupCapture.faults|=hudcapture::GroupCapture::Upload;
 auto dev=reinterpret_cast<IDirect3DDevice9*>(device);IDirect3DVertexShader9* shader=nullptr;D3DCAPS9 caps{};
 groupScissorValid=GroupDeviceState(dev,&shader,&caps);
 if(groupScissorValid)groupProbe.before(dev,shader,shader,0,c.nativeRows,caps); // getters only; no bind/draw
 hudapply::position_probe_detail::safeRelease(shader);
 if(!groupScissorValid||!groupProbe.originalCaptured||!groupProbe.boolsCaptured)groupCapture.faults|=hudcapture::GroupCapture::State;
}
static void GroupAfter(const hudapply::Outcome& outcome)noexcept {
 if(!groupDraw)return;groupDraw=false;
 try {
  auto& c=groupContext;unsigned slot=0;
  if(!groupProbe.originalCaptured||!groupProbe.boolsCaptured)groupCapture.faults|=hudcapture::GroupCapture::State;
  for(unsigned k=0;k<layoutIntervals.size;++k)for(unsigned i=0;i<layoutIntervals.intervals[k].count;++i){uint32_t color[4]{};
   if(!c.declaration.color(layoutIntervals.intervals[k].words[i],color))groupCapture.faults|=hudcapture::GroupCapture::State;}
  for(;slot<groupSnapshotCount;++slot){const auto& p=groupSnapshots[slot];
   if(p.originalCaptured==groupProbe.originalCaptured&&p.boolsCaptured==groupProbe.boolsCaptured&&p.originalWords==groupProbe.originalWords&&p.constants==groupProbe.constants&&p.booleans==groupProbe.booleans)break;}
  if(slot==groupSnapshotCount){
   if(slot==hudcapture::GroupCapture::MaxSnapshots){groupCapture.faults|=hudcapture::GroupCapture::Limit;GroupBoundary(false);return;}
   groupSnapshots[slot]=groupProbe;groupSnapshotReceipts[slot]=c.serial;++groupSnapshotCount;c.snapshot=true;
  }else c.snapshot=false;
  c.snapshotReceipt=groupSnapshotReceipts[slot];
  if(!hudreport::write(appliedPositionLog.c_str(),c,groupProbe,outcome))groupCapture.faults|=hudcapture::GroupCapture::Io;
  FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(file){
   std::fprintf(file,"hud_group_scissor/v1 session=%u_%llu group=%u receipt=%u valid=%u enabled=%u rect=%ld,%ld,%ld,%ld captureBeforeDraw=1\n",c.pid,c.creation,c.group,c.serial,unsigned(groupScissorValid),groupScissorEnabled,groupScissor.left,groupScissor.top,groupScissor.right,groupScissor.bottom);std::fclose(file);
  }else groupCapture.faults|=hudcapture::GroupCapture::Io;
 }catch(...){groupCapture.faults|=hudcapture::GroupCapture::State;}
 GroupBoundary(false);
}
// Diagnostic association from the actual paired Map/Transform Draw stack.
// MinSizeMap/MinSizeAlpha are Split names, so never read them as Transform fields.
static MapScopeEvidence ReadMapLayout(uint32_t node) {
 Read read;return hudanchor::readMiniMapLayout(node,exeBase,read);
}
static MapScopeEvidence MapScopeMask(const hud_batch::ScopeHeader& top) {
 MapScopeEvidence evidence;bool ambiguous=false;
 for(unsigned i=0;i<state.depth;++i){
  const uint32_t node=state.frames[i].node;Read read;
  const auto current=i+1==state.depth&&node==top.node?
    (top.readable?hudanchor::readMiniMapLayoutFromHeader(node,exeBase,top.vptr,read):MapScopeEvidence{}):ReadMapLayout(node);
  if(!current.node)continue;
  if(evidence.node&&evidence.node!=current.node)ambiguous=true;
  evidence.node=current.node;evidence.mask|=current.mask;evidence.side=current.side;
  std::memcpy(evidence.rect,current.rect,sizeof evidence.rect);
 }
 if(ambiguous){evidence.node=0;evidence.side=0;}
 return evidence;
}
static void ReportDeploymentOrigin(const char* event,huddeploymentorigin::Origin origin,bool completeGui,
 bool applied,bool matrixKnown,float nativeX,float selectedX,bool translationSame)noexcept {
 if(appliedPositionLog.empty())return;
 FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(!file)return;
 const auto& id=runtimeMonitor.data();const auto& rec=deploymentOriginReceipt;
 const bool ratioKnown=applied&&matrixKnown&&hudmath::finiteFloat(nativeX)&&hudmath::finiteFloat(selectedX)&&nativeX!=0.f&&hudmath::finiteFloat(selectedX/nativeX);
 std::fprintf(file,"hud_deployment_origin/v1 session=%u_%llu batch=%u event=%s origin=%u intervals=%u uiIntervals=%u cursorIntervals=%u unknownIntervals=%u covered=%u flags=0x%x uploadSeen=%u uploadOk=%u completeGui=%u appliedSubmittedRestored=%u ratioKnown=%u xScaleRatio=%.9g xTranslationSame=%u probes=%u uiStarts=%u cursorStarts=%u unknownStarts=%u nativeFallbackDraw=unknown diagnosticOnly=1\n",
  id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rec.batches,event,unsigned(origin),rec.intervals,rec.ui,rec.cursor,rec.unknown,
  rec.covered,rec.flags,unsigned(rec.uploadSeen),unsigned(rec.uploadOk),unsigned(completeGui),unsigned(applied),unsigned(ratioKnown),
  ratioKnown?double(selectedX/nativeX):0.0,unsigned(ratioKnown&&translationSame),rec.probes,rec.uiStarts,rec.cursorStarts,rec.unknownStarts);
 std::fclose(file);
}
static void ReportDeploymentOriginSearch()noexcept {
 if(appliedPositionLog.empty())return;FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(!file)return;
 const auto& id=runtimeMonitor.data();const auto& rec=deploymentOriginReceipt;
 std::fprintf(file,"hud_deployment_origin_search/v1 session=%u_%llu probes=%u uiStarts=%u cursorStarts=%u unknownStarts=%u skippedUi=%u skippedCursor=%u skippedUnknown=%u reason=probe_limit cursorAbsence=unknown diagnosticOnly=1\n",
  id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,rec.probes,rec.uiStarts,rec.cursorStarts,rec.unknownStarts,
  rec.skippedUi,rec.skippedCursor,rec.skippedUnknown);std::fclose(file);
}
static void ReportDeploymentCursorPhase(phaseprobe::Result result,uint32_t first,uint32_t end,uint32_t count,
 bool preDrawTicket,bool preDrawSource,float preDrawNativeX,bool ratioKnown,float ratio,bool translationSame)noexcept {
 if(appliedPositionLog.empty()||deploymentCursorPhase.reported>=phaseprobe::Probe::MaxMatches)return;
 ++deploymentCursorPhase.reported;
 FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);if(!file)return;
 const auto& identity=runtimeMonitor.data();
 std::fprintf(file,"hud_cursor_phase/v1 session=%u_%llu result=%u first=%u end=%u count=%u wholeBatch=%u preDrawTicket=%u preDrawSource=%u preDrawNativeX=%.9g selectedRatioKnown=%u selectedRatio=%.9g xTranslationSame=%u nativeFallbackDraw=unknown cursorPosition=not_recorded diagnosticOnly=1\n",
  identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,unsigned(result),first,end,count,
  unsigned(first==0&&end==count),unsigned(preDrawTicket),unsigned(preDrawSource),preDrawSource?double(preDrawNativeX):0.0,
  unsigned(ratioKnown),ratioKnown?double(ratio):0.0,unsigned(ratioKnown&&translationSame));std::fclose(file);
}
// Append provenance is diagnostic only; copied fields outlive native stack frames.
enum class CoverTraceLane : unsigned { Other, GameplaySight, DeploymentSight, Count };
struct CoverSample {
 uint64_t generation=0;uint32_t quad=0,first=0,end=0,transform=0;unsigned matches=0;
 hudpicturesource::Evidence picture{};
 CoverTraceLane lane=CoverTraceLane::Other;
};
static CoverSample coverSample;
struct CoverTraceBudget {unsigned samples=0,searches=0;uint32_t nodes[8]{};};
static CoverTraceBudget coverTraceBudgets[unsigned(CoverTraceLane::Count)]{};
static uint64_t directCoverGeneration=0,directCoverSerial=0;
static uint32_t directCoverQuad=0,directCoverNode=0;
static void ObserveCoverSource(const hud_batch::Production& p,uint64_t generation,const HudSavedFrame* f,
 const hudanchor::Runtime::Frame* frame)noexcept {
 if(appliedPositionLog.empty()||!p.valid||!p.guiScope||p.count<p.delta||!frame||
    frame->kind!=hudanchor::Runtime::FrameKind::Transform||!frame->inGame||
    (!frame->passiveAllowed&&!frame->deploymentSight)||
    !hudnative::isCenteredCanvas(frame->observed.parent))return;
 const auto lane=frame->deploymentSight?CoverTraceLane::DeploymentSight:
   frame->weaponGui?CoverTraceLane::GameplaySight:CoverTraceLane::Other;
 auto& budget=coverTraceBudgets[unsigned(lane)];
 if(budget.samples==8||budget.searches>=(lane==CoverTraceLane::Other?512u:256u))return;
 for(auto node:budget.nodes)if(node==frame->node)return;
 if(lane==CoverTraceLane::Other&&ReadCaptureScene(false)!=hudcapture::Scene::AliveUnarmed)return;
 ++budget.searches;
 Read read;const auto picture=hudpicturesource::inspect(f->ebp,__readfsdword(8),__readfsdword(4),exeBase,read);
 if(picture.status!=hudpicturesource::Status::Primary||!picture.sourceCoversCanvas)return;
 if(coverSample.generation==generation&&coverSample.quad==p.quad&&
    (coverSample.lane!=CoverTraceLane::Other||lane==CoverTraceLane::Other)){++coverSample.matches;return;}
 coverSample={generation,p.quad,p.count-p.delta,p.count,frame->node,1,picture,lane};
}
static void BatchObserve(DWORD event,const HudSavedFrame* f,DWORD tid,DWORD caller,hudapply::Outcome& outcome) {
 TrackingRead r;ByteRead b;uint32_t render=0;hud_batch::Identity id={};
 bool healthy=!state.invalid&&!state.stopped&&!acquisitionFault;
 if(!healthy){batch.fault();return;}
 if(event==3||event==4){
  hud_batch::Production p={};p.thread=tid;p.packet=f->eax;p.delta=event==3?6:3;
  bool qok=event==3?r(f->ebp-0x14,p.quad):(p.quad=f->edx,true);
  p.valid=qok&&(event!=4||f->edi==3)&&hud_batch::quad(r,b,rendererBase,p.quad,p.count)&&hud_batch::owners(r,exeBase,rendererBase,id,render);
  const auto scope=p.valid&&state.depth&&scopeSerials[state.depth-1]?
    hud_batch::readScopeHeader(r,state.frames[state.depth-1].node):hud_batch::ScopeHeader{};
  p.guiScope=p.valid&&state.depth&&hud_batch::observedGuiScopeFromHeader(r,exeBase,scope,
      scopeSerials[state.depth-1],state.thread==tid&&!state.invalid&&!state.stopped);
  p.eligible=p.valid&&state.depth&&hud_batch::producerFromHeader(r,b,exeBase,scope,scopeSerials[state.depth-1],id);
  p.valid=p.valid&&r.good; p.producer=id;
  const bool producerValid=p.eligible&&hud_batch::Core::validProducer(id);
  runtimeMonitor.production(p.valid,p.guiScope,producerValid,
      producerValid&&id.axis!=(id.fieldIndex<2?2u:1u));
  batch.production(p);
  // The saved UI stack slot only schedules a strict cursor-origin probe; it
  // never authorizes drawing. All state is session-bounded and diagnostic.
  // CURSOR_PHASE_PRODUCER_BEGIN
  if(p.valid&&(deploymentCursorPhase.scheduler.active||deploymentCursorPhase.late.active)){
   Read diagnosticRead;
   deploymentCursorPhase.producer(GetTickCount(),f->ebp,__readfsdword(8),__readfsdword(4),exeBase,batch,p,diagnosticRead);
  }
  // CURSOR_PHASE_PRODUCER_END
  // Deployment-only producer attribution; saved values never authorize draw.
  // The same generation/quad/thread must survive upload and final draw.
  if(p.valid&&p.count>=p.delta&&batch.batch.present&&!batch.batch.poisoned&&
     batch.batch.quad==p.quad&&batch.batch.thread==tid&&batch.batch.covered==p.count){
   bool firstAttributed=false;huddeploymentorigin::Origin firstOrigin=huddeploymentorigin::Origin::Unknown;
   if(p.count==p.delta){
    if(deploymentOriginReceipt.active&&!deploymentOriginReceipt.matches(batch.batch.generation,p.quad,tid)){
     ReportDeploymentOrigin("replaced",huddeploymentorigin::Origin::Unknown,false,false,false,0,0,false);
     deploymentOriginReceipt.abandon();
    }
    const DWORD now=GetTickCount();
    if(deploymentOriginReceipt.probe(now)){
     Read diagnosticRead;const uint32_t sceneOwner=huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead);
     if(!sceneOwner)deploymentOriginReceipt.stopBurst();
     else {
      const auto identity=huddeploymentorigin::identity(exeBase,id.manager,diagnosticRead);
      firstOrigin=huddeploymentorigin::classify(f->ebp,__readfsdword(8),__readfsdword(4),exeBase,identity,diagnosticRead);
      if(huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead)!=sceneOwner)deploymentOriginReceipt.stopBurst();
      else {
       if(firstOrigin==huddeploymentorigin::Origin::Ui)
        deploymentCursorPhase.arm(now,f->ebp,__readfsdword(8),__readfsdword(4),tid,exeBase,id.manager,diagnosticRead);
       const bool accepted=deploymentOriginReceipt.acceptFirst(firstOrigin);
       if(accepted&&deploymentOriginReceipt.begin(now,batch.batch.generation,p.quad,tid,sceneOwner)){
        deploymentOriginReceipt.started(firstOrigin);firstAttributed=true;
       }
       if(deploymentOriginReceipt.takeExhaustion())ReportDeploymentOriginSearch();
      }
     }
    }
   }
   if(deploymentOriginReceipt.matches(batch.batch.generation,p.quad,tid)){
    // Once the interval limit is exhausted the receipt is truncated anyway;
    // do not report an unread scene as a demonstrated scene change.
    bool sceneOk=deploymentOriginReceipt.intervals>=huddeploymentorigin::Receipt::MaxIntervals;
    huddeploymentorigin::Origin origin=huddeploymentorigin::Origin::Unknown;
    if(firstAttributed){sceneOk=true;origin=firstOrigin;}
    else if(deploymentOriginReceipt.intervals<huddeploymentorigin::Receipt::MaxIntervals){
     Read diagnosticRead;sceneOk=huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead)==deploymentOriginReceipt.sceneOwner;
     if(sceneOk){const auto identity=huddeploymentorigin::identity(exeBase,id.manager,diagnosticRead);
      origin=huddeploymentorigin::classify(f->ebp,__readfsdword(8),__readfsdword(4),exeBase,identity,diagnosticRead);
      sceneOk=huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead)==deploymentOriginReceipt.sceneOwner;}
    }
    deploymentOriginReceipt.production(batch.batch.generation,p.quad,tid,p.count-p.delta,p.count,sceneOk,origin);
   }
  }else if(deploymentOriginReceipt.active)deploymentOriginReceipt.flags|=huddeploymentorigin::Receipt::Gap;
  if(groupCapture.active&&!groupCapture.closed){if(p.valid)groupCapture.production(p.delta);else groupCapture.faults|=hudcapture::GroupCapture::Missing;}
  if(p.valid&&p.count>=p.delta){
   edgeGroups.production(batch.batch.generation,p.quad,p.count-p.delta,p.delta);
   for(unsigned i=0;i<p.delta&&edgeGroups.active;++i){uint32_t x=0,y=0;float xf=0,yf=0;
    if(uint64_t(p.packet)+44*i+4>UINT32_MAX||!r(p.packet+44*i,x)||!r(p.packet+44*i+4,y)){edgeGroups.reject();break;}
    std::memcpy(&xf,&x,4);std::memcpy(&yf,&y,4);edgeGroups.vertex(xf,yf);
   }
  }else edgeGroups.reject();

  const auto mapScope=p.valid&&state.depth&&state.thread==tid&&!state.invalid&&!state.stopped?MapScopeMask(scope):MapScopeEvidence{};
  if(mapScope.node)ObserveWideMapAppend(mapScope,p,tid);
  if(mapContextDiag.active&&mapContextDiag.map.tid==tid&&p.valid&&p.count>=p.delta&&mapScope.node&&mapScope.node==mapContextDiag.map.map&&MapDiagScopeCurrent()){
   mapdiag::Append observed;observed.generation=batch.batch.generation;observed.count=p.count;observed.delta=p.delta;observed.quad=p.quad;observed.mask=mapScope.mask;
   if(!mapContextDiag.appends){Read isolated;observed.packetReadable=unsigned(p.packet&&p.packet<=UINT32_MAX-7&&isolated(p.packet,observed.firstX)&&isolated(p.packet+4,observed.firstY));
    const auto* nearest=edgeGroups.top();if(nearest){observed.nearestFrame=nearest->frame;observed.nearestKind=uint32_t(nearest->kind);observed.nearestContext=CaptureDiagContext(nearest->frame);}}
   mapContextDiag.append(tid,mapScope.node,observed);
  }
  if(p.valid&&p.count==p.delta&&(appliedCount<8||groupCapture.groups<hudcapture::GroupCapture::MaxGroups||groupCapture.active||rootReceipt.batches<hudroot::Journal::MaxBatches)){static DWORD lastScenePoll=0;DWORD now=GetTickCount();if(!lastScenePoll||DWORD(now-lastScenePoll)>=100){lastScenePoll=now;RefreshCaptureScene();}}
  if(p.valid&&batch.batch.present&&!batch.batch.poisoned&&batch.batch.quad==p.quad&&batch.batch.thread==tid&&batch.batch.covered==p.count&&
     (rootReceipt.active||rootReceipt.batches<hudroot::Journal::MaxBatches)){
   if(p.count==p.delta&&rootReceipt.active)ReportRootReceipt("replaced");
   const bool rootWindow=rootReceipt.wantsSnapshot(batch.batch.generation,p.quad,p.count,p.delta)&&LayoutCaptureOpen();
   // EBP and TEB bounds belong to this live producer thread; do not walk any
   // saved frame during upload/final draw. Omitted or malformed EBP chains are
   // diagnostic unknown and cannot affect HUD classification or drawing.
   const DWORD frame=rootWindow?f->ebp:0,low=rootWindow?__readfsdword(8):0,high=rootWindow?__readfsdword(4):0;
   Read diagnosticRead;rootReceipt.observe(rootWindow,batch.batch.generation,p.quad,p.count,p.delta,exeBase,id.manager,tid,edgeGroups,state,scopeSerials,splitScopes,diagnosticRead,frame,low,high);
  }
  if(p.valid&&(groupCapture.active||appliedCount<8)&&LayoutCaptureOpen()){Read diagnosticRead;splitScopes.hydrate(exeBase,diagnosticRead);layoutIntervals.observe(batch.batch.generation,p.quad,p.count,p.delta,state,scopeSerials,exeBase,diagnosticRead,&splitScopes);}
  const auto* layoutFrame=edgeGroups.top();
  ObserveCoverSource(p,batch.batch.generation,f,layoutFrame);
  const bool currentLayout=p.valid&&p.guiScope&&state.thread==tid&&edgeGroups.active&&!edgeGroups.broken&&layoutFrame&&layoutFrame->node==scope.node;
  const bool directCover=currentLayout&&layoutFrame->directCanvasPicture;
  const uint64_t directSerial=directCover?scopeSerials[state.depth-1]:0;
  const bool weaponGui=p.valid&&state.thread==tid&&edgeGroups.active&&!edgeGroups.broken&&layoutFrame&&layoutFrame->weaponGui;
  // Direct full-canvas Picture role is isolated to a complete one-plane batch.
  // Every append still needs the same scope, and the upload/geometry gates are unchanged.
  if(directCover&&p.count==p.delta){
   directCoverGeneration=batch.batch.generation;directCoverQuad=p.quad;directCoverNode=scope.node;directCoverSerial=directSerial;
  }
  const bool directCoverBatch=directCover&&p.count<=6&&directCoverGeneration==batch.batch.generation&&
   directCoverQuad==p.quad&&directCoverNode==scope.node&&directSerial==directCoverSerial;
  bool cornerPacket=currentLayout&&layoutFrame->deploymentCorner;
  if(!cornerPacket&&p.valid&&p.guiScope&&layoutFrame&&layoutFrame->deploymentCorner&&edgeGroups.active&&
     layoutFrame->kind==hudanchor::Runtime::FrameKind::Split){
   // The producer stack tracks Transform/Map only. A current paired
   // Transform can surround additional proved passive Split scopes.
   const auto paired=hudroot::pairedProducerScope(edgeGroups,state,scopeSerials,tid);
   if(paired.serial&&paired.trailingSplit&&paired.node==scope.node){
    const auto& enclosing=edgeGroups.frames[paired.stackIndex];
    cornerPacket=enclosing.kind==hudanchor::Runtime::FrameKind::Transform&&enclosing.deploymentCorner&&
     enclosing.inGame&&enclosing.passiveAllowed&&!enclosing.blocked;
    for(unsigned i=paired.stackIndex+1;cornerPacket&&i<edgeGroups.depth;++i){
     const auto& split=edgeGroups.frames[i];
     cornerPacket=split.kind==hudanchor::Runtime::FrameKind::Split&&split.deploymentCorner&&
      split.inGame&&split.passiveAllowed&&!split.blocked&&split.layout.valid&&split.layout.nativeSplit;
    }
   }
  }
  const bool deploymentCoverPacket=directCover&&layoutFrame->deploymentSight&&p.delta==6;
  if(!fastPackets.observe(batch.batch.generation,p,mapScope.mask,mapScope.node,r,
      weaponGui||directCoverBatch||deploymentCoverPacket,directCover,cornerPacket,deploymentCoverPacket)&&p.valid){
   batch.batch.poisoned=true;batch.ticket.valid=false;}
  ObserveMapDrawEvidence(mapScope,p,tid);

  hudbatchmath::Source source;bool captured=p.valid&&CaptureSource(r,b,render,source);
  if(p.count>=p.delta)emission.observe(batch.batch.generation,p.count-p.delta,p.count,captured?&source:nullptr);else emission.reset();
  return;
 }
 if(event==5){
  hud_batch::Upload u={};u.quad=f->ebx;u.thread=tid;u.flushFrame=f->ebp;u.lockResult=f->eax;u.zeroSentinel=f->edi;
  u.valid=hud_batch::quad(r,b,rendererBase,u.quad,u.count)&&r(u.quad+0x58,u.start)&&r(u.quad+0x108094,u.wrapper)&&u.wrapper&&u.wrapper<=0xffffffd3u&&r(u.wrapper+8,u.nativeVB)&&r(u.wrapper+0x28,u.stride)&&r(u.wrapper+0xc,u.lockCount);
  if((groupCapture.active||appliedCount<8)&&LayoutCaptureOpen()){Read diagnosticRead;layoutIntervals.verify(batch.batch.generation,u.quad,u.count,u.valid&&u.lockResult&&!u.zeroSentinel,diagnosticRead);}
  fastPackets.verifyUpload(batch,u,r);
  const auto uploadResult=batch.upload(u);
  Read isolated;
  mapDrawEvidence.upload(batch.batch.generation,u,uploadResult==hud_batch::Ok,isolated);
  if(deploymentOriginReceipt.matches(batch.batch.generation,u.quad,tid)){
   Read diagnosticRead;const bool sceneOk=huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead)==deploymentOriginReceipt.sceneOwner;
   deploymentOriginReceipt.upload(batch.batch.generation,u.quad,tid,u.count,uploadResult==hud_batch::Ok,sceneOk);
  }
  rootReceipt.upload(batch.batch.generation,u.quad,u.count,u.flushFrame,uploadResult==hud_batch::Ok,
      layoutIntervals.matches(batch.batch.generation,u.quad,u.count)&&layoutIntervals.uploaded);
  if(uploadResult!=hud_batch::Ok){fastPackets.uploaded=false;fastPackets.mapUploaded=false;fastPackets.weaponGuiUploaded=false;fastPackets.generalUploaded=false;}
  return;
 }
 if(event!=2)return;
 bool edgeCentered=false;
 hudmon::Kind monitorKind=hudmon::Kind::None;
 hud_batch::Draw d={};d.ordinary=caller==rendererBase+0x8d19a;d.quad=f->ebx;d.thread=tid;d.primitiveCount=f->edi;
 uint32_t nativeStart=0,device=0,wrapperStride=0;
 d.valid=d.ordinary&&hud_batch::quad(r,b,rendererBase,d.quad,d.count)&&r(f->ebp,d.flushFrame)&&r(f->ebp+0xc,d.type)&&r(f->ebp+0x10,d.start)&&r(d.quad+0x58,nativeStart)&&nativeStart==d.start&&
  r(d.quad+0x108094,d.wrapper)&&d.wrapper&&d.wrapper<=0xffffffd3u&&r(d.wrapper+0x28,wrapperStride)&&wrapperStride==44&&r(d.wrapper+8,d.nativeVB)&&r(d.wrapper+0xc,d.lockCount)&&hud_batch::owners(r,exeBase,rendererBase,id,render)&&render==f->esi&&r(render+0xc,device)&&device;
 d.owner=id;
 if(d.ordinary)runtimeMonitor.ordinary();
 GroupBefore(d,device,render);
 const bool mapDrawMatch=mapDrawEvidence.matches(batch.batch.generation,d.quad,d.thread);
 const bool deploymentOriginMatch=deploymentOriginReceipt.matches(batch.batch.generation,d.quad,tid);
 const bool cursorPhaseMatch=deploymentCursorPhase.late.matches(batch.batch.generation,d.quad,tid);
 auto& coverBudget=coverTraceBudgets[unsigned(coverSample.lane)];
 const bool tracedCover=d.ordinary&&coverBudget.samples<8&&coverSample.matches&&coverSample.quad==d.quad&&
  coverSample.generation==batch.batch.generation&&coverSample.end<=d.count;
 const bool diagnosticBatchTicket=(mapDrawMatch||deploymentOriginMatch||cursorPhaseMatch||tracedCover)&&
  batch.preliminary(d,batch.ticket,false)==hud_batch::Ok;
 const bool mapDrawTicket=mapDrawMatch&&diagnosticBatchTicket;
 const bool originBatchValidated=deploymentOriginMatch&&diagnosticBatchTicket;
 const bool cursorPhaseTicket=cursorPhaseMatch&&diagnosticBatchTicket;
 const uint32_t cursorPhaseNativeVB=cursorPhaseTicket?batch.ticket.source.nativeVB:0;
 float cursorPreDrawNativeX=0.f;bool cursorPreDrawSource=false;
 if(cursorPhaseTicket&&d.valid){Read diagnosticRead;hudbatchmath::Source source{};
  if(hudbatchmath::captureSource(diagnosticRead,rendererBase,render,1,source)&&!(source.dirty&1)){
   const auto rows=hudmath::sourceRows(source.world,source.view,source.projection);
   if(hudmath::finiteFloat(rows[0][0])&&rows[0][0]!=0.f){cursorPreDrawNativeX=rows[0][0];cursorPreDrawSource=true;}}
 }
 // Fresh whole-batch contracts, not a saved snapshot or single-Picture fiction.
 const auto candidates=hudapply::Admission::candidates(batch,d,fastPackets);
 // Keep interactive deployment controls in the native cursor and hit-test
 // coordinate space. The scene check uses the current native SpawnShow owner.
 Read sceneRead;
 const bool mixedCorner=candidates.completeGui&&
  fastPackets.mixedDeploymentCornerMatches(batch.batch.generation,d.quad,d.count);
 const bool anyCandidate=candidates.any()||mixedCorner;
 const auto scene=anyCandidate?hudanchor::readHudScene(exeBase,sceneRead):hudanchor::HudScene::Unknown;
 const auto coverScene=tracedCover&&!anyCandidate?hudanchor::readHudScene(exeBase,sceneRead):scene;
 const bool nativeDeployment=scene==hudanchor::HudScene::Deployment;
 const bool tickCandidate=candidates.tick,completeGui=candidates.completeGui,
     planeCandidate=candidates.plane,multiCandidate=candidates.multi;
 const bool slowGui=d.count>6&&completeGui&&fastPackets.slow&&!tickCandidate;
 const bool mapRelated=fastPackets.generation==batch.batch.generation&&fastPackets.quad==d.quad&&fastPackets.covered==d.count&&fastPackets.mapScopes;
 const bool mapBatchCandidate=candidates.map;
 const DWORD mapNow=mapRelated?GetTickCount():0;
 const bool sampleMap=mapRelated&&runtimeMonitor.wantsMapSample(fastPackets.mapVertices,mapNow);
 hudmon::MapAppendDetail mapSample;
 if(sampleMap){mapSample.sampledMs=mapNow;mapSample.drawOrdinal=static_cast<uint32_t>(runtimeMonitor.data().ordinaryDraws);
  mapSample.generation=static_cast<uint32_t>(batch.batch.generation);mapSample.scopeMask=fastPackets.mapScopes;
  mapSample.count=d.count;mapSample.appendCounts=(fastPackets.fast&65535u)|(fastPackets.slow<<16);
  mapSample.mapVertices=fastPackets.mapVertices;mapSample.flags=completeGui?1u:0u;
  if(fastPackets.mapAllMapScope&&fastPackets.mapScopeIdentity)mapSample.flags|=512;
  if(fastPackets.mapUploaded)mapSample.flags|=1024;
  if(mapBatchCandidate)mapSample.flags|=2048;
  if(fastPackets.mapBoundsCoverViewport())mapSample.flags|=4096;
  mapSample.decision=static_cast<uint32_t>(scene!=hudanchor::HudScene::Passive?hudmon::MapDecision::NotCandidate:
      (mapBatchCandidate?hudmon::MapDecision::MapHeightPreserving:
      (slowGui?hudmon::MapDecision::MultiSlowPreserved:
      (completeGui?hudmon::MapDecision::NotCandidate:hudmon::MapDecision::ProvenanceMissing))));
  if(fastPackets.mapBounds.valid&&fastPackets.mapBoundsComplete){mapSample.flags|=8;
   mapSample.minX=fastPackets.mapBounds.minX;mapSample.minY=fastPackets.mapBounds.minY;
   mapSample.maxX=fastPackets.mapBounds.maxX;mapSample.maxY=fastPackets.mapBounds.maxY;}
 }
 bool consumed=false,originMatrixKnown=false,originTranslationSame=false;
 float originNativeX=0.f,originSelectedX=0.f;
 unsigned coverKind=0,coverBatchReason=0,coverAdmission=UINT32_MAX;
 unsigned mixedCornerRuns=0;
 float coverX=0.f;
 bool coverMatrixKnown=false;
 const bool tracedCoverUploaded=tracedCover&&diagnosticBatchTicket;
 DWORD tracedScissorEnabled=0;RECT tracedScissor{};
 const bool tracedScissorValid=tracedCover&&ReadCoverScissor(device,tracedScissorEnabled,tracedScissor);
 hudbatchmath::DrawEvidence coverViewport{};
 if(tracedCover&&device){CaptureViewport(device,coverViewport);}
 const bool matchingPackets=fastPackets.valid&&fastPackets.generation==batch.batch.generation&&
  fastPackets.quad==d.quad&&fastPackets.covered==d.count;
 const bool tracedPlane=tracedCover&&matchingPackets;
 const bool cornerBatch=matchingPackets&&fastPackets.allDeploymentCorner;
 const bool coverBatch=fastPackets.deploymentCoverBatchMatches(batch.batch.generation,d.quad,d.count);
 const auto permission=hudanchor::drawPermission(scene,cornerBatch,coverBatch,mixedCorner);
 const bool candidate=(candidates.any()&&permission!=hudanchor::HudDrawPermission::Native)||
  permission==hudanchor::HudDrawPermission::MixedPassiveOverlay;
 if(nativeDeployment&&!appliedPositionLog.empty()){
  static bool reported=false;
  if(!reported){
   reported=true;
   const auto& id=runtimeMonitor.data();
   if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
    std::fprintf(file,"hud_deployment_native/v1 session=%u_%llu count=%u completeGui=%u route=native_pending\n",
     id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,d.count,unsigned(completeGui));
    std::fclose(file);
   }
  }
 }
 if(d.ordinary&&!candidate)runtimeMonitor.notApplicable();
 const bool ready=(candidate||(sampleMap&&d.valid))&&DeviceReadySafe(tid,device);
 if((candidate||(sampleMap&&d.valid))&&deviceTrace.availability(tid,device,ready,applyManager->monitorStats())){
  leafLayouts.clear();
  RecordDeviceTransition(ready?"ready":"unavailable");
 }
 if(candidate&&!ready)runtimeMonitor.unsupported(hudmon::Reason::DeviceUnavailable);
 if(ready){
  hudbatchmath::Source source;hudbatchmath::DrawEvidence evidence;
  const bool captured=CaptureSource(r,b,render,source);CaptureViewport(device,evidence);
  if(evidence.viewportObserved&&!evidence.x&&!evidence.y&&evidence.width==evidence.targetWidth&&evidence.height==evidence.targetHeight){
   edgeGroups.width=float(evidence.width);edgeGroups.height=float(evidence.height);
  }else edgeGroups.reject();
  if(sampleMap){if(captured){const auto rows=hudmath::sourceRows(source.world,source.view,source.projection);
    if(hudmath::finiteFloat(rows[0][0])&&hudmath::finiteFloat(rows[1][1])){mapSample.flags|=2;mapSample.sourceX=rows[0][0];mapSample.sourceY=rows[1][1];}}
   if(evidence.viewportObserved){mapSample.flags|=4;mapSample.viewportWidth=evidence.width;mapSample.viewportHeight=evidence.height;
    if(!evidence.x&&!evidence.y&&evidence.width==evidence.targetWidth&&evidence.height==evidence.targetHeight)mapSample.flags|=256;}}
  if(candidate)StreamEvidence(device,d);
  if(candidate&&d.streamChecked&&d.declarationFloat3&&d.ordinaryFrequency&&d.streamVB==d.nativeVB&&!d.streamOffset&&d.streamStride==44){
   const auto shader=CaptureShader(tid,device);d.shaderValue=logData.shaders.latestShader;d.shaderStructural=shader.inspection.accepted;
   runtimeMonitor.coordinateObservation(captured,evidence.viewportObserved,evidence.x,evidence.y,
       evidence.width,evidence.height,evidence.targetWidth,evidence.targetHeight);
   if(!acquisitionFault){
    DWORD halfPixel=0;bool nativeHalfPixel=ReadWord(rendererBase+0x1dd4f0,halfPixel)&&halfPixel==0x3f000000;
    hudapply::Admission::Decision decision;
    const bool singleFastPlane=d.count==6&&fastPackets.matches(batch.batch.generation,d.quad,d.count);
    auto a=hudapply::Admission::resolve(batch,d,candidates,emission,captured?&source:nullptr,evidence,fastPackets.planes[0],
        singleFastPlane,fastPackets,nativeHalfPixel,
        reinterpret_cast<IDirect3DDevice9*>(device),decision,permission==hudanchor::HudDrawPermission::CoverOverlay,
        permission==hudanchor::HudDrawPermission::MixedPassiveOverlay);
    consumed=decision.route!=hudapply::Admission::DecisionRoute::None;
    const auto& canvasPolicy=decision.canvas;
    mixedCornerRuns=canvasPolicy.mixedHud.count;
    coverKind=unsigned(canvasPolicy.kind);coverBatchReason=unsigned(canvasPolicy.batchReason);
    coverAdmission=a.reason();coverX=canvasPolicy.rows[0][0];
    coverMatrixKnown=bool(canvasPolicy);
    if(a.valid()&&captured&&!mixedCornerRuns&&
       (deploymentOriginReceipt.matches(batch.batch.generation,d.quad,tid)||cursorPhaseTicket)){
     const auto nativeRows=hudmath::sourceRows(source.world,source.view,source.projection);
     const auto& selectedRows=decision.route==hudapply::Admission::DecisionRoute::Tick?decision.tick.rows:canvasPolicy.rows;
     originNativeX=nativeRows[0][0];originSelectedX=selectedRows[0][0];originMatrixKnown=true;
     originTranslationSame=hudmath::finiteFloat(nativeRows[0][3])&&hudmath::finiteFloat(selectedRows[0][3])&&
       std::fabs(nativeRows[0][3]-selectedRows[0][3])<0.000001f;
    }
    // Independent, bounded deployment evidence. Sampling does not authorize
    // input or drawing, inspect cursor positions, or change existing policy.
    static huddeployment::Gate deploymentGate;huddeployment::Event deploymentEvent;
    huddeployment::InputSnapshot deploymentInput{};bool deploymentSample=false;
    if(a.valid()&&captured&&evidence.viewportObserved&&!evidence.x&&!evidence.y&&
       !appliedPositionLog.empty()&&deploymentGate.due(GetTickCount())){
     Read diagnosticRead;
     if(hudanchor::readHudScene(exeBase,diagnosticRead)==hudanchor::HudScene::Deployment){
      deploymentInput=huddeployment::inputSnapshot(exeBase,diagnosticRead);
      const auto nativeRows=hudmath::sourceRows(source.world,source.view,source.projection);
      deploymentEvent.route=uint32_t(decision.route);deploymentEvent.kind=uint32_t(a.kind());
      deploymentEvent.width=evidence.width;deploymentEvent.height=evidence.height;
      deploymentEvent.targetWidth=evidence.targetWidth;deploymentEvent.targetHeight=evidence.targetHeight;
      deploymentEvent.nativeX=nativeRows[0][0];
      deploymentEvent.selectedX=decision.route==hudapply::Admission::DecisionRoute::Tick?decision.tick.rows[0][0]:canvasPolicy.rows[0][0];
      const float selectedOffset=decision.route==hudapply::Admission::DecisionRoute::Tick?decision.tick.rows[0][3]:canvasPolicy.rows[0][3];
      deploymentEvent.translationSame=hudmath::finiteFloat(nativeRows[0][3])&&hudmath::finiteFloat(selectedOffset)&&
       std::fabs(nativeRows[0][3]-selectedOffset)<0.000001f;
      deploymentEvent.mapRelated=mapRelated;deploymentSample=huddeployment::valid(deploymentEvent);
     }
    }
    if(sampleMap){
     if(canvasPolicy){
      mapSample.decision=static_cast<uint32_t>(mapBatchCandidate?
       (canvasPolicy.kind==hudapply::Kind::FullCanvas?hudmon::MapDecision::MapFullscreenPreserved:hudmon::MapDecision::MapHeightPreserving):
       (canvasPolicy.kind==hudapply::Kind::GeneralGuiQuad?hudmon::MapDecision::GeneralGui:
       (canvasPolicy.kind==hudapply::Kind::OverscanCanvas?hudmon::MapDecision::Overscan:hudmon::MapDecision::FullCanvas)));
      mapSample.flags|=128;mapSample.targetX=canvasPolicy.rows[0][0];mapSample.targetY=canvasPolicy.rows[1][1];
      mapSample.targetOffsetX=canvasPolicy.rows[0][3];mapSample.targetOffsetY=canvasPolicy.rows[1][3];
     }else if(mapBatchCandidate||multiCandidate||planeCandidate){mapSample.decision=static_cast<uint32_t>(
       canvasPolicy.batchReason==hudapply::BatchGeometryReason::Mixed?hudmon::MapDecision::MixedPreserved:
       (mapBatchCandidate&&canvasPolicy.batchReason==hudapply::BatchGeometryReason::MapScope?hudmon::MapDecision::MapReceiptPreserved:
       (canvasPolicy.reason==hudapply::AdmissionReason::Math?hudmon::MapDecision::SourceMissing:hudmon::MapDecision::GeometryPreserved)));}
    }

    if(decision.route==hudapply::Admission::DecisionRoute::Tick){
     monitorKind=hudmon::Kind::Tick;++logData.corrective.tickAttempts;
     const auto& certificate=decision.tick;
     const auto& certifiedViewport=decision.viewport;
     if(sampleMap&&certificate){mapSample.decision=static_cast<uint32_t>(hudmon::MapDecision::NativeTick);mapSample.flags|=128;
      mapSample.targetX=certificate.rows[0][0];mapSample.targetY=certificate.rows[1][1];
      mapSample.targetOffsetX=certificate.rows[0][3];mapSample.targetOffsetY=certificate.rows[1][3];}
     runtimeMonitor.tickCoordinateResult(static_cast<uint32_t>(certificate.reason),
         static_cast<uint32_t>(certificate.mathFailure));
     if(runtimeMonitor.sample())logData.math.record(batch.batch.producer.fieldIndex,batch.batch.generation,captured?&source:nullptr,evidence,certificate,batch.batch.fieldMask,!batch.batch.pure);
     ++logData.corrective.tickReasons[a.reason()];runtimeMonitor.admission(monitorKind,a.reason());
      if(a.reason()==static_cast<unsigned>(hudapply::AdmissionReason::Shader))runtimeMonitor.shaderRejected(monitorKind,batch.batch.generation,d.shaderValue,shader.inspection,shader.diagnostic);
     if(a.valid())++logData.corrective.tickAdmitted;else ++logData.corrective.tickRejected;
     if(a.valid()){
      edgeCentered=a.kind()==hudapply::Kind::NativeTick&&hudanchor::centeredRows(certificate.rows,certifiedViewport);
      auto* probe=BeginAppliedProbe(d.shaderValue,static_cast<DWORD>(a.kind()),mapRelated?fastPackets.mapScopes:0,evidence.width,evidence.height);
      ApplySafe(tid,reinterpret_cast<IDirect3DDevice9*>(device),&d,&a,&outcome,probe);
      if(!acquisitionFault&&deviceTrace.firstDraw(tid,device,evidence,outcome,*applyManager))RecordDeviceTransition("first_primary_draw");
      RecordAppliedProbe(probe,outcome,source,d,batch.batch.generation,batch.batch.fieldMask);
      runtimeMonitor.outcome(monitorKind,outcome.applied,outcome.submitted,static_cast<int32_t>(outcome.draw),static_cast<int32_t>(outcome.restore),
          outcome.disposition==hudapply::Disposition::RestorationFailed,outcome.disposition==hudapply::Disposition::Busy,
          static_cast<uint32_t>(outcome.protection),strcmp(outcome.reason,"setup_failed")==0,applyManager->isQuarantined());
     }
    }else{
     monitorKind=hudmon::Kind::Canvas;++logData.corrective.canvasAttempts;
     ++logData.corrective.canvasReasons[a.reason()];runtimeMonitor.admission(monitorKind,a.reason());
      if(a.reason()==static_cast<unsigned>(hudapply::AdmissionReason::Shader))runtimeMonitor.shaderRejected(monitorKind,batch.batch.generation,d.shaderValue,shader.inspection,shader.diagnostic);
     if(a.valid())++logData.corrective.canvasAdmitted;else ++logData.corrective.canvasRejected;
     if(a.valid()){
      const bool heightPreserving=a.kind()==hudapply::Kind::GeneralGuiQuad;
      edgeCentered=heightPreserving&&!canvasPolicy.mixedHud.count&&
       hudanchor::centeredRows(canvasPolicy.rows,canvasPolicy.plan.viewport);
      const auto policy=heightPreserving?hudmon::CanvasPolicy::GeneralGuiQuad:
          (a.kind()==hudapply::Kind::OverscanCanvas?hudmon::CanvasPolicy::OverscanCanvas:hudmon::CanvasPolicy::FullCanvas);
      runtimeMonitor.canvasPolicyAdmitted(policy);
      auto* probe=mixedCornerRuns?nullptr:BeginAppliedProbe(d.shaderValue,static_cast<DWORD>(a.kind()),
       mapRelated?fastPackets.mapScopes:0,evidence.width,evidence.height);
      ApplySafe(tid,reinterpret_cast<IDirect3DDevice9*>(device),&d,&a,&outcome,probe);
      if(!acquisitionFault&&deviceTrace.firstDraw(tid,device,evidence,outcome,*applyManager))RecordDeviceTransition("first_primary_draw");
      RecordAppliedProbe(probe,outcome,source,d,batch.batch.generation,batch.batch.fieldMask);
      // Cover draws have their own small sample budget, independent of ordinary HUD receipts.
      static unsigned weaponCoverSamples=0;
      if(a.kind()==hudapply::Kind::WeaponGuiQuad&&weaponCoverSamples<4&&!appliedPositionLog.empty()&&
         (captureWindow.armed||ReadCaptureScene(false)==hudcapture::Scene::AliveUnarmed)){
       ++weaponCoverSamples;
       const auto& id=runtimeMonitor.data();
       if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
        std::fprintf(file,"hud_weapon_cover/v1 session=%u_%llu viewport=%ux%u count=%u selectedX=%.9g selectedOffsetX=%.9g applied=%u submitted=%u drawHr=%08x restoreHr=%08x reason=%s\n",
         id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,evidence.width,evidence.height,d.count,
         double(canvasPolicy.rows[0][0]),double(canvasPolicy.rows[0][3]),unsigned(outcome.applied),
         unsigned(outcome.submitted),unsigned(outcome.draw),unsigned(outcome.restore),outcome.reason);
        std::fclose(file);
       }
      }
      runtimeMonitor.canvasPolicyOutcome(policy,outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&
          outcome.disposition==hudapply::Disposition::Submitted&&!applyManager->isQuarantined());
      runtimeMonitor.outcome(monitorKind,outcome.applied,outcome.submitted,static_cast<int32_t>(outcome.draw),static_cast<int32_t>(outcome.restore),
          outcome.disposition==hudapply::Disposition::RestorationFailed,outcome.disposition==hudapply::Disposition::Busy,
          static_cast<uint32_t>(outcome.protection),strcmp(outcome.reason,"setup_failed")==0,applyManager->isQuarantined());
     }
    }
    if(deploymentSample&&!mixedCornerRuns&&outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&
       outcome.disposition==hudapply::Disposition::Submitted&&!applyManager->isQuarantined()){
     Read diagnosticRead;
     if(hudanchor::readHudScene(exeBase,diagnosticRead)==hudanchor::HudScene::Deployment){
      const auto after=huddeployment::inputSnapshot(exeBase,diagnosticRead);
      deploymentEvent.inputValid=huddeployment::stable(deploymentInput,after);
      deploymentEvent.branch=deploymentEvent.inputValid?after.branch:huddeployment::InputBranch::Unknown;
      if(deploymentGate.pending(deploymentEvent)){
       FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO);bool recorded=false;
       if(file){const auto& identity=runtimeMonitor.data();
        const int written=std::fprintf(file,"hud_deployment_draw/v1 session=%u_%llu scene=deployment route=%u kind=%u viewport=%ux%u target=%ux%u xScaleRatio=%.9g xTranslationSame=%u mapRelated=%u inputViewBranch=%u inputViewStable=%u submitted=1 restore=1 viewportPost=unknown inputDrawAssociation=unknown diagnosticOnly=1\n",
         identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,deploymentEvent.route,deploymentEvent.kind,
         deploymentEvent.width,deploymentEvent.height,deploymentEvent.targetWidth,deploymentEvent.targetHeight,
         double(deploymentEvent.selectedX/deploymentEvent.nativeX),unsigned(deploymentEvent.translationSame),unsigned(deploymentEvent.mapRelated),
         unsigned(deploymentEvent.branch),unsigned(deploymentEvent.inputValid));
        const int closed=std::fclose(file);recorded=written>0&&closed==0;}
       if(recorded)deploymentGate.recorded(deploymentEvent);else deploymentGate.failed();
      }
     }
    }
   }
  }else if(candidate)runtimeMonitor.unsupported(hudmon::Reason::StreamUnsupported);
 }
 // Include the live unarmed state used by vehicles, even on native fallback.
 static unsigned directCoverSamples=0;
 if(directCoverSamples<8&&d.ordinary&&directCoverGeneration==batch.batch.generation&&
    directCoverQuad==d.quad&&directCoverNode&&!appliedPositionLog.empty()){
  ++directCoverSamples;
  const auto& identity=runtimeMonitor.data();
  if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
   std::fprintf(file,"hud_direct_cover/v1 session=%u_%llu transform=%08x count=%u fast=%u slow=%u role=%u kind=%u admission=%u selectedX=%.9g submitted=%u reason=%s stage=%s\n",
    identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,directCoverNode,d.count,fastPackets.fast,fastPackets.slow,
    unsigned(fastPackets.weaponGuiBatchMatches(batch.batch.generation,d.quad,d.count)),coverKind,coverAdmission,double(coverX),
    unsigned(outcome.submitted),outcome.reason,outcome.setupStage);
   std::fclose(file);
  }
 }
 if(tracedCover){
  coverBudget.nodes[coverBudget.samples++]=coverSample.transform;
  const auto& identity=runtimeMonitor.data();const auto& picture=coverSample.picture;
  float source[4]{};std::memcpy(source,picture.source,sizeof source);
  if(!appliedPositionLog.empty())if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
   std::fprintf(file,"hud_picture_cover/v1 session=%u_%llu transform=%08x picture=%08x generation=%llu first=%u end=%u matches=%u count=%u source=%.4f,%.4f,%.4f,%.4f clip=%u,%08x,%08x,%08x,%08x direct=%u viewport=%u,%u,%u,%u scissor=%u,%u,%ld,%ld,%ld,%ld xyzReceipt=%u upload=%u weaponRole=%u kind=%u batchReason=%u admission=%u selectedX=%.9g submitted=%u reason=%s traceLane=%u scene=%u route=%u selectedMatrixKnown=%u\n",
    identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,coverSample.transform,picture.node,
    coverSample.generation,coverSample.first,coverSample.end,coverSample.matches,d.count,source[0],source[1],source[2],source[3],
    unsigned(picture.clipReadable),picture.clip[0],picture.clip[1],picture.clip[2],picture.clip[3],unsigned(picture.directPacket),
    coverViewport.x,coverViewport.y,coverViewport.width,coverViewport.height,unsigned(tracedScissorValid),tracedScissorEnabled,
    tracedScissor.left,tracedScissor.top,tracedScissor.right,tracedScissor.bottom,unsigned(tracedPlane),unsigned(tracedCoverUploaded),
    unsigned(fastPackets.weaponGuiBatchMatches(batch.batch.generation,d.quad,d.count)),
    coverKind,coverBatchReason,coverAdmission,double(coverX),unsigned(outcome.submitted),outcome.reason,
    unsigned(coverSample.lane),unsigned(coverScene),unsigned(permission),unsigned(coverMatrixKnown));
   if(tracedPlane){
    for(unsigned i=coverSample.first;i<coverSample.end;++i)
     std::fprintf(file,"hud_picture_cover_vertex/v1 session=%u_%llu generation=%llu index=%u xyz=%08x,%08x,%08x\n",
      identity.pid,(uint64_t(identity.creationHigh)<<32)|identity.creationLow,coverSample.generation,i,
      fastPackets.mapPositionBits[i][0],fastPackets.mapPositionBits[i][1],fastPackets.mapPositionBits[i][2]);
   }
   std::fclose(file);
  }
  coverSample={};
 }
 static unsigned deploymentCornerSamples=0;
 if(deploymentCornerSamples<24&&nativeDeployment&&matchingPackets&&d.ordinary&&
    fastPackets.deploymentCornerVertices&&!appliedPositionLog.empty()){
  ++deploymentCornerSamples;
  const auto& id=runtimeMonitor.data();
  if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
   std::fprintf(file,"hud_deployment_corner/v1 session=%u_%llu generation=%llu count=%u cornerVertices=%u route=%u runs=%u completeGui=%u selectedMatrixKnown=%u selectedX=%.9g submitted=%u drawHr=%08x restoreHr=%08x reason=%s\n",
    id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,batch.batch.generation,d.count,
    fastPackets.deploymentCornerVertices,unsigned(permission),mixedCornerRuns,unsigned(completeGui),
    unsigned(coverMatrixKnown),double(coverX),unsigned(outcome.submitted),unsigned(outcome.draw),unsigned(outcome.restore),outcome.reason);
   std::fclose(file);
  }
 }
 static unsigned vehicleCoverSamples=0;
 if(vehicleCoverSamples<6&&d.ordinary&&!mapRelated&&!nativeDeployment&&!appliedPositionLog.empty()&&
    fastPackets.valid&&fastPackets.hasCoverPacket&&fastPackets.generation==batch.batch.generation&&
    fastPackets.quad==d.quad&&fastPackets.covered==d.count&&ReadCaptureScene(false)==hudcapture::Scene::AliveUnarmed){
  ++vehicleCoverSamples;
  const auto& id=runtimeMonitor.data();
  if(FILE* file=_wfsopen(appliedPositionLog.c_str(),L"a",_SH_DENYNO)){
   std::fprintf(file,"hud_vehicle_cover/v1 session=%u_%llu count=%u fast=%u slow=%u weaponRole=%u completeGui=%u kind=%u batchReason=%u admission=%u selectedX=%.9g submitted=%u protection=%u reason=%s\n",
    id.pid,(uint64_t(id.creationHigh)<<32)|id.creationLow,d.count,fastPackets.fast,fastPackets.slow,
    unsigned(fastPackets.weaponGuiBatchMatches(batch.batch.generation,d.quad,d.count)),unsigned(completeGui),
    coverKind,coverBatchReason,coverAdmission,double(coverX),unsigned(outcome.submitted),unsigned(outcome.protection),outcome.reason);
   std::fclose(file);
  }
 }
 if(sampleMap){if(outcome.submitted)mapSample.flags|=16;if(outcome.applied)mapSample.flags|=32;
  if(outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&outcome.disposition==hudapply::Disposition::Submitted)mapSample.flags|=64;
  runtimeMonitor.mapSample(mapSample);}
 edgeGroups.draw(batch.batch.generation,d.quad,d.count,edgeCentered&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&outcome.disposition==hudapply::Disposition::Submitted&&!mapRelated);
 if(slowGui&&!(edgeCentered&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&
    outcome.disposition==hudapply::Disposition::Submitted))runtimeMonitor.slowGuiPreserved();
 GroupAfter(outcome);
 ReportMapDrawEvidence(d,mapDrawTicket,outcome);
 if(d.ordinary&&rootReceipt.finalDraw(batch.batch.generation,d.quad,d.count,d.flushFrame))ReportRootReceipt("finalDraw",&d,&outcome);
 if(d.ordinary&&deploymentOriginReceipt.matches(batch.batch.generation,d.quad,tid)){
  Read diagnosticRead;const bool sceneOk=huddeploymentorigin::deploymentOwner(exeBase,diagnosticRead)==deploymentOriginReceipt.sceneOwner;
  const bool applied=!mixedCornerRuns&&outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&
   outcome.disposition==hudapply::Disposition::Submitted&&!applyManager->isQuarantined();
  const auto origin=deploymentOriginReceipt.finish(batch.batch.generation,d.quad,tid,d.count,originBatchValidated,sceneOk);
  ReportDeploymentOrigin("final",origin,candidates.completeGui,applied,originMatrixKnown,originNativeX,originSelectedX,originTranslationSame);
 }
 if(d.ordinary&&cursorPhaseMatch){
  const uint32_t first=deploymentCursorPhase.late.first,end=deploymentCursorPhase.late.end;
  const bool applied=!mixedCornerRuns&&outcome.applied&&outcome.submitted&&SUCCEEDED(outcome.draw)&&SUCCEEDED(outcome.restore)&&
   outcome.disposition==hudapply::Disposition::Submitted&&!applyManager->isQuarantined();
  const bool nativePending=outcome.disposition==hudapply::Disposition::NativeFallback&&applyManager->nativeFallbackSafe();
  Read diagnosticRead;const auto result=deploymentCursorPhase.finish(exeBase,batch,d,cursorPhaseTicket,cursorPhaseNativeVB,
    nativePending,applied,applied,applied,diagnosticRead);
  const bool ratioKnown=applied&&originMatrixKnown&&hudmath::finiteFloat(originNativeX)&&hudmath::finiteFloat(originSelectedX)&&
    originNativeX!=0.f&&hudmath::finiteFloat(originSelectedX/originNativeX);
  ReportDeploymentCursorPhase(result,first,end,d.count,cursorPhaseTicket,cursorPreDrawSource,cursorPreDrawNativeX,
    ratioKnown,ratioKnown?originSelectedX/originNativeX:0.f,originTranslationSame);
 }
 if(acquisitionFault){batch.fault();return;}
 if(!consumed)batch.draw(d); // every ordinary attempt consumes/rejects once
 if(outcome.protection!=hudapply::ProtectionReason::Count)++logData.corrective.protectionReasons[static_cast<unsigned>(outcome.protection)];
 if(outcome.disposition==hudapply::Disposition::Submitted)++logData.corrective.submitted;
 else if(outcome.disposition==hudapply::Disposition::RestorationFailed)++logData.corrective.restoreFaults;
 else if(outcome.disposition==hudapply::Disposition::Busy)++logData.corrective.busy;
 else ++logData.corrective.nativeFallback;
}
static DWORD Observe(DWORD event,DWORD node,DWORD caller,const HudSavedFrame* f,HudSavedFrame* drawFrame=nullptr) {
 if(!authority)return 0;
 if(InterlockedCompareExchange(&gate,1,0)!=0){InterlockedExchange(&acquisitionFault,1);if(drawFrame)drawFrame->eax=E_PENDING;return event==2?1:0;}
 DWORD tid=GetCurrentThreadId();hudapply::Outcome outcome;
 // Layout owns the generated rectangle, before any Map/Picture/Text callback.
 // Exit restoration must run even when stop or acquisition has been requested.
 if(event<2){
  const bool enabled=!stopRequested&&!acquisitionFault&&!state.invalid&&(!owner||owner==tid);
  if(!event||!enabled||!TryPlainTransformExit(f))
   EdgeLayout(f,event==0,enabled,hudanchor::Runtime::FrameKind::Transform);
 }
 if(stopRequested){
  if(groupCapture.active){groupCapture.abandon();GroupBoundary(false,true);}
  bool drained=DrainSafe(tid);cacheLive=static_cast<LONG>(applyManager->cacheLive());
  if(drained)++logData.corrective.drainAcknowledged;
  runtimeMonitor.stop(drained);PublishMonitor(tid);
  gate=0;
  if(!drained&&drawFrame){drawFrame->eax=E_PENDING;return 1;}
  return 0;
 }
 if(owner && owner!=tid){InterlockedExchange(&acquisitionFault,1);state.invalid=true;}
 else {
  owner=tid;if(acquisitionFault)state.invalid=true;
  Read r;
  if(event==0){
   const unsigned before=state.depth;
   if(correctiveRequested)state.enterScope(tid,node);else state.enter(r,tid,exeBase,node);
   if(state.depth==before+1){
    if(scopeSerial==UINT64_MAX){state.invalid=true;batch.fault();}
    else {scopeSerials[before]=++scopeSerial;BindWideMapReceipt(tid,node,f->ebp,scopeSerial);}
   }
  }
  else if(event==1){if(!state.depth){batch.batch.poisoned=true;batch.ticket.valid=false;}state.leave(tid,node);}
  else if(event==2){if(correctiveRequested)state.drawScope(tid,rendererBase,caller);else state.draw(r,tid,exeBase,rendererBase,caller);}
  if(event<2){
   // Scope events have no batch work; retain their original health-fault edge.
   if(state.invalid||state.stopped||acquisitionFault)batch.fault();
  }else{
   BatchObserve(event,f,tid,caller,outcome);
  }
  if(event<3&&runtimeMonitor.sample())hud_log::Record(logData,state,exeBase,rendererBase,event,node,caller,f,tid,ReadWord,ReadByte);
 }
 cacheLive=static_cast<LONG>(applyManager->cacheLive());
 if(event==2&&!applyManager->nativeFallbackSafe()&&outcome.disposition==hudapply::Disposition::NativeFallback){
  outcome.disposition=hudapply::Disposition::RestorationFailed;outcome.restore=E_FAIL;
 }
 if(event==2)PublishMonitor(tid);
 gate=0;
 if(event==2&&drawFrame&&outcome.disposition!=hudapply::Disposition::NativeFallback){
  drawFrame->eax=outcome.disposition==hudapply::Disposition::Submitted?outcome.draw:
      (FAILED(outcome.restore)?outcome.restore:E_FAIL);return 1;
 }
 return 0;
}
static void ObserveSplit(const HudSavedFrame* f,bool entering)noexcept {
 DWORD error=GetLastError();
 if(authority&&InterlockedCompareExchange(&gate,1,0)==0){
  if(owner&&owner!=GetCurrentThreadId())splitScopes.fault=true;
  EdgeLayout(f,entering,!stopRequested&&!acquisitionFault&&(!owner||owner==GetCurrentThreadId()),hudanchor::Runtime::FrameKind::Split);
  if(!stopRequested&&(appliedCount<8||groupCapture.groups<hudcapture::GroupCapture::MaxGroups||groupCapture.active)&&(!captureWindow.armed||LayoutCaptureOpen())){Read read;if(entering){if(scopeSerial!=UINT64_MAX)splitScopes.enter(f->esi,f->ebp,exeBase,++scopeSerial,read,LayoutCaptureOpen());else splitScopes.fault=true;}
   else splitScopes.leave(f->esi,f->ebp);}else splitScopes.depth=0;
  gate=0;
 }else if(authority)splitScopes.fault=true;
 SetLastError(error);
}
extern "C" void __cdecl ObserveSplitEntry(const HudSavedFrame* f){ObserveSplit(f,true);}
extern "C" void __cdecl ObserveSplitExit(const HudSavedFrame* f){ObserveSplit(f,false);}
extern "C" void __cdecl ObserveEntry(const HudSavedFrame* f){DWORD e=GetLastError();Observe(0,f->esi,0,f);SetLastError(e);}
extern "C" void __cdecl ObserveExit(const HudSavedFrame* f){DWORD e=GetLastError();Observe(1,f->esi,0,f);SetLastError(e);}
extern "C" DWORD __cdecl ObserveDraw(HudSavedFrame* f){DWORD e=GetLastError(),caller=0;if(!ReadWord(f->ebp+4,caller))InterlockedExchange(&acquisitionFault,1);DWORD action=Observe(2,0,caller,f,f);SetLastError(e);return action;}
extern "C" void __cdecl ObserveFast(const HudSavedFrame* f){DWORD e=GetLastError();Observe(3,0,0,f);SetLastError(e);}
extern "C" void __cdecl ObserveSlow(const HudSavedFrame* f){DWORD e=GetLastError();Observe(4,0,0,f);SetLastError(e);}
extern "C" void __cdecl ObserveUpload(const HudSavedFrame* f){DWORD e=GetLastError();Observe(5,0,0,f);SetLastError(e);}
static void Patch(hudtx::Patch& p,DWORD at,DWORD to,const BYTE* original,DWORD size){
 p.address=reinterpret_cast<BYTE*>(at);p.length=size;
 for(DWORD i=0;i<size;++i){p.original[i]=original[i];p.replacement[i]=0x90;}
 p.replacement[0]=0xe9;DWORD relative=to-(at+5);memcpy(p.replacement+1,&relative,4);
}
// Initialize the read-only page before any callback becomes reachable. Product
// identity/build fields are populated only by an independently verified path.
static void MonitorInitializeBeforeHooks(DWORD renderer) {
 auto& m=runtimeMonitor.identityBeforeHooks();m.pid=GetCurrentProcessId();
 FILETIME created={},exited={},kernel={},user={};
 if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){
  m.creationLow=created.dwLowDateTime;m.creationHigh=created.dwHighDateTime;
 }
 m.rendererBase=renderer;m.renderer=static_cast<uint32_t>(hudmon::Renderer::ObservedUnverified);
 m.statusAddress=reinterpret_cast<DWORD>(hudtx::GetStatus());
 runtimeMonitor.publishIdentityBeforeHooks(HudMonitorPageV1,HudMonitorPageV2,HudMonitorPageV3,GetTickCount());
}
static bool SplitBodyMatches(DWORD base)noexcept {
 static const BYTE expected[]={0x55,0x8b,0xec,0x53,0x8b,0x5d,0x14,0x56,0x8b,0xf1,0x83,0x7e,0x08,0x00,0x57,0x8b,0x7d,0x18,0x74,0x16,0x8b,0x55,0x10,0x8b,0x4e,0x08,0x8b,0x01,0x57,0x53,0x52,0x8b,0x55,0x0c,0x52,0x8b,0x55,0x08,0x52,0xff,0x50,0x54,0x8b,0x45,0x10,0x8b,0x4d,0x0c,0x8b,0x55,0x08,0x57,0x53,0x50,0x51,0x52,0x8b,0xce,0xe8,0x31,0x63,0xff,0xff,0x5f,0x5e,0x5b,0x5d,0xc2,0x14,0x00};
 if(base>MAXDWORD-0x435936)return false;
 for(unsigned i=0;i<sizeof(expected);++i){DWORD value=0;if(!ReadByte(base+0x4358f0+i,value)||value!=expected[i])return false;}
 return true;
}
static DWORD InstallImpl(void* opaque,bool product=false) {
 hud_api::InstallArgs a={};__try {if(!opaque)return ERROR_INVALID_PARAMETER;a=*static_cast<hud_api::InstallArgs*>(opaque);}__except(EXCEPTION_EXECUTE_HANDLER){return ERROR_NOACCESS;}
 if(a.version!=hud_api::Version||a.size!=sizeof a)return ERROR_REVISION_MISMATCH;
 if(a.correctiveTestRequested>1 || (product&&!a.correctiveTestRequested))return ERROR_INVALID_PARAMETER;
 const auto* status=hudtx::GetStatus();
 if(status->installed)return ERROR_ALREADY_EXISTS;
 if(status->state==static_cast<LONG>(hudtx::State::Prepared)||status->state==static_cast<LONG>(hudtx::State::Busy))return ERROR_BUSY;
 MonitorInitializeBeforeHooks(a.renderer);
 int cpu[4];__cpuid(cpu,1);if(!(cpu[3]&(1<<24))||!(cpu[3]&(1<<25))||!IsProcessorFeaturePresent(PF_XMMI_INSTRUCTIONS_AVAILABLE))return ERROR_NOT_SUPPORTED;
 HMODULE gameModule=reinterpret_cast<HMODULE>(a.exe);
 if(gameModule!=GetModuleHandleW(nullptr))return ERROR_REVISION_MISMATCH;
 DWORD productBytes=product?hud_product::ModuleBytes(GetCurrentProcess(),a.exe):0;
 if((product&&(gameModule!=GetModuleHandleW(L"BF2.exe")||!productBytes||!hud_product::Validate(GetCurrentProcess(),a.exe,productBytes)))||
    (!product&&!hud_preflight::ValidateImage(GetCurrentProcess(),a.exe,hud_preflight::ImageKind::Executable)))return ERROR_REVISION_MISMATCH;
 const auto rendererKind=product?hud_preflight::ImageKind::ProductRenderer:hud_preflight::ImageKind::DiagnosticRenderer;
 if((product&&reinterpret_cast<HMODULE>(a.renderer)!=GetModuleHandleW(L"RendDX9.dll"))||
    !hud_preflight::ValidateImage(GetCurrentProcess(),a.renderer,rendererKind)){
  runtimeMonitor.identityBeforeHooks().renderer=static_cast<uint32_t>(hudmon::Renderer::Rejected);
  runtimeMonitor.publishIdentityBeforeHooks(HudMonitorPageV1,HudMonitorPageV2,HudMonitorPageV3,GetTickCount());return ERROR_REVISION_MISMATCH;
 }
 runtimeMonitor.identityBeforeHooks().renderer=static_cast<uint32_t>(hudmon::Renderer::LocalContractAccepted);
 if(product)hudmon::bindVerifiedProductBeforeHooks(runtimeMonitor,2,hudmon::Backend::Corrective,
     hud_product::PackagedRuntimeBuildIdentity,a.renderer,false);
 HMODULE self=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&InstallImpl),&self))return GetLastError();
 if(product)ConfigureAppliedLog(self);
 DWORD sb=reinterpret_cast<DWORD>(self);auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(sb);auto nt=reinterpret_cast<IMAGE_NT_HEADERS32*>(sb+dos->e_lfanew);
 if(!SplitBodyMatches(a.exe))return ERROR_REVISION_MISMATCH;
 hudtx::Plan plan={};plan.count=8;plan.rangeCount=15;
 const BYTE entry[]={0x8b,0x16,0x53,0x8b,0xce},leave[]={0x83,0x7e,0x04,0x00,0x74,0x16},draw[]={0x8b,0x55,0x10,0x8b,0x46,0x0c};
 Patch(plan.patches[0],a.exe+0x42d386,reinterpret_cast<DWORD>(&HudEntry),entry,5);
 Patch(plan.patches[1],a.exe+0x42d404,reinterpret_cast<DWORD>(&HudExit),leave,6);
 Patch(plan.patches[2],a.renderer+0x57f9,reinterpret_cast<DWORD>(&HudDraw),draw,6);
 const BYTE fast[]={0x8b,0xe5,0x5d,0xc2,0x18,0},slow[]={0x01,0x7a,0x60,0x83,0xee,1},upload[]={0x3b,0xc7,0x74,0x25,0x8b,0x53,0x60};
 Patch(plan.patches[3],a.renderer+0x8c1af,reinterpret_cast<DWORD>(&HudFast),fast,6);
 Patch(plan.patches[4],a.renderer+0x8cf9b,reinterpret_cast<DWORD>(&HudSlow),slow,6);
 Patch(plan.patches[5],a.renderer+0x8d0f5,reinterpret_cast<DWORD>(&HudUpload),upload,7);
 const BYTE splitEntry[]={0x8b,0x55,0x10,0x8b,0x4e,0x08},splitExit[]={0x8b,0x45,0x10,0x8b,0x4d,0x0c};
 Patch(plan.patches[6],a.exe+0x435904,reinterpret_cast<DWORD>(&HudSplitEntry),splitEntry,6);
 Patch(plan.patches[7],a.exe+0x43591a,reinterpret_cast<DWORD>(&HudSplitExit),splitExit,6);
 for(DWORD i=0;i<8;++i){plan.ranges[i].begin=reinterpret_cast<DWORD>(plan.patches[i].address);plan.ranges[i].end=plan.ranges[i].begin+plan.patches[i].length;}
 // Whole diagnostic image: includes callback code, C++ helper returns and stub tails.
 plan.ranges[8]={sb,sb+nt->OptionalHeader.SizeOfImage};
 plan.ranges[9]={a.renderer+0x8bc80,a.renderer+0x8cfb0};
 plan.ranges[10]={a.renderer+0x8cfd0,a.renderer+0x8d275};
 plan.ranges[11]={a.renderer+0x57e0,a.renderer+0x5820};
 plan.ranges[12]={a.renderer+0x14800,a.renderer+0x148b2};
 plan.ranges[13]={a.renderer+0x8bc10,a.renderer+0x8bc56};
 plan.ranges[14]={a.exe+0x4358f0,a.exe+0x435936};
 DWORD error=hudtx::Initialize({&HudStubActive,&cacheLive,&authority,&activeExports});if(error)return error;
 if(installModeSelected&&correctiveRequested!=(a.correctiveTestRequested!=0))return ERROR_NOT_SUPPORTED;
 correctiveRequested=a.correctiveTestRequested!=0;installModeSelected=true;applyManager=correctiveRequested?&applyOn:&applyOff;
 logData.corrective.requested=correctiveRequested?1:0;
 runtimeMonitor.identityBeforeHooks().drawMetricsAvailable=correctiveRequested?1:0;
 // Non-product diagnostic requests intentionally retain unknown identity fields.
 runtimeMonitor.publishIdentityBeforeHooks(HudMonitorPageV1,HudMonitorPageV2,HudMonitorPageV3,GetTickCount());
 exeBase=a.exe;rendererBase=a.renderer;
 ContinueSplitEntry=a.exe+0x43590a;ContinueSplitExit=a.exe+0x435920;
 ContinueEntry=a.exe+0x42d38b;ContinueSibling=a.exe+0x42d40a;ContinueEpilogue=a.exe+0x42d420;ContinueDrawEnd=a.renderer+0x580e;
 ContinueSlow=a.renderer+0x8cfa1;ContinueUploadNull=a.renderer+0x8d11e;ContinueUploadCopy=a.renderer+0x8d0fc;
 // Reinstallation intentionally unsupported: stale scopes cannot be revived.
 if(state.stopped)return ERROR_NOT_SUPPORTED;
 return hudtx::Prepare(hudtx::Op::Install,&plan);
}
static DWORD StopImpl(void*) {
 // Request only. Keep callbacks/authority installed until owner-thread ACK.
 InterlockedExchange(&stopRequested,1);
 if(applyManager->requestStop()!=hudapply::StopStatus::Drained)return ERROR_BUSY;
 if(InterlockedCompareExchange(&gate,1,0)!=0)return ERROR_BUSY;
 if(applyManager->cacheLive()!=0){InterlockedExchange(&gate,0);return ERROR_BUSY;}
 InterlockedExchange(&authority,0);
 state.stop();batch.stop();emission.reset();InterlockedExchange(&gate,0);
 return hudtx::Prepare(hudtx::Op::Remove,nullptr);
}
static DWORD SnapshotImpl(void* out) {
 if(!out)return ERROR_INVALID_PARAMETER;
 // Never take the Core gate while hooks can run: observation must not poison
 // acquisition through a competing snapshot. setupGate serializes controls.
 const hudtx::Status* tx=hudtx::GetStatus();
 if(tx->installed || tx->state!=static_cast<LONG>(hudtx::State::Idle) ||
    !tx->epoch || tx->completedEpoch!=tx->epoch ||
    InterlockedCompareExchange(&authority,0,0)!=0 ||
    InterlockedCompareExchange(&HudStubActive,0,0)!=0)return ERROR_NOT_READY;
 if(!state.stopped)return ERROR_NOT_READY;
 if(InterlockedCompareExchange(&gate,1,0)!=0)return ERROR_BUSY;
 hud_log::SealStopped(logData,state,hud_api::Version,static_cast<DWORD>(HudStubActive),static_cast<DWORD>(acquisitionFault));
 logData.batch=batch;
 DWORD result=ERROR_SUCCESS;__try {*static_cast<hud_api::Snapshot*>(out)=logData;}__except(EXCEPTION_EXECUTE_HANDLER){result=ERROR_NOACCESS;}
 InterlockedExchange(&gate,0);return result;
}
// Export counters cover control threads even while their PC is in an OS API.
// No callback/export throws C++ exceptions across an ABI boundary.
extern "C" __declspec(dllexport) DWORD WINAPI HudInstall(void* p){
 InterlockedIncrement(&activeExports);
 DWORD e=ERROR_BUSY;
 if(InterlockedCompareExchange(&setupGate,1,0)==0){try {e=InstallImpl(p);} catch(...) {e=ERROR_NOT_ENOUGH_MEMORY;} InterlockedExchange(&setupGate,0);}
 InterlockedDecrement(&activeExports);return e;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudInstallProduct(void* p){
 InterlockedIncrement(&activeExports);DWORD e=ERROR_BUSY;
 if(InterlockedCompareExchange(&setupGate,1,0)==0){try {e=InstallImpl(p,true);}catch(...){e=ERROR_NOT_ENOUGH_MEMORY;}InterlockedExchange(&setupGate,0);}
 InterlockedDecrement(&activeExports);return e;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudStop(void* p){
 InterlockedIncrement(&activeExports);
 DWORD e=ERROR_BUSY;
 if(InterlockedCompareExchange(&setupGate,1,0)==0){e=StopImpl(p);InterlockedExchange(&setupGate,0);}
 InterlockedDecrement(&activeExports);return e;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudSnapshot(void* p){
 InterlockedIncrement(&activeExports);DWORD e=ERROR_BUSY;
 if(InterlockedCompareExchange(&setupGate,1,0)==0){e=SnapshotImpl(p);InterlockedExchange(&setupGate,0);}
 InterlockedDecrement(&activeExports);return e;
}
// Explicit in-process diagnostic request only; existing bridge may call this.
// Not a remote injector/worker. No D3D and no render gate acquisition.
extern "C" __declspec(dllexport) DWORD WINAPI HudMonitorSamplesV1(void* p){
 InterlockedIncrement(&activeExports);DWORD n=0,e=ERROR_INVALID_PARAMETER;
 __try {if(p)n=*static_cast<DWORD*>(p);}__except(EXCEPTION_EXECUTE_HANDLER){n=0;}
 if(runtimeMonitor.requestSamples(n))e=ERROR_SUCCESS;
 InterlockedDecrement(&activeExports);return e;
}
extern "C" __declspec(dllexport) DWORD WINAPI HudStatus(void*){InterlockedIncrement(&activeExports);DWORD e=reinterpret_cast<DWORD>(hudtx::GetStatus());InterlockedDecrement(&activeExports);return e;}
extern "C" __declspec(dllexport) DWORD WINAPI HudApply(void*){InterlockedIncrement(&activeExports);InterlockedDecrement(&activeExports);return ERROR_NOT_SUPPORTED;}
BOOL WINAPI DllMain(HINSTANCE,DWORD,LPVOID){return TRUE;}

