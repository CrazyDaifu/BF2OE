#include "../src/wide_map_receipt.hpp"
#include "../src/map_draw_evidence.hpp"
#include "../src/group_edge_runtime.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <limits>
using namespace mapreceipt;
static Current world(){Current c;c.tid=10;c.manager=20;c.map=30;c.width=1600;c.height=900;c.mask=12;c.side=0;
 const float p[4]={-400,-300,800,600};std::memcpy(c.parent,p,sizeof p);c.parent[4]=0x7fc12345u;
 c.rect={-507,157,127,128};c.scene=c.passive=c.healthy=c.viewportFresh=c.managerFresh=c.mapFresh=c.parentFresh=c.observedContextClear=true;return c;}
static Scope scope(uint32_t node,uint32_t frame,uint64_t serial,uint32_t branch){Scope s;s.key={node,frame,serial};s.branch=branch;
 const Current c=world();std::memcpy(s.parent,c.parent,sizeof s.parent);s.current=s.inGame=s.passive=s.unowned=s.unblocked=s.parentFresh=true;return s;}
static Append append(const Scope& s){Append a;a.domain=s.key;a.tid=10;a.map=30;a.mapFrame=40;a.scopeSerial=50;a.generation=60;
 a.quad=70;a.count=3;a.delta=3;a.xy[0]=-507;a.xy[1]=157;a.xy[2]=-380;a.xy[3]=285;a.xy[4]=-500;a.xy[5]=200;
 a.scopeCurrent=a.identityUnambiguous=a.packetValid=a.packetReadable=a.batchPresent=a.batchHealthy=a.batchCovered=a.observedContextClear=a.mapUnshifted=true;return a;}
