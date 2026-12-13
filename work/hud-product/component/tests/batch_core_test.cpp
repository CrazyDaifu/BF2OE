#include "../src/batch_core.hpp"
#include <assert.h>
#include <stdio.h>
using namespace hud_batch;
static unsigned cases=0;
struct Fixture {
 Core c; Production p; Upload u; Draw d;
 Fixture(){
  p.quad=0x10000;p.thread=7;p.count=6;p.delta=6;p.packet=p.quad+0x64;
  p.valid=true;p.eligible=true;p.producer.producerToken=0x20000;
  p.producer.manager=0x30000;p.producer.controller=0x40000;
  p.producer.scopeSerial=1;p.producer.cameraToken=0x50000;
  p.producer.renderer=0xa0000;p.producer.device=0xb0000;p.producer.axis=2;p.producer.canvasWidthBits=0x44480000;
  p.producer.canvasHeightBits=0x44160000;p.producer.mode=1;
  u.quad=p.quad;u.thread=p.thread;u.count=6;u.flushFrame=0x60000;
  u.wrapper=0x70000;u.nativeVB=0x80000;u.stride=44;
  u.lockCount=1;u.lockResult=0x90000;u.valid=true;
  d.quad=u.quad;d.thread=u.thread;d.count=6;d.primitiveCount=2;d.type=4;
  d.flushFrame=u.flushFrame;d.wrapper=u.wrapper;d.nativeVB=u.nativeVB;
  d.owner=p.producer;d.ordinary=true;d.valid=true;
  d.streamChecked=true;d.declarationFloat3=true;d.ordinaryFrequency=true;
  d.streamVB=u.nativeVB;d.streamStride=44;
 }
 void produce(){assert(c.production(p)==Ok);}
 void ready(){produce();assert(c.upload(u)==Ok);}
 void append(U n=3){p.delta=n;p.packet=p.quad+0x64+44*p.count;p.count+=n;}
};
#define CASE ++cases
int main(){
 // Distinguish all-fresh-tick multi-producer observations without widening admission.
 for(unsigned mode=0;mode<5;++mode){CASE;Fixture f;f.produce();f.append();
  f.p.producer.scopeSerial=2;f.p.producer.fieldIndex=1;
  if(mode!=4)++f.p.producer.producerToken;
  if(mode==1)f.p.eligible=false;
  if(mode==2)++f.p.producer.cameraToken;
  assert(f.c.production(f.p)==MixedProducer);
  f.u.count=f.d.count=9;f.d.primitiveCount=3;assert(f.c.upload(f.u)==Ok);
  if(mode==3)f.c.ticket.valid=false;
  bool expected=mode==0||mode==4;
  assert(!f.c.wantsStream(f.d));assert(f.c.multiTickTicketCandidate(f.d)==expected);
  assert(f.c.draw(f.d)==MixedProducer);assert(f.c.stats.pureCandidates==0);
  assert(f.c.stats.allTickMultiProducerTicketDraws==unsigned(expected));
  assert(f.c.stats.allTickDifferentTokenTicketDraws==unsigned(mode==0));
  if(expected)assert(f.c.batch.fieldMask==3);
 }

 {CASE;Fixture f;f.ready();assert(f.c.wantsStream(f.d));assert(f.c.wantsStream(f.d));
  assert(f.c.ticket.valid);assert(f.c.draw(f.d)==MathUnproven);assert(!f.c.ticket.valid);
  assert(f.c.stats.pureCandidates==1);assert(f.c.draw(f.d)==TicketMissing);}
 {CASE;Fixture f;f.p.producer.axis=1;assert(f.c.production(f.p)==WrongProducerAxis);
  assert(!f.c.batch.pure);}
 {CASE;Fixture f;f.ready();f.d.mathCertified=true;assert(f.c.draw(f.d)==Ok);
  static_assert(!Core::apply_enabled,"diagnostic must not apply");}
 // An early native +6 followed by exception has no completed-production event.
 {CASE;Fixture f;assert(f.c.upload(f.u)==UploadUnproven);assert(!f.c.wantsStream(f.d));}
 // Clipped fan: every committed +3 is observed, not one imagined +6.
 {CASE;Fixture f;f.p.count=f.p.delta=3;f.produce();f.append();f.produce();f.append();f.produce();
  assert(f.c.batch.covered==9&&f.c.stats.slow==3&&f.c.stats.generations==1);
  f.u.count=f.d.count=9;f.d.primitiveCount=3;assert(f.c.upload(f.u)==Ok);
  assert(f.c.draw(f.d)==MathUnproven);}
 // Material change flush is old unselected queue, independent of current selected scope.
 {CASE;Fixture f;f.p.eligible=false;assert(f.c.production(f.p)==MixedProducer);
  assert(f.c.upload(f.u)==Ok);assert(f.c.draw(f.d)==MixedProducer);}
 // Delayed flush under different scope: resolve owners only; no cached node read.
 {CASE;Fixture f;f.ready();f.d.owner.producerToken=0xdead;f.d.owner.scopeSerial=900;
  assert(f.c.draw(f.d)==MathUnproven);}
 {CASE;Fixture f;f.produce();f.append();f.p.eligible=false;assert(f.c.production(f.p)==MixedProducer);
  f.append();f.p.eligible=true;assert(f.c.production(f.p)==MixedProducer);assert(!f.c.batch.pure);}
 {CASE;Fixture f;f.produce();f.append();++f.p.producer.producerToken;
  assert(f.c.production(f.p)==MixedProducer);}
 {CASE;Fixture f;f.produce();f.append();++f.p.producer.scopeSerial;
  assert(f.c.production(f.p)==MixedProducer);}
 {CASE;Fixture f;f.produce();f.append();f.p.producer.axis=1;
  assert(f.c.production(f.p)==WrongProducerAxis);}
 {CASE;Fixture f;f.p.count=12;f.p.packet+=44*6;assert(f.c.production(f.p)==UnknownPrefix);
  f.p.count=6;f.p.packet=f.p.quad+0x64;f.produce();assert(!f.c.batch.poisoned);}
 {CASE;Fixture f;f.produce();f.append(6);f.append(3);assert(f.c.production(f.p)==CoverageGap);}
 // Discard/reset established by the next exact zero-origin interval, invalidates old ticket.
 {CASE;Fixture f;f.ready();auto gen=f.c.batch.generation;f.produce();
  assert(f.c.batch.generation==gen+1&&!f.c.ticket.valid);assert(f.c.draw(f.d)==TicketMissing);}
 {CASE;Fixture f;f.p.count=Capacity;f.p.packet+=44*(Capacity-6);
  assert(f.c.production(f.p)==InvalidObservation);}
 {CASE;Fixture f;f.produce();f.append();++f.p.quad;++f.p.packet;
  assert(f.c.production(f.p)==CoverageGap);assert(f.c.batch.poisoned);
  f.p.count=f.p.delta=6;f.p.packet=f.p.quad+0x64;f.produce();
  assert(!f.c.batch.poisoned&&!f.c.disabled);}
 {CASE;Fixture f;f.produce();++f.p.thread;assert(f.c.production(f.p)==SessionFault);
  --f.p.thread;assert(f.c.production(f.p)==SessionFault);}
 {CASE;Fixture f;f.ready();f.c.fault();assert(!f.c.ticket.valid);
  assert(f.c.production(f.p)==SessionFault);assert(f.c.draw(f.d)==SessionFault);}
 {CASE;Fixture f;f.ready();f.p.valid=false;assert(f.c.production(f.p)==InvalidObservation);
  assert(!f.c.ticket.valid&&f.c.batch.poisoned);f.p.valid=true;f.produce();}
 {CASE;Fixture f;++f.p.packet;assert(f.c.production(f.p)==InvalidPacket);}
 {CASE;Fixture f;f.p.quad=0xffffff80;f.p.packet=f.p.quad+0x64;
  assert(f.c.production(f.p)==InvalidPacket);}
 {CASE;Fixture f;f.ready();auto gen=f.c.batch.generation;++f.p.quad;++f.p.packet;
  f.produce();assert(f.c.batch.quad==f.p.quad&&f.c.batch.generation==gen+1);
  assert(!f.c.ticket.valid&&!f.c.disabled);assert(f.c.draw(f.d)==CoverageGap);}
 // VB wrap is native's reset to S=0 before successful Lock. Nonzero legal starts also work.
 {CASE;Fixture f;f.ready();f.u.start=f.d.start=Capacity-7;assert(f.c.upload(f.u)==Ok);
  assert(f.c.draw(f.d)==MathUnproven);f.u.start=f.d.start=0;
  assert(f.c.upload(f.u)==Ok);assert(f.c.draw(f.d)==MathUnproven);}
 {CASE;Fixture f;f.produce();f.u.start=Capacity-6;assert(f.c.upload(f.u)==UploadUnproven);}
 {CASE;Fixture f;f.ready();f.u.lockResult=0;assert(f.c.upload(f.u)==LockFailed);
  assert(!f.c.ticket.valid);assert(f.c.draw(f.d)==TicketMissing);}
 {CASE;Fixture f;f.produce();f.u.lockCount=2;assert(f.c.upload(f.u)==UploadUnproven);}
 {CASE;Fixture f;f.produce();f.u.zeroSentinel=1;assert(f.c.upload(f.u)==InvalidObservation);}
 {CASE;Fixture f;f.produce();f.u.stride=48;assert(f.c.upload(f.u)==UploadUnproven);}
 {CASE;Fixture f;f.ready();f.d.lockCount=1;assert(!f.c.wantsStream(f.d));
  assert(f.c.draw(f.d)==UnlockFailed);assert(!f.c.ticket.valid);}
 for(unsigned mode=0;mode<6;++mode){CASE;Fixture f;f.ready();
  if(mode==0)++f.d.streamVB;
  if(mode==1)f.d.streamOffset=4;
  if(mode==2)f.d.streamStride=48;
  if(mode==3)f.d.streamChecked=false;
  if(mode==4)f.d.declarationFloat3=false;
  if(mode==5)f.d.ordinaryFrequency=false;
  assert(f.c.draw(f.d)==StreamUnproven);assert(!f.c.ticket.valid);
  const Sample& s=f.c.samples[(f.c.stats.samples-1)%SampleCapacity];
  assert(s.streamVB==f.d.streamVB&&s.streamOffset==f.d.streamOffset&&s.streamStride==f.d.streamStride);
  assert(s.declarationFloat3==f.d.declarationFloat3&&s.ordinaryFrequency==f.d.ordinaryFrequency);}
 for(unsigned mode=0;mode<6;++mode){CASE;Fixture f;f.ready();
  if(mode==0)++f.d.flushFrame;
  if(mode==1)++f.d.wrapper;
  if(mode==2)++f.d.nativeVB;
  if(mode==3)++f.d.start;
  if(mode==4)++f.c.ticket.generation;
  if(mode==5)++f.d.thread;
  assert(!f.c.wantsStream(f.d));auto r=f.c.draw(f.d);
  assert(r==TicketMismatch||r==CoverageGap||r==SessionFault);assert(!f.c.ticket.valid);}
 for(unsigned mode=0;mode<8;++mode){CASE;Fixture f;f.ready();
  if(mode==0)++f.d.owner.manager;
  if(mode==1)++f.d.owner.controller;
  if(mode==2)++f.d.owner.cameraToken;
  if(mode==3)++f.d.owner.canvasWidthBits;
  if(mode==4)++f.d.owner.canvasHeightBits;
  if(mode==5)++f.d.owner.mode;
  if(mode==6)++f.d.owner.renderer;
  if(mode==7)++f.d.owner.device;
  assert(!f.c.wantsStream(f.d));assert(f.c.draw(f.d)==OwnerChanged);}
 {CASE;Fixture f;f.ready();f.d.ordinary=false;assert(f.c.draw(f.d)==NotOrdinary);
  assert(f.c.ticket.valid);f.d.ordinary=true;assert(f.c.draw(f.d)==MathUnproven);}
 for(unsigned mode=0;mode<4;++mode){CASE;Fixture f;f.ready();
  if(mode==0)f.d.primitiveCount=UINT32_MAX;
  if(mode==1)f.d.type=5;
  if(mode==2)f.d.valid=false;
  if(mode==3)f.d.count=0;
  assert(f.c.draw(f.d)==DrawMismatch);assert(!f.c.ticket.valid);}
 {CASE;Fixture f;f.ready();f.u.valid=false;assert(f.c.upload(f.u)==InvalidObservation);
  assert(f.c.batch.poisoned&&!f.c.ticket.valid);f.u.valid=true;
  assert(f.c.upload(f.u)==UploadUnproven);f.produce();assert(f.c.upload(f.u)==Ok);}
 {CASE;Fixture f;f.ready();++f.u.thread;assert(f.c.upload(f.u)==SessionFault);}
 {CASE;Fixture f;f.ready();f.c.stop();assert(f.c.draw(f.d)==Stopped);
  assert(f.c.upload(f.u)==Stopped);assert(f.c.production(f.p)==Stopped);}
 {CASE;Fixture f;for(unsigned i=0;i<1000;++i)f.produce();
  assert(f.c.stats.samples==1000&&f.c.stats.generations==1000);
  assert(f.c.samples[999%SampleCapacity].generation==1000);}
 {CASE;Fixture f;f.c.batch.generation=UINT64_MAX;
  assert(f.c.production(f.p)==SessionFault);assert(f.c.disabled);}
 printf("batch_core: %u cases PASS (production core, no native/GPU certificate)\n",cases);
}
