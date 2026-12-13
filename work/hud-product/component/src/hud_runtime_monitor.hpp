#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "batch_shader_inspect.hpp"
namespace hudmon {
constexpr uint32_t Magic=0x314d4448, Version=1, PageWords=256, V2Version=2, PageV2Words=384, V3Version=3, PageV3Words=512;
enum class Backend:uint32_t { Unknown, Disabled, LegacyLayout, LegacyShader, Corrective };
enum class Kind:uint32_t { None, Tick, Canvas };
enum class CanvasPolicy:uint32_t { GeneralGuiQuad, FullCanvas, OverscanCanvas, Count };
enum class Reason:uint32_t {
 None, NotApplicable, AdmissionProvenance, AdmissionMath, AdmissionGeometry,
 AdmissionShader, AdmissionDevice, StreamUnsupported, DeviceUnavailable,
 ProtectionSkipped, SetupFailed, DrawFailed, RestoreFailed, CallbackBusy,
 AcquisitionFault, Quarantined, StopRequested, Drained, DeviceLostObserved,
 DeviceRecoveryObserved, BeforeResetCalled, BeforeResetDrained, Count
};
enum class Renderer:uint32_t { NotObserved, ObservedUnverified, LocalContractAccepted, Rejected };
struct ManagerStats {
 uint64_t lostObserved=0,recoveryObserved=0,beforeResetCalls=0,beforeResetDrained=0,quarantines=0;
 uint32_t firstFault=0,firstFaultHr=0;bool lost=false;
 void fault(Reason r,uint32_t hr=0) noexcept {if(!firstFault){firstFault=uint32_t(r);firstFaultHr=hr;}}
 void deviceResult(bool ok,bool knownLost,uint32_t hr) noexcept {
  if(knownLost&&!lost){++lostObserved;lost=true;}
  else if(ok&&lost){++recoveryObserved;lost=false;}
  else if(!ok&&!knownLost)fault(Reason::Quarantined,hr);
 }
};
#pragma pack(push,4)
struct Event {uint64_t ordinal;uint32_t reason,hr;};
struct Snapshot {
 uint32_t size=sizeof(Snapshot),version=Version,magic=Magic,helperProtocol=6;
 uint32_t pid=0,creationLow=0,creationHigh=0,identityKnown=0;
 uint32_t persistedMode=0,backend=0,buildKnown=0,renderer=0;
 uint8_t runtimeBuildId[32]{};
 uint32_t rendererBase=0,statusAddress=0,publishedMs=0,ownerThread=0;
 uint32_t hooksPublished=0,authority=0,quarantined=0,stopRequested=0;
 // Unknown/legacy per-draw metrics are NOT numeric evidence of zero corrections.
 uint32_t drawMetricsAvailable=0,sampleRecords=0,sampleBudgetRemaining=0,beforeResetHookWired=0;
 uint64_t ordinaryDraws=0,notApplicable=0,tickCorrected=0,canvasCorrected=0;
 uint64_t submitted=0,protectedSkips=0,unsupported=0,correctionFailures=0;
 uint64_t setupFailures=0,drawFailures=0,restoreFailures=0,busy=0,acquisitionFaults=0;
 uint64_t admission[2][6]{},protection[18]{},reasons[uint32_t(Reason::Count)]{};
 uint64_t lostObserved=0,recoveryObserved=0,beforeResetCalls=0,beforeResetDrained=0,quarantines=0;
 uint32_t firstError=0,firstErrorHr=0,firstErrorMs=0,eventCount=0;
 uint64_t firstErrorDraw=0,eventWritten=0;
 Event events[16]{};
};
struct SnapshotV2 {
 Snapshot v1{};
 uint32_t detailSize=0,detailVersion=V2Version;
 uint64_t producerObservations=0,producerValid=0,producerEligible=0,producerIneligible=0;
 uint64_t guiScopeObservations=0,nonGuiScopeObservations=0,producerExpectedAxis=0,producerWrongAxis=0;
 uint64_t coordinateAttempts=0,sourceCaptured=0,sourceUnavailable=0,viewportObserved=0,viewportUnavailable=0;
 uint64_t viewportFullTarget=0,viewportOffset=0,viewportSizeMismatch=0,tickCoordinateCertified=0,tickCoordinateRejected=0;
 uint64_t certificateReasons[9]{},mathFailures[14]{};
 uint32_t lastViewportX=0,lastViewportY=0,lastViewportWidth=0,lastViewportHeight=0;
 uint32_t lastTargetWidth=0,lastTargetHeight=0,lastViewportClass=0,lastMathFailure=0xffffffffu;
};
struct ShaderFailure {
 uint64_t drawOrdinal=0,generation=0;
 uint32_t shaderValue=0,reason=0,version=0,wordCount=0;
 uint32_t capsConstants=0,capsTemps=0,capsSlots=0;
 uint32_t errorOffset=UINT32_MAX,snippetStart=0,snippetCount=0;
 uint32_t words[8]{};char error[96]{};uint32_t valid=0;
};
// Optional tail in previously zero-filled PageV3 capacity. Existing V1/V2/V3
// structs, versions, sizes, offsets and readers remain byte-for-byte compatible.
struct CanvasPolicyDetail {
 uint32_t size=sizeof(CanvasPolicyDetail),version=1,magic=0x31475148u,slowGuiPreserved=0;
 uint64_t admitted[3]{},corrected[3]{}; // GeneralGuiQuad, FullCanvas, OverscanCanvas
};
// One bounded, recent map-associated receipt; labels are diagnostics, not authority.
// Coefficients encode the 2D source and selected output rows, not old shader intent.
struct MapAppendDetail {
 uint32_t size=sizeof(MapAppendDetail),version=1,magic=0x3141504du,sampledMs=0;
 uint32_t drawOrdinal=0,generation=0,scopeMask=0,count=0,appendCounts=0,mapVertices=0,decision=0,flags=0;
 uint32_t viewportWidth=0,viewportHeight=0;
 float minX=0,minY=0,maxX=0,maxY=0,sourceX=0,sourceY=0,targetX=0,targetY=0,targetOffsetX=0,targetOffsetY=0;
};
enum class MapDecision:uint32_t { NotObserved, GeneralGui, FullCanvas, Overscan, MultiSlowPreserved,
 MixedPreserved, GeometryPreserved, ProvenanceMissing, SourceMissing, AdmissionRejected, NotCandidate, NativeTick,
 MapHeightPreserving, MapFullscreenPreserved, MapReceiptPreserved };
struct SnapshotV3 {
 SnapshotV2 v2{};
 uint32_t detailSize=0,detailVersion=V3Version;
 uint64_t shaderReasons[2][10]{};
 ShaderFailure firstShaderFailures[2]{};
};
#pragma pack(pop)
static_assert(std::is_trivially_copyable<Snapshot>::value,"fixed snapshot");
static_assert(sizeof(Snapshot)==976,"host v1 snapshot layout");
static_assert(offsetof(Snapshot,pid)==16&&offsetof(Snapshot,runtimeBuildId)==48&&
 offsetof(Snapshot,ordinaryDraws)==128&&offsetof(Snapshot,lostObserved)==648&&
 offsetof(Snapshot,firstError)==688,"host v1 offsets");
static_assert(sizeof(Snapshot)<=PageWords*4,"bounded page");
static_assert(sizeof(SnapshotV2)==1344,"host v2 snapshot layout");
static_assert(offsetof(SnapshotV2,v1)==0&&offsetof(SnapshotV2,detailSize)==976&&
 offsetof(SnapshotV2,producerObservations)==984&&offsetof(SnapshotV2,certificateReasons)==1128&&
 offsetof(SnapshotV2,mathFailures)==1200&&offsetof(SnapshotV2,lastViewportX)==1312,"host v2 offsets");
static_assert(static_cast<uint32_t>(hud_batch_shader::Exception)==9,"update bounded shader reason histograms");
static_assert(std::is_trivially_copyable<SnapshotV3>::value,"fixed v3 snapshot");
static_assert(sizeof(ShaderFailure)==188&&offsetof(ShaderFailure,words)==56&&
 offsetof(ShaderFailure,error)==88&&offsetof(ShaderFailure,valid)==184,"host shader record layout");
static_assert(sizeof(SnapshotV3)==1888&&offsetof(SnapshotV3,v2)==0&&
 offsetof(SnapshotV3,detailSize)==1344&&offsetof(SnapshotV3,shaderReasons)==1352&&
 offsetof(SnapshotV3,firstShaderFailures)==1512,"host v3 layout");
static_assert(sizeof(SnapshotV3)<=PageV3Words*4,"bounded v3 page");
static_assert(sizeof(CanvasPolicyDetail)==64&&sizeof(MapAppendDetail)==96&&
 sizeof(SnapshotV3)+sizeof(CanvasPolicyDetail)+sizeof(MapAppendDetail)==PageV3Words*4,"bounded optional canvas/map detail");
// Export this DATA symbol. Host only reads; it never writes or requests a remote
// thread. All cells are atomic to make live in-process reads legal under C++.
struct Page {
 std::atomic<uint32_t> sequence{0};
 std::atomic<uint32_t> words[PageWords]{};
};
static_assert(sizeof(std::atomic<uint32_t>)==4,"x86 wire cell");
static_assert(sizeof(Page)==(PageWords+1)*4,"wire page");
struct PageV2 {
 std::atomic<uint32_t> sequence{0};
 std::atomic<uint32_t> words[PageV2Words]{};
};
static_assert(sizeof(PageV2)==(PageV2Words+1)*4,"v2 wire page");
struct PageV3 {
 std::atomic<uint32_t> sequence{0};
 std::atomic<uint32_t> words[PageV3Words]{};
};
static_assert(sizeof(PageV3)==2052,"v3 wire page");
class Monitor {
 Snapshot data_{};SnapshotV2 detail_{};SnapshotV3 shaderDetail_{};CanvasPolicyDetail canvasDetail_{};MapAppendDetail mapDetail_{};uint32_t callbacks_=0,lastPublish_=0;
 uint32_t detailsRemaining_=0,detailsLifetime_=0;bool dirty_=true;
 bool faultSeen_=false;
 std::atomic<uint32_t> sampleRequest_{0};
static void store(Page& page,const Snapshot& value) noexcept {
  uint32_t words[PageWords]{};std::memcpy(words,&value,sizeof(value));page.sequence.fetch_add(1);
  for(uint32_t i=0;i<PageWords;++i)page.words[i].store(words[i]);
  page.sequence.fetch_add(1);
 }
 static void store(PageV2& page,const SnapshotV2& value) noexcept {
  uint32_t words[PageV2Words]{};std::memcpy(words,&value,sizeof(value));page.sequence.fetch_add(1);
  for(uint32_t i=0;i<PageV2Words;++i)page.words[i].store(words[i]);
  page.sequence.fetch_add(1);
 }
 static void store(PageV3& page,const SnapshotV3& value,const CanvasPolicyDetail& canvas,const MapAppendDetail& map) noexcept {
  uint32_t words[PageV3Words]{};std::memcpy(words,&value,sizeof(value));
  std::memcpy(reinterpret_cast<unsigned char*>(words)+sizeof(value),&canvas,sizeof(canvas));
  std::memcpy(reinterpret_cast<unsigned char*>(words)+sizeof(value)+sizeof(canvas),&map,sizeof(map));page.sequence.fetch_add(1);
  for(uint32_t i=0;i<PageV3Words;++i)page.words[i].store(words[i]);
  page.sequence.fetch_add(1);
 }
public:
 Monitor() noexcept {detail_.detailSize=sizeof(SnapshotV2);detail_.detailVersion=V2Version;
  shaderDetail_.detailSize=sizeof(SnapshotV3);shaderDetail_.detailVersion=V3Version;}
 const Snapshot& data()const noexcept{return data_;} // serialized writer only
 Snapshot& identityBeforeHooks()noexcept{return data_;}
 void event(Reason r,uint32_t hr=0)noexcept {
  const auto n=uint32_t(r);if(n>=uint32_t(Reason::Count))return;
  ++data_.reasons[n];
  // Persist FIRST occurrence only; repeated reasons do not churn the ring.
  if(data_.reasons[n]!=1)return;
  auto& e=data_.events[data_.eventWritten++%16];e={data_.ordinaryDraws,n,hr};
  if(data_.eventCount<16)++data_.eventCount;
  dirty_=true;
 }
 void failure(Reason r,uint32_t hr=0)noexcept {
  event(r,hr);
  if(!data_.firstError){data_.firstError=uint32_t(r);data_.firstErrorHr=hr;data_.firstErrorDraw=data_.ordinaryDraws;dirty_=true;}
 }
 void ordinary()noexcept{++data_.ordinaryDraws;}
 void notApplicable()noexcept{++data_.notApplicable;++data_.reasons[uint32_t(Reason::NotApplicable)];}
 void production(bool valid,bool gui,bool eligible,bool wrongAxis)noexcept {
  ++detail_.producerObservations;if(valid)++detail_.producerValid;
  if(eligible)++detail_.producerEligible;else ++detail_.producerIneligible;
  if(gui)++detail_.guiScopeObservations;else ++detail_.nonGuiScopeObservations;
  if(eligible){if(wrongAxis)++detail_.producerWrongAxis;else ++detail_.producerExpectedAxis;}
 }
 void coordinateObservation(bool source,bool viewport,uint32_t x,uint32_t y,uint32_t width,uint32_t height,
                            uint32_t targetWidth,uint32_t targetHeight)noexcept {
  ++detail_.coordinateAttempts;if(source)++detail_.sourceCaptured;else ++detail_.sourceUnavailable;
  if(!viewport){++detail_.viewportUnavailable;return;}
  ++detail_.viewportObserved;detail_.lastViewportX=x;detail_.lastViewportY=y;
  detail_.lastViewportWidth=width;detail_.lastViewportHeight=height;
  detail_.lastTargetWidth=targetWidth;detail_.lastTargetHeight=targetHeight;
  const bool offset=x!=0||y!=0;
  const bool sizeMismatch=width!=targetWidth||height!=targetHeight;
  if(!offset&&!sizeMismatch) {++detail_.viewportFullTarget;detail_.lastViewportClass=1;}
  else if(offset&&!sizeMismatch) {++detail_.viewportOffset;detail_.lastViewportClass=2;}
  else if(!offset&&sizeMismatch) {++detail_.viewportSizeMismatch;detail_.lastViewportClass=3;}
  else {++detail_.viewportOffset;++detail_.viewportSizeMismatch;detail_.lastViewportClass=4;}
 }
 void tickCoordinateResult(uint32_t certificateReason,uint32_t mathFailure)noexcept {
  if(certificateReason<9)++detail_.certificateReasons[certificateReason];
  if(mathFailure<14){++detail_.mathFailures[mathFailure];detail_.lastMathFailure=mathFailure;}
  if(certificateReason==0)++detail_.tickCoordinateCertified;else ++detail_.tickCoordinateRejected;
 }
 void unsupported(Reason r)noexcept{++data_.unsupported;event(r);}
 void admission(Kind k,uint32_t r)noexcept {
  if(k==Kind::None||r>=6)return;
  ++data_.admission[uint32_t(k)-1][r];
  if(r)unsupported(Reason(uint32_t(Reason::AdmissionProvenance)+r-1));
 }
 void slowGuiPreserved()noexcept {if(canvasDetail_.slowGuiPreserved!=UINT32_MAX)++canvasDetail_.slowGuiPreserved;}
 bool wantsMapSample(uint32_t mapVertices,uint32_t now)const noexcept {
  return mapVertices&&(!mapDetail_.scopeMask||uint32_t(now-mapDetail_.sampledMs)>2000||mapVertices>=mapDetail_.mapVertices);
 }
 void mapSample(const MapAppendDetail& sample)noexcept {
  if(!sample.scopeMask||!sample.mapVertices)return;
  const bool changed=!mapDetail_.scopeMask||mapDetail_.decision!=sample.decision||mapDetail_.count!=sample.count||mapDetail_.appendCounts!=sample.appendCounts;
  mapDetail_=sample;if(changed)dirty_=true;
 }
 void canvasPolicyAdmitted(CanvasPolicy p)noexcept {
  const auto i=uint32_t(p);if(i<3&&++canvasDetail_.admitted[i]==1)dirty_=true;
 }
 void canvasPolicyOutcome(CanvasPolicy p,bool corrected)noexcept {
  const auto i=uint32_t(p);if(corrected&&i<3&&++canvasDetail_.corrected[i]==1)dirty_=true;
 }
 // Call only for the SAME candidate whose admission returned Shader. This
 // reporting state is never read by any draw/admission or cache authority.
 void shaderRejected(Kind k,uint64_t generation,uint32_t shaderValue,
                     const hud_batch_shader::Result& result,const hud_batch_shader::Diagnostic& diagnostic)noexcept {
  const uint32_t kind=uint32_t(k),reason=uint32_t(result.reason);
  if(kind<1||kind>2||result.accepted||reason==0||reason>=10)return;
  if(++shaderDetail_.shaderReasons[kind-1][reason]==1)dirty_=true;
  auto& first=shaderDetail_.firstShaderFailures[kind-1];if(first.valid)return;
  first.drawOrdinal=data_.ordinaryDraws;first.generation=generation;first.shaderValue=shaderValue;first.reason=reason;
  first.version=diagnostic.version;first.wordCount=diagnostic.wordCount;
  first.capsConstants=diagnostic.capsConstants;first.capsTemps=diagnostic.capsTemps;first.capsSlots=diagnostic.capsSlots;
  first.errorOffset=diagnostic.errorOffset;first.snippetStart=diagnostic.snippetStart;
  const bool bounded=diagnostic.wordCount<=4096&&diagnostic.snippetStart<=diagnostic.wordCount&&
      diagnostic.snippetCount<=8&&diagnostic.snippetCount<=diagnostic.wordCount-diagnostic.snippetStart;
  first.snippetCount=bounded?diagnostic.snippetCount:0;
  for(uint32_t i=0;i<first.snippetCount;++i)first.words[i]=diagnostic.words[i];
  std::memcpy(first.error,diagnostic.error,sizeof first.error);first.error[sizeof(first.error)-1]=0;
  first.valid=1;dirty_=true;
 }
 // Called only after a real admitted Manager::draw. A successful corrective
 // submission requires applied + submitted + successful Draw AND restore.
 // This says nothing about visual correctness; no frame count is claimed.
 void outcome(Kind k,bool applied,bool submitted,int32_t draw,int32_t restore,
              bool restorationFailed,bool busy,uint32_t protection,bool setupFailed,bool quarantined=false)noexcept {
  if(protection<18)++data_.protection[protection];
  if(submitted)++data_.submitted;
  bool failed=false;
  if(submitted&&draw<0){++data_.drawFailures;failure(Reason::DrawFailed,uint32_t(draw));failed=true;}
  if(quarantined){failure(Reason::Quarantined,uint32_t(restore));failed=true;}
  else if(restorationFailed||restore<0){++data_.restoreFailures;failure(Reason::RestoreFailed,uint32_t(restore));failed=true;}
  if(setupFailed){++data_.setupFailures;failure(Reason::SetupFailed);failed=true;}
  if(failed){++data_.correctionFailures;return;}
  if(applied&&submitted&&draw>=0&&restore>=0){
   if(k==Kind::Tick)++data_.tickCorrected;else if(k==Kind::Canvas)++data_.canvasCorrected;
  }else if(busy){++data_.busy;event(Reason::CallbackBusy);}
  else if(protection>0&&protection<18){++data_.protectedSkips;event(Reason::ProtectionSkipped);}
 }
 void manager(const ManagerStats& s,bool quarantined)noexcept {
  if(s.lostObserved!=data_.lostObserved)event(Reason::DeviceLostObserved);
  if(s.recoveryObserved!=data_.recoveryObserved)event(Reason::DeviceRecoveryObserved);
  if(s.beforeResetCalls!=data_.beforeResetCalls)event(Reason::BeforeResetCalled);
  if(s.beforeResetDrained!=data_.beforeResetDrained)event(Reason::BeforeResetDrained);
  data_.lostObserved=s.lostObserved;data_.recoveryObserved=s.recoveryObserved;
  data_.beforeResetCalls=s.beforeResetCalls;data_.beforeResetDrained=s.beforeResetDrained;
  data_.quarantines=s.quarantines;data_.quarantined=quarantined?1:0;
  if(quarantined)failure(Reason::Quarantined,s.firstFaultHr);
 }
 void acquisitionFault()noexcept {
  if(!faultSeen_){faultSeen_=true;++data_.acquisitionFaults;failure(Reason::AcquisitionFault);}
 }
 void stop(bool drained)noexcept {
  data_.stopRequested=1;event(Reason::StopRequested);if(drained)event(Reason::Drained);
 }
 // Explicit diagnostic request, <=256 records/request, <=1024/lifetime.
 // Request coalesces; cannot allocate, touch D3D, or unblock correction.
 bool requestSamples(uint32_t n)noexcept {if(!n||n>256)return false;sampleRequest_.store(n);return true;}
 bool sample()noexcept {
  const uint32_t n=sampleRequest_.load(std::memory_order_relaxed)?sampleRequest_.exchange(0,std::memory_order_relaxed):0;
  if(n){uint32_t left=1024-detailsLifetime_;detailsRemaining_=n<left?n:left;detailsLifetime_+=detailsRemaining_;}
  if(!detailsRemaining_)return false;
  --detailsRemaining_;++data_.sampleRecords;data_.sampleBudgetRemaining=detailsRemaining_;return true;
 }
 // Check clock at most once per 256 draw callbacks unless a state/first error
 // changed. Caller supplies GetTickCount ONLY when this returns true.
 bool clockNeeded()noexcept{return dirty_||((++callbacks_&255u)==0);}
 void publishIdentityBeforeHooks(Page& page,PageV2& page2,uint32_t now)noexcept {dirty_=true;publish(page,page2,now,0,false,false);}
 void publishIdentityBeforeHooks(Page& page,PageV2& page2,PageV3& page3,uint32_t now)noexcept {dirty_=true;publish(page,page2,page3,now,0,false,false);}
 bool publish(Page& page,PageV2& page2,uint32_t now,uint32_t tid,bool hooks,bool authority)noexcept {
  return publishPages(page,page2,nullptr,now,tid,hooks,authority);
 }
 bool publish(Page& page,PageV2& page2,PageV3& page3,uint32_t now,uint32_t tid,bool hooks,bool authority)noexcept {
  return publishPages(page,page2,&page3,now,tid,hooks,authority);
 }
private:
 bool publishPages(Page& page,PageV2& page2,PageV3* page3,uint32_t now,uint32_t tid,bool hooks,bool authority)noexcept {
  if(!dirty_&&uint32_t(now-lastPublish_)<1000)return false;
  data_.publishedMs=now;data_.ownerThread=tid;data_.hooksPublished=hooks?1:0;data_.authority=authority?1:0;
  if(data_.firstError&&!data_.firstErrorMs)data_.firstErrorMs=now;
  store(page,data_);
  SnapshotV2 v2=detail_;v2.v1=data_;v2.detailSize=sizeof(SnapshotV2);v2.detailVersion=V2Version;store(page2,v2);
  if(page3){SnapshotV3 v3=shaderDetail_;v3.v2=v2;v3.detailSize=sizeof(SnapshotV3);v3.detailVersion=V3Version;store(*page3,v3,canvasDetail_,mapDetail_);}
  lastPublish_=now;dirty_=false;return true;
 }
};
inline bool read(const Page& page,Snapshot& out)noexcept {
 for(unsigned attempt=0;attempt<3;++attempt){
  const uint32_t before=page.sequence.load();if(!before||(before&1))continue;
  uint32_t words[PageWords];for(uint32_t i=0;i<PageWords;++i)words[i]=page.words[i].load();
  const uint32_t after=page.sequence.load();if(before!=after)continue;
  std::memcpy(&out,words,sizeof out);return out.magic==Magic&&out.size==sizeof out&&out.version==Version;
 }
 return false; // never block render or pretend stale/uninitialized data is live
}
inline bool read(const PageV3& page,SnapshotV3& out)noexcept {
 for(unsigned attempt=0;attempt<3;++attempt){
  const uint32_t before=page.sequence.load();if(!before||(before&1))continue;
  uint32_t words[PageV3Words];for(uint32_t i=0;i<PageV3Words;++i)words[i]=page.words[i].load();
  if(before!=page.sequence.load())continue;
  std::memcpy(&out,words,sizeof out);
  return out.detailSize==sizeof out&&out.detailVersion==V3Version&&
      out.v2.detailSize==sizeof(SnapshotV2)&&out.v2.detailVersion==V2Version&&
      out.v2.v1.magic==Magic&&out.v2.v1.size==sizeof(Snapshot)&&out.v2.v1.version==Version&&out.v2.v1.helperProtocol==6;
 }
 return false;
}
inline bool read(const PageV3& page,CanvasPolicyDetail& out)noexcept {
 for(unsigned attempt=0;attempt<3;++attempt){
  const uint32_t before=page.sequence.load();if(!before||(before&1))continue;
  uint32_t words[PageV3Words];for(uint32_t i=0;i<PageV3Words;++i)words[i]=page.words[i].load();
  if(before!=page.sequence.load())continue;
  std::memcpy(&out,reinterpret_cast<unsigned char*>(words)+sizeof(SnapshotV3),sizeof out);
  return words[0]==sizeof(Snapshot)&&words[1]==Version&&words[2]==Magic&&words[3]==6&&
      words[1344/4]==sizeof(SnapshotV3)&&words[1348/4]==V3Version&&
      out.size==sizeof out&&out.version==1&&out.magic==0x31475148u;
 }
 return false;
}
inline bool read(const PageV3& page,MapAppendDetail& out)noexcept {
 for(unsigned attempt=0;attempt<3;++attempt){
  const uint32_t before=page.sequence.load();if(!before||(before&1))continue;
  uint32_t words[PageV3Words];for(uint32_t i=0;i<PageV3Words;++i)words[i]=page.words[i].load();
  if(before!=page.sequence.load())continue;
  std::memcpy(&out,reinterpret_cast<unsigned char*>(words)+sizeof(SnapshotV3)+sizeof(CanvasPolicyDetail),sizeof out);
  return out.size==sizeof out&&out.version==1&&out.magic==0x3141504du;
 }
 return false;
}
} // namespace hudmon
