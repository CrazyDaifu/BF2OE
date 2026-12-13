#include "../src/wide_picture_fade_diagnostic.hpp"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <map>

struct Reader {
 std::map<uint32_t,uint32_t> words;
 std::map<uint32_t,unsigned> visits;
 unsigned reads=0,changeAt=0,hits=0;uint32_t changeAddress=0,changedValue=0;
 bool operator()(uint32_t address,uint32_t& value) {
  ++reads;++visits[address];auto it=words.find(address);if(it==words.end())return false;
  value=it->second;if(address==changeAddress&&++hits==changeAt)value=changedValue;
  return true;
 }
};
static constexpr uint32_t exe=0x400000,show=0x10000,showV=0x20000,pred=0x30000,predV=0x40000;
static constexpr uint32_t wrapperV=0x50000,wrapperBase=0x60000,effectBase=0x70000,effectV=0x80000;
static void setup(widepicture::Recorder& rec,Reader& r,unsigned count=1,bool predicate=true,bool nullEffect=false){
 rec.active=true;rec.valid=true;rec.geometryNode=0x999;rec.witness.node=0x888;
 rec.evidence.reason=widepicture::Reject::ShowFade;rec.evidence.node=show;rec.size=1;
 rec.nodes[0]={show,showV,exe+0x435df0,0,0,0,{0x3f000000,0,0,0}};
 r.words[show]=showV;r.words[showV+0x54]=exe+0x435df0;r.words[show+0x14]=0x3f000000;r.words[show+8]=predicate?pred:0;
 if(predicate){r.words[pred]=predV;r.words[predV+0x5c]=exe+0x1234;}
 r.words[wrapperV+0x54]=exe+0x42c4e0;r.words[wrapperV+0x68]=exe+0xd2ab0;
 const uint32_t offsets[4]={0x40,0x44,0x4c,0x50};
 for(unsigned j=0;j<4;++j)r.words[effectV+offsets[j]]=exe+0x2000+j*16;
 r.words[effectV+0x48]=0xdeadbeefu; // unrelated virtual slot must not be read
 for(unsigned i=0;i<count;++i){const uint32_t node=wrapperBase+i*0x100,object=nullEffect?0:effectBase+i*0x100;
  rec.nodes[rec.size++]={node,wrapperV,exe+0x42c4e0,0,object,exe+0xd2ab0,{0,0,0,0}};
  r.words[node]=wrapperV;r.words[node+8]=object;if(object)r.words[object]=effectV;
 }
}
int main(){
 {widepicture::Recorder rec;Reader r;setup(rec,r);unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&budget==0&&e.status==widefade::Status::Complete);
  assert(e.show==show&&e.alpha==0x3f000000&&e.predicate==pred&&e.predicateVptr==predV&&e.predicateMethod==exe+0x1234);
  assert(e.effectsSeen==1&&e.effectsStored==1&&e.effects[0].wrapper==wrapperBase&&e.effects[0].object==effectBase&&e.effects[0].slots[3]==exe+0x2030);
  assert(e.effects[0].slots[0]==exe+0x2000&&e.effects[0].slots[1]==exe+0x2010&&e.effects[0].slots[2]==exe+0x2020);
  assert(r.visits[effectV+0x40]==2&&r.visits[effectV+0x44]==2&&r.visits[effectV+0x4c]==2&&r.visits[effectV+0x50]==2);
  assert(r.visits.find(effectV+0x48)==r.visits.end());
  assert(r.reads<=312);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r,1,false,true);unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::Complete&&e.predicate==0&&e.effectsStored==1&&e.effects[0].object==0);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r);unsigned budget=0;widefade::Evidence e;
  assert(!widefade::capture(rec,exe,budget,r,e)&&r.reads==0&&e.status==widefade::Status::NotCaptured);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r);r.words.erase(predV+0x5c);unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::ReadFailure&&e.failedAddress==predV+0x5c);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r);r.changeAddress=show+8;r.changeAt=2;r.changedValue=pred+4;unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::Changed&&e.failedAddress==show+8);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r);r.changeAddress=wrapperV+0x54;r.changeAt=2;r.changedValue=0;unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::Changed&&e.failedAddress==wrapperV+0x54);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r,17);unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::Truncated&&e.effectsSeen==17&&e.effectsStored==16);
 }
 {widepicture::Recorder rec;Reader r;setup(rec,r);rec.evidence.reason=widepicture::Reject::NoWitness;unsigned budget=1;widefade::Evidence e;
  assert(widefade::capture(rec,exe,budget,r,e)&&e.status==widefade::Status::Invalid&&r.reads==0);
 }
 std::puts("wide_picture_fade_diagnostic: PASS");
}
