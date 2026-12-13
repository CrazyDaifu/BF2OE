#include "../src/batch_core.hpp"
#include <assert.h>
#include <stdio.h>
using namespace hud_batch;
static unsigned cases=0;
struct Fixture {
 Core c; Production p; Upload u; Draw d;
 Fixture(){
  p.quad=0x10000;p.thread=7;p.count=6;p.delta=6;p.packet=p.quad+0x64;
  p.valid=true;p.eligible=true;p.guiScope=true;p.producer.producerToken=0x20000;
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
#include "../src/batch_math_capture.hpp"
#include <type_traits>
static void multi(Fixture& f){f.produce();f.append();++f.p.producer.producerToken;++f.p.producer.scopeSerial;f.p.producer.fieldIndex=1;
 assert(f.c.production(f.p)==MixedProducer);f.u.count=f.d.count=9;f.d.primitiveCount=3;assert(f.c.upload(f.u)==Ok);}
int main(){
 {CASE;Fixture f;multi(f);assert(!f.c.wantsStream(f.d));assert(f.c.wantsWholeBatchStream(f.d));
  assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==MathUnproven);assert(!f.c.ticket.valid);}
 {CASE;Fixture f;multi(f);f.d.mathCertified=true;
  assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==Ok);assert(f.c.stats.wholeBatchMathCertified==1&&f.c.stats.pureCandidates==0);
  assert(f.c.consumeCompleteBatchProvenance(f.d)==TicketMissing);assert(!Core::apply_enabled);}
 {CASE;Fixture f;multi(f);f.d.mathCertified=true;assert(f.c.draw(f.d)==MixedProducer);assert(!f.c.ticket.valid);}
 // Non-tick complete queues can grant only generic provenance, never tick authority.
 {CASE;Fixture f;f.p.eligible=false;assert(f.c.production(f.p)==MixedProducer);assert(f.c.upload(f.u)==Ok);
  assert(!f.c.wantsWholeBatchStream(f.d)&&f.c.wantsCompleteBatchStream(f.d));
  assert(f.c.consumeCompleteBatchProvenance(f.d)==Ok);assert(f.c.stats.completeBatchReceipts==1&&f.c.stats.wholeBatchMathCertified==0);}
 {CASE;Fixture f;f.p.eligible=false;assert(f.c.production(f.p)==MixedProducer);assert(f.c.upload(f.u)==Ok);f.d.mathCertified=true;
  assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==MixedProducer);assert(!f.c.ticket.valid);}
 // A single unknown interval cannot be healed by later selected tokens.
 {CASE;Fixture f;f.produce();f.append();f.p.eligible=false;assert(f.c.production(f.p)==MixedProducer);
  f.append();f.p.eligible=true;assert(f.c.production(f.p)==MixedProducer);f.u.count=f.d.count=12;f.d.primitiveCount=4;assert(f.c.upload(f.u)==Ok);
  f.d.mathCertified=true;assert(!f.c.wantsWholeBatchStream(f.d));assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==MixedProducer);}
 // Mid-generation owner change, even back to the first owner, poisons generic context.
 {CASE;Fixture f;f.produce();f.append();++f.p.producer.manager;assert(f.c.production(f.p)==MixedProducer);
  f.append();--f.p.producer.manager;assert(f.c.production(f.p)==MixedProducer);f.u.count=f.d.count=12;f.d.primitiveCount=4;assert(f.c.upload(f.u)==Ok);
  assert(!f.c.wantsCompleteBatchStream(f.d));assert(f.c.consumeCompleteBatchProvenance(f.d)==OwnerChanged);}
 for(unsigned mode=0;mode<7;++mode){CASE;Fixture f;multi(f);f.d.mathCertified=true;
  if(mode==0)f.d.streamVB++;if(mode==1)f.d.streamOffset=4;if(mode==2)f.d.streamStride=48;
  if(mode==3)f.d.declarationFloat3=false;if(mode==4)f.d.ordinaryFrequency=false;if(mode==5)f.d.streamChecked=false;
  if(mode==6)f.d.owner.cameraToken++;
  const auto r=f.c.consumeWholeBatchOwnedSameTarget(f.d);assert(r==(mode==6?OwnerChanged:StreamUnproven));assert(!f.c.ticket.valid);}
 {CASE;Fixture f;multi(f);f.d.ordinary=false;assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==NotOrdinary);assert(f.c.ticket.valid);}
 {CASE;Fixture f;multi(f);f.c.stop();f.d.mathCertified=true;assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==Stopped);}
 {CASE;Fixture f;multi(f);f.c.fault();f.d.mathCertified=true;assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==SessionFault);}
 {CASE;Fixture f;multi(f);++f.d.thread;assert(f.c.consumeCompleteBatchProvenance(f.d)==SessionFault);assert(f.c.disabled);}
 // Real external source certificate, not a fieldMask/identity heuristic.
 for(unsigned changed=0;changed<2;++changed){CASE;Fixture f;multi(f);hudbatchmath::Source s;
  s.renderer=f.d.owner.renderer;s.camera=f.d.owner.cameraToken;s.epoch=1;s.mode=1;s.domainSites=hudbatchmath::NativeDomainMask;
  s.width=800;s.height=600;s.nearPlane=.01f;s.farDistance=1;s.world=hudmath::identity();s.world[1][1]=-1;
  s.view=hudmath::identity();s.projection=hudmath::identity();s.projection[0][0]=2.f/800;s.projection[1][1]=2.f/600;s.projection[3][2]=-.01f;
  hudbatchmath::Emission e;e.observe(f.c.batch.generation,0,6,&s);e.observe(f.c.batch.generation,6,9,&s);
  hudbatchmath::DrawEvidence v;v.viewportObserved=true;v.target=12;v.width=v.targetWidth=1920;v.height=v.targetHeight=1080;
  if(changed)s.world[0][0]=-.5f;
  auto cert=hudbatchmath::certify(e,f.c.batch.generation,f.d.count,&s,v);f.d.mathCertified=static_cast<bool>(cert);
  assert(f.c.consumeWholeBatchOwnedSameTarget(f.d)==(changed?MathUnproven:Ok));
 }
 static_assert(std::is_trivially_copyable<Core>::value,"fixed snapshot core");
 printf("wholebatch policy: %u cases PASS; explicit all-tick same-target and generic provenance, no APPLY\n",cases);
}
