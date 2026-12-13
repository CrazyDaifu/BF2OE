#include "../src/deployment_origin_diagnostic.hpp"
#include <cassert>
#include <cstdint>
#include <unordered_map>

struct Reader {std::unordered_map<uint32_t,uint32_t> words;bool operator()(uint32_t a,uint32_t& v){auto i=words.find(a);if(i==words.end())return false;v=i->second;return true;}};
int main(){
 using namespace huddeploymentorigin;const uint32_t exe=0x400000,mgr=0x10000,sys=0x11000,root=0x12000,ptr=0x13000,pv=0x14000,child=0x15000;
 Reader r;r.words[exe+0x610890]=mgr;r.words[mgr]=exe+0x526130;r.words[mgr+0xf4]=sys;r.words[sys]=exe+0x535410;
 r.words[sys+0x18]=root;r.words[sys+0x20]=ptr;r.words[ptr]=pv;r.words[pv+0x40]=exe+0x428e70;
 r.words[ptr+0x10]=1;r.words[ptr+0xc]=child;
 auto id=identity(exe,mgr,r);assert(id.systemKnown&&id.cursorKnown&&id.pointerChild==child);
 r.words[0x7000]=0x7100;r.words[0x7004]=exe+0x42a290;
 r.words[0x7100]=0;r.words[0x7104]=0;
 r.words[0x7008]=sys;r.words[0x700c]=sys+0x28;r.words[0x7010]=sys+4;r.words[0x7014]=0;r.words[0x7018]=0x7100-0x1c;
 assert(classify(0x7000,0x6000,0x8000,exe,id,r)==Origin::Ui);
 r.words.erase(0x7100);assert(classify(0x7000,0x6000,0x8000,exe,id,r)==Origin::Unknown);r.words[0x7100]=0;
 r.words[0x7200]=0x7300;r.words[0x7204]=exe+0x428f32;
 r.words[0x7208]=sys;r.words[0x720c]=0x7300-0x10;r.words[0x7210]=0x7300-0x2c;r.words[0x7214]=0;r.words[0x7218]=0x7300-0x48;
 r.words[0x7300]=0;r.words[0x7304]=exe+0x428d82;r.words[0x7308]=sys;r.words[0x730c]=exe+0x42a29b;
 assert(classify(0x7200,0x6000,0x8000,exe,id,r)==Origin::Cursor);
 r.words[0x730c]=0;assert(classify(0x7200,0x6000,0x8000,exe,id,r)==Origin::Unknown);r.words[0x730c]=exe+0x42a29b;
 r.words[ptr+0xc]=0;assert(classify(0x7200,0x6000,0x8000,exe,id,r)==Origin::Unknown);r.words[ptr+0xc]=child;
 r.words[mgr]=0;assert(!identity(exe,mgr,r).systemKnown);r.words[mgr]=exe+0x526130;
 const uint32_t items=0x16000,itemsV=exe+0x49e968;r.words[exe+0x58734c]=items;r.words[items]=itemsV;
 r.words[itemsV+0x10]=exe+0x66240;r.words[itemsV+0x14]=exe+0x682e0;r.words[itemsV+0x18]=exe+0x681a0;r.words[items+0x1d0]=0x10000;
 assert(deploymentOwner(exe,r)==items);r.words[items+0x1d0]=0;assert(!deploymentOwner(exe,r));r.words[items+0x1d0]=0x10000;
 Receipt a;assert(a.begin(1,1,99,88,123));a.production(1,99,88,0,6,true,Origin::Ui);a.production(1,99,88,6,12,true,Origin::Ui);
 a.upload(1,99,88,12,true,true);assert(a.finish(1,99,88,12,true,true)==Origin::Ui);
 a.stopBurst();assert(!a.due(400)&&a.due(501));assert(a.begin(501,2,99,88,123));a.production(2,99,88,0,6,true,Origin::Cursor);
 a.production(2,99,88,6,12,true,Origin::Ui);a.upload(2,99,88,12,true,true);assert(a.finish(2,99,88,12,true,true)==Origin::Unknown);assert(a.flags&Receipt::MixedOrigins);
 assert(a.begin(1001,3,99,88,123));a.production(3,99,88,0,6,true,Origin::Cursor);a.upload(3,99,88,6,true,false);
 assert(a.finish(3,99,88,6,true,true)==Origin::Unknown);
 assert(a.begin(1501,4,99,88,123));a.production(4,99,88,0,6,true,Origin::Cursor);a.upload(4,99,88,6,true,true);
 assert(a.finish(4,99,88,6,true,false)==Origin::Unknown);
 assert(a.begin(2001,5,99,88,123));for(unsigned i=0;i<65;++i)a.production(5,99,88,i*6,(i+1)*6,true,Origin::Cursor);
 a.upload(5,99,88,390,true,true);assert(a.finish(5,99,88,390,true,true)==Origin::Unknown);
 assert(a.begin(2501,6,99,88,123));a.production(6,99,88,0,6,true,Origin::Cursor);a.production(6,99,88,12,18,true,Origin::Cursor);
 a.upload(6,99,88,18,true,true);assert(a.finish(6,99,88,18,true,true)==Origin::Unknown);
 assert(a.begin(3001,7,99,88,123));a.production(7,99,88,0,6,false,Origin::Ui);a.upload(7,99,88,6,true,true);
 assert(a.finish(7,99,88,6,true,true)==Origin::Unknown);
 assert(a.begin(3501,8,99,88,123));a.production(8,99,88,0,6,true,Origin::Ui);a.upload(9,99,88,6,true,true);
 assert(a.finish(8,99,88,6,true,true)==Origin::Unknown);
 assert(a.begin(4001,9,99,88,123));a.production(9,99,88,0,6,true,Origin::Ui);a.upload(9,99,88,6,false,true);
 assert(a.finish(9,99,88,6,true,true)==Origin::Unknown);

 // Two UI-first samples do not consume the independent cursor quota. Further
 // UI-first batches are skipped without claiming their full source; a cursor
 // batch later in the same finite window can still be captured and closed.
 Receipt b;
 for(unsigned i=0;i<2;++i){assert(b.probe(10));assert(b.acceptFirst(Origin::Ui));assert(b.begin(10,10+i,99,88,123));b.started(Origin::Ui);
  b.production(10+i,99,88,0,6,true,Origin::Ui);b.upload(10+i,99,88,6,true,true);assert(b.finish(10+i,99,88,6,true,true)==Origin::Ui);}
 assert(b.uiStarts==Receipt::UiQuota&&b.uiSamples==Receipt::UiQuota);
 assert(b.probe(10)&&!b.acceptFirst(Origin::Ui)&&b.skippedUi==1);
 assert(b.probe(10)&&b.acceptFirst(Origin::Cursor));assert(b.begin(10,12,99,88,123));b.started(Origin::Cursor);
 b.production(12,99,88,0,6,true,Origin::Cursor);b.upload(12,99,88,6,true,true);
 assert(b.finish(12,99,88,6,true,true)==Origin::Cursor&&b.cursorStarts==1&&b.cursorSamples==1);
 // Even with a known first producer, a later unknown or a scene change
 // invalidates attribution for the whole batch; it never claims UI/cursor.
 assert(b.probe(10)&&b.acceptFirst(Origin::Cursor));assert(b.begin(10,13,99,88,123));b.started(Origin::Cursor);
 b.production(13,99,88,0,6,true,Origin::Cursor);b.production(13,99,88,6,12,true,Origin::Unknown);
 b.upload(13,99,88,12,true,true);assert(b.finish(13,99,88,12,true,true)==Origin::Unknown);
 assert(b.probe(10)&&b.acceptFirst(Origin::Cursor));assert(b.begin(10,14,99,88,123));b.started(Origin::Cursor);
 b.production(14,99,88,0,6,true,Origin::Cursor);b.upload(14,99,88,6,true,true);
 assert(b.finish(14,99,88,6,true,false)==Origin::Unknown&&(b.flags&Receipt::SceneUnproven));

 // A non-deployment or unreadable scene ends the current burst and does not
 // consume candidate probes; the next timed window may begin a new search.
 Receipt idle;assert(idle.probe(0));idle.stopBurst();assert(!idle.probe(499)&&idle.probes==0);assert(idle.probe(500));
 // Source scans are bounded per window and per session even when every first
 // producer is a UI batch after that source quota has already been reached.
 Receipt capped;capped.uiStarts=Receipt::UiQuota;uint32_t now=0;
 for(unsigned i=0;i<Receipt::MaxCandidateProbes;++i){if(!capped.probe(now)){now+=Receipt::IntervalMs;assert(capped.probe(now));}
  assert(!capped.acceptFirst(Origin::Ui));}
 assert(capped.probes==Receipt::MaxCandidateProbes&&!capped.probe(now));assert(capped.takeExhaustion()&&!capped.takeExhaustion());
}