static void activate(Entry& e,const Scope& s){assert(e.open(s,world(),40));assert(e.bind(10,30,40,50,true,true));}
static Entry ready(const Scope& s){Entry e;activate(e,s);assert(e.append(append(s)));assert(e.seal(40,50,world(),true,true));return e;}
static void mapGeometry(){
 using hudanchor::MiniMapGeometry;
 const double half=Bf2oeHudLayout::CenteredHalfWidth(1600,900);
 for(const int side:{-1,1}){
  auto c=world();c.rect.x=side<0?-507.f:380.f;
  MiniMapGeometry rect{c.rect.x,c.rect.y,c.rect.w,c.rect.h};
  assert(validRect(c)&&rect.outboardSide(half)==side&&!rect.legacySide());
  assert(rect.strictlyInside({-508,156,508,286}));
  assert(!rect.strictlyInside({-507,157,507,285}));
  assert(!hudanchor::miniMapSide(rect.x,rect.y,rect.w,rect.h));
  c.rect.x=side<0?-400.f:273.f;
  assert(!validRect(c)&&hudanchor::miniMapSide(c.rect.x,c.rect.y,c.rect.w,c.rect.h)==side);
  c.rect.x=side<0?-420.f:293.f;
  const MiniMapGeometry partial{c.rect.x,c.rect.y,c.rect.w,c.rect.h};
  assert(partial.legacySide()==side&&validRect(c)&&!hudanchor::miniMapSide(partial.x,partial.y,partial.w,partial.h));
  c.rect.x=side<0?-534.f:407.f;assert(!validRect(c));
  c.rect.x=rect.x;c.rect.y=172.f;assert(validRect(c));
  ++c.rect.y;assert(!validRect(c));
 }
 auto c=world();c.width=1200;assert(!validRect(c));
 c=world();c.rect.w=std::numeric_limits<float>::quiet_NaN();assert(!validRect(c));
 c=world();c.width=2560;c.height=1440;
 const hudanchor::Bounds battle333{-535,135,-164,292};
 assert(outboardFrame(c,battle333,-133.3333f));
 assert(!outboardFrame(c,battle333,133.3333f)&&!outboardFrame(c,battle333,0));
 assert(!outboardFrame(c,{-490,135,-164,292},-133.3333f));
 c.width=1920;assert(!outboardFrame(c,battle333,-133.3333f));
}
static void drawPaths(){
 using Kind=hudanchor::Runtime::FrameKind;
 using Failure=hudanchor::TopologyFailure;
 hudanchor::Runtime::Frame frames[11]{};uint64_t serials[11]{};
 for(unsigned i=0;i<11;++i){
  auto& f=frames[i];f.node=10+i;f.frame=100+i;f.kind=Kind::Split;
  f.inGame=true;f.passiveAllowed=true;f.domain=true;serials[i]=200+i;
 }
 auto capture=[&](unsigned depth,unsigned index){
  return captureDrawPath(frames,serials,depth,index,uint32_t(Kind::Split),uint32_t(Failure::Map));
 };
 frames[3].kind=Kind::Map;frames[3].domain=false;
 const auto map=capture(4,3);
 assert(map.size==3&&map.end==DrawPathEnd::Root);
 assert(map.startsAt({12,102,202},13));
 frames[2].node=20;frames[2].frame=120;frames[2].domain=false;
 const auto header=capture(3,2);
 assert(header.size==2&&header.startsAt({11,101,201},20));
 // MapSplit and the header have different nearest containers, but the same
 // current outer traversal survives and shows their distinct child branches.
 assert(same(map.ancestors[1].key,header.ancestors[0].key));
 assert(map.ancestors[1].branch==12&&header.ancestors[0].branch==20);
 ++serials[1];assert(!same(capture(3,2).ancestors[0].key,map.ancestors[1].key));
 assert(!map.startsAt({12,102,202},30));
 frames[2].blocked=true;frames[2].barrierReason=Failure::Map;
 assert(capture(4,3).size==2);
 frames[2].barrierReason=Failure::Callback;
 assert(!capture(4,3).size&&capture(4,3).end==DrawPathEnd::Barrier);
 frames[2].blocked=false;frames[2].domain=true;frames[3].domain=true;frames[3].kind=Kind::Split;
 frames[0].owner=true;
 const auto prefix=capture(4,3);
 assert(prefix.size==2&&prefix.end==DrawPathEnd::Barrier);
 frames[0].owner=false;
 const auto limited=capture(11,10);
 assert(limited.size==DrawPath::MaxAncestors&&limited.end==DrawPathEnd::Capacity);
 assert(limited.ancestors[0].key.node==19&&limited.ancestors[7].key.node==20);
 assert(capture(3,3).end==DrawPathEnd::Unavailable);
}
static void drawEvidence(const Scope& s){
 const uint32_t tid=10,quad=70;
 const PacketRange map{60,quad,0,3},border{60,quad,3,6};
 const DrawOrigin mapOrigin{s.key,map,30,s.branch,30,40,false};
 const DrawOrigin borderOrigin{s.key,map,30,s.branch,31,41,true};
 uint32_t positions[9][3]{};
 for(unsigned i=0;i<9;++i)for(unsigned j=0;j<3;++j)positions[i][j]=3*i+j+1;
 bool corrupt=false;
 auto read=[&](uint32_t addr,uint32_t& value)noexcept {
  if(addr<quad+0x64u)return false;
  const auto offset=addr-quad-0x64u,i=offset/hud_batch::Stride,axis=(offset%hud_batch::Stride)/4u;
  if(i>=9||axis>=3)return false;
  value=positions[i][axis]+unsigned(corrupt&&i==6&&axis==0);return true;
 };
 hud_batch::Upload u{};u.quad=quad;u.thread=tid;u.count=9;
 hud_batch::Draw d{};d.quad=quad;d.thread=tid;d.count=9;d.ordinary=true;
 for(unsigned fault=0;fault<6;++fault){DrawEvidence journal;
  journal.record(mapOrigin,map,tid,positions);journal.record(borderOrigin,border,tid,positions);assert(journal.size==2);
  corrupt=fault==1;
  if(fault!=2)journal.upload(60,u,fault!=3,read);
  const auto expected=fault==5?DrawOutcome::NativePending:DrawOutcome::Corrected;
  unsigned reported=0;
  journal.finish(59,d,true,expected,[&](const DrawInterval&,DrawOutcome){++reported;});assert(!reported);
  journal.finish(60,d,fault!=4,expected,[&](const DrawInterval& rec,DrawOutcome result){
   ++reported;assert(samePacket(rec.origin.mapPacket,map));
   assert(result==((fault>=2&&fault<=4)||(fault==1&&rec.origin.companion)?DrawOutcome::Unproven:expected));
  });
  assert(reported==2&&!journal.size);
 }
 {DrawEvidence journal;
  journal.record(borderOrigin,{59,quad,3,6},tid,positions);assert(!journal.size); // future origin
  journal.record(borderOrigin,{60,quad,0,3},tid,positions);assert(!journal.size); // overlap
  const PacketRange later{61,quad+1,0,6};
  journal.record(mapOrigin,map,tid,positions);
  journal.record(borderOrigin,later,tid,positions); // the Map may already have flushed
  assert(journal.size==1&&samePacket(journal.intervals[0].origin.mapPacket,map));
  assert(journal.matches(61,quad+1,tid)&&!journal.matches(60,quad,tid));
 }
 {DrawEvidence journal;
  for(unsigned i=0;i<=DrawEvidence::Capacity;++i)journal.record(mapOrigin,map,tid,positions);
  assert(journal.size==DrawEvidence::Capacity&&journal.truncated);
  journal.upload(60,u,true,read);
  journal.finish(60,d,true,DrawOutcome::CorrectionFailed,[&](const DrawInterval&,DrawOutcome result){
   assert(journal.truncated&&result==DrawOutcome::CorrectionFailed);
  });
  assert(!journal.truncated&&journal.reported[0]==DrawEvidence::Capacity);
 }
 for(const bool companionFirst:{false,true}){DrawEvidence journal;
  auto nativeMap=mapOrigin;nativeMap.ordinary=true;nativeMap.manager=20;nativeMap.side=1;
  nativeMap.appliedX=133.3333f;nativeMap.rect={197,-300,197,197};
  auto nativeBorder=nativeMap;nativeBorder.companion=true;nativeBorder.branch=31;nativeBorder.node=31;nativeBorder.frame=41;
  nativeBorder.mapPacket={};nativeBorder.roles=4;nativeBorder.appliedX=94.8333f;
  const PacketRange ordinaryMap{60,quad,companionFirst?6u:0u,3};
  const PacketRange ordinaryCompanion{60,quad,companionFirst?0u:3u,6};
  nativeMap.mapPacket=ordinaryMap;
  auto addMap=[&](){journal.record(nativeMap,ordinaryMap,tid,positions);};
  auto addCompanion=[&](){journal.record(nativeBorder,ordinaryCompanion,tid,positions);};
  if(companionFirst){addCompanion();addMap();}else{addMap();addCompanion();}
  auto stale=nativeBorder;stale.mapPacket=ordinaryMap; // no inferred link to a specific Map packet
  journal.record(stale,ordinaryCompanion,tid,positions);
  assert(journal.size==2&&journal.intervals[0].origin.companion==companionFirst);
  journal.upload(60,u,true,read);
  journal.finish(60,d,true,DrawOutcome::Corrected,[&](const DrawInterval& interval,DrawOutcome result){
   assert(result==DrawOutcome::Corrected&&interval.origin.ordinary&&same(interval.origin.domain,s.key));
   assert(interval.origin.manager==20&&sameRect(interval.origin.rect,nativeMap.rect));
   if(interval.origin.companion)assert(interval.origin.roles==4&&!interval.origin.mapPacket.generation);
   else assert(samePacket(interval.origin.mapPacket,ordinaryMap));
  });
  assert(journal.reported[unsigned(DrawSampleLane::OrdinaryMap)]==1&&
         journal.reported[unsigned(DrawSampleLane::Footer)]==1);
 }
}
static void retainedMapDraws(const Scope& s){
 using Lane=DrawSampleLane;
 DrawEvidence journal;RetainedMapDraws retained;
 uint32_t xyz[6][3]{};
 hud_batch::Draw draw{};draw.quad=70;draw.thread=10;draw.count=6;draw.ordinary=true;
 hud_batch::Upload upload{};upload.quad=draw.quad;upload.thread=draw.thread;upload.count=draw.count;
 auto read=[](uint32_t,uint32_t& value){value=0;return true;};
 DrawOrigin map{s.key,{},30,s.branch,30,40,false};
 DrawOrigin first;
 for(unsigned i=0;i<=RetainedMapDraws::Capacity;++i){
  map.mapCall=200+i;
  map.mapPacket={60+i,draw.quad,0,3};
  if(!i)first=map;
  assert(journal.record(map,map.mapPacket,draw.thread,xyz));
  journal.upload(map.mapPacket.generation,upload,true,read);
  journal.finish(map.mapPacket.generation,draw,true,DrawOutcome::NativePending,[&](const DrawInterval& interval,DrawOutcome result){
   retained.store(interval,result,draw,true,journal.truncated);
  },true);
 }
 assert(journal.reported[unsigned(Lane::WideMap)]==0&&journal.wantsLane(Lane::WideMap));
 assert(!retained.find(first,draw.thread));

 auto companion=map;companion.companion=true;companion.node=31;companion.frame=41;
 const PacketRange later{map.mapPacket.generation+1,draw.quad,0,3};
 assert(journal.record(companion,later,draw.thread,xyz));
 journal.finish(later.generation,draw,false,DrawOutcome::Unproven,[&](const DrawInterval& interval,DrawOutcome){
  assert(interval.lane==Lane::WideCompanion);
  const auto& origin=interval.origin;
  auto* entry=retained.find(origin,draw.thread);
  assert(entry&&samePacket(entry->interval.packet,map.mapPacket)&&entry->interval.xyzChecked);
  assert(entry->outcome==DrawOutcome::NativePending&&entry->ticket&&entry->batchCount==6&&!entry->reported);
  assert(!retained.find(origin,draw.thread+1));
  auto unrelated=origin;++unrelated.domain.serial;assert(!retained.find(unrelated,draw.thread));
  unrelated=origin;++unrelated.mapCall;assert(!retained.find(unrelated,draw.thread));
  unrelated=origin;++unrelated.mapPacket.first;assert(!retained.find(unrelated,draw.thread));
  unrelated=origin;++unrelated.mapPacket.count;assert(!retained.find(unrelated,draw.thread));
  entry->reported=true;
  retained.store(entry->interval,DrawOutcome::Unproven,draw,false,false);
  assert(retained.find(origin,draw.thread)==entry&&entry->reported&&entry->ticket);
 },true);
}
static void drawRoleBudgets(const Scope& s){
 using Role=hudanchor::MiniMapCompanionRole;
 using Lane=DrawSampleLane;
 DrawEvidence journal;uint32_t xyz[12][3]{};
 DrawOrigin companion{s.key,{},30,s.branch,31,41,true,true,20,uint32_t(Role::Header),1,133.3333f,{197,-300,197,197}};
 hud_batch::Draw d{};d.quad=70;d.thread=10;d.count=12;d.ordinary=true;
 for(unsigned i=0;i<DrawEvidence::PerRole/DrawEvidence::OrdinaryPerBatch;++i){
  const uint64_t generation=60+i;
  assert(journal.record(companion,{generation,d.quad,0,3},d.thread,xyz));
  assert(journal.record(companion,{generation,d.quad,3,3},d.thread,xyz));
  assert(!journal.record(companion,{generation,d.quad,6,3},d.thread,xyz)&&journal.truncated);
  if(!i){
   auto other=companion;other.roles=uint32_t(Role::Frame);
   assert(journal.record(other,{generation,d.quad,6,3},d.thread,xyz));
   other.roles=uint32_t(Role::Footer);
   assert(journal.record(other,{generation,d.quad,9,3},d.thread,xyz));
  }
  journal.finish(generation,d,false,DrawOutcome::Unproven,[&](const DrawInterval& interval,DrawOutcome){
   assert(journal.truncated&&(interval.lane==Lane::Header||!i));
  });
 }
 assert(!journal.wants(true,true,uint32_t(Role::Header))&&journal.wants(true,true));
 for(const auto role:{Role::Frame,Role::Footer}){
  companion.roles=uint32_t(role);
  assert(journal.wants(true,true,companion.roles));
  assert(journal.record(companion,{100,d.quad,role==Role::Frame?6u:9u,3},d.thread,xyz));
 }
 assert(!journal.truncated&&journal.size==2);
 journal.finish(100,d,false,DrawOutcome::Unproven,[](const DrawInterval&,DrawOutcome){});
 assert(journal.reported[unsigned(Lane::Header)]==DrawEvidence::PerRole);
 assert(journal.reported[unsigned(Lane::Frame)]==2&&journal.reported[unsigned(Lane::Footer)]==2);
}
int main(){const Scope a=scope(1,2,3,4),b=scope(5,6,7,8);
 mapGeometry();
 drawPaths();
 drawEvidence(a);
 retainedMapDraws(a);
 drawRoleBudgets(a);
 {Entry e=ready(a);Scope candidate=a;candidate.branch=9;assert(e.matches(candidate,world()));candidate.branch=4;assert(!e.matches(candidate,world()));}
 {Entry e;activate(e,a);Append p=append(a);for(unsigned i=0;i<6;i++)p.xy[i]=0;assert(e.append(p));assert(e.appendCount==0);
  assert(e.seal(40,50,world(),true,true)&&e.phase==Entry::Phase::PlacementReady);
  Scope candidate=a;candidate.branch=9;assert(e.matchesPlacement(candidate,world())&&!e.matches(candidate,world()));}
 {Entry e;activate(e,a);Append p=append(a);for(unsigned i=0;i<6;i++)p.xy[i]=0;assert(e.append(p)&&!e.firstInside.generation);p=append(a);assert(e.append(p));p.generation++;assert(e.append(p));assert(e.appendCount==2&&e.firstInside.generation==60&&e.seal(40,50,world(),true,true));}
 {Entry e;activate(e,a);Append p=append(a);p.packetReadable=false;assert(!e.append(p));assert(e.phase==Entry::Phase::Invalid);assert(!e.seal(40,50,world(),true,true));}
 {Entry e;activate(e,a);Append p=append(a);p.xy[0]=std::numeric_limits<float>::quiet_NaN();assert(!e.append(p));}
 {Entry e;activate(e,a);Append p=append(a);p.scopeSerial++;assert(!e.append(p));}
 {Entry e;activate(e,a);Append p=append(a);p.observedContextClear=false;assert(!e.append(p));}
 {Entry e;activate(e,a);Append p=append(a);p.mapUnshifted=false;assert(!e.append(p));}
 {Entry e;activate(e,a);assert(e.append(append(a)));assert(!e.seal(40,50,world(),true,false));}
 {Entry e;assert(e.open(a,world(),40));assert(!e.bind(10,30,40,0,true,true));}
 {Entry e;assert(e.open(a,world(),40));assert(!e.bind(10,30,40,50,true,false));}
 {Entry e;assert(e.open(a,world(),40));assert(!e.append(append(a)));assert(!e.bind(10,30,40,50,false,true));}
 {Entry e=ready(a);Scope candidate=a;candidate.branch=9;Current c=world();c.parent[4]++;assert(!e.matches(candidate,c));c=world();c.rect.x++;assert(!e.matches(candidate,c));c=world();c.manager++;assert(!e.matches(candidate,c));c=world();c.width++;assert(!e.matches(candidate,c));}
 {Entry e=ready(a);Scope candidate=a;candidate.branch=9;Current c=world();c.mapFresh=false;assert(!e.matches(candidate,c));c=world();c.observedContextClear=false;assert(!e.matches(candidate,c));candidate.key.serial++;assert(!e.matches(candidate,world()));}
 {Entry e;Scope bad=a;bad.unblocked=false;assert(!e.open(bad,world(),40));bad=a;bad.parent[4]++;assert(!e.open(bad,world(),40));Current c=world();c.parent[0]++;assert(!e.open(a,c,40));c=world();c.rect.x=0;assert(!e.open(a,c,40));}
 {Book book;assert(book.open(a,world(),40)&&book.open(b,world(),40));assert(book.find(a.key)&&book.find(b.key));book.close(a.key);assert(!book.find(a.key)&&book.find(b.key));book.clear();assert(!book.find(b.key));}
 {Book book;assert(book.open(a,world(),40));assert(!book.open(a,world(),40));assert(book.find(a.key)->phase==Entry::Phase::Invalid);book.close(a.key);assert(book.open(a,world(),40));}
 {Book book;for(unsigned i=0;i<Book::Capacity;i++)assert(book.open(scope(10+i,20+i,30+i,40+i),world(),40));assert(!book.open(scope(100,200,300,400),world(),40));}
 std::puts("PASS bounded live-domain Map receipt; no final draw or placement authority");
}
