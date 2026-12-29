#include "../src/outboard_runtime_diagnostic.hpp"
#include <cassert>
#include <cstdio>
using namespace hudoutboard;
static Row row(Key domain,uint32_t node,uint32_t branch,bool visible){Row r;r.domain=domain;r.node=node;r.frame=node+7;r.branch=branch;r.kind=0;r.inGame=1;r.passive=1;
 r.valid=1;r.leaves=visible?1:0;if(visible){r.bounds[0]=-485;r.bounds[1]=135;r.bounds[2]=-389;r.bounds[3]=290;}return r;}
int main(){
 Trace t;const Key old{10,20,1},inner{10,20,2},outer{30,40,3};const Scope scopes[]={{inner,200,true},{outer,201,true}};
 const float rect[4]={-507,157,127,128};
 assert(Trace::eligible(true,true,true,true));assert(!Trace::eligible(false,true,true,true));assert(!Trace::eligible(true,false,true,true));
 assert(!Trace::eligible(true,true,false,true));assert(!Trace::eligible(true,true,true,false));
 // Delay until stable and keep the cheap in-memory prior window bounded.
 assert(!t.due(1499)&&t.due(1500));
 t.startPrior(1500,outer.node,3);assert(!t.wantsExit());
 t.priorNode=outer.node;
 t.startPrior(1499,outer.node,3);assert(!t.wantsExit());
 t.startPrior(1500,inner.node,2);assert(!t.wantsExit());
 t.startPrior(1500,outer.node,3);assert(t.wantsExit());
 t.closePrior(2);assert(t.wantsExit());
 t.observe(row(old,99,90,true));t.observe(row(inner,100,200,false));
 assert(!t.begin(1499,300,rect,scopes,2));assert(t.begin(1500,300,rect,scopes,2));assert(t.rowCount==1);
 // Empty descendants do not consume any of the three visible-trace slots.
 assert(t.append(row(outer,101,201,false)));bool visible=true;
 assert(!t.finishIfLast(inner,visible));assert(!t.append(row(inner,102,202,true)));
 assert(t.finishIfLast(outer,visible)&&!visible);t.finish(false);assert(t.traces==0&&t.attempts==1);
 assert(!t.wantsExit()&&!t.due(2999)&&t.due(3000));
 t.startPrior(2999,outer.node,5);assert(!t.wantsExit());
 t.startPrior(3000,outer.node,5);assert(t.wantsExit()&&!t.count);
 assert(!t.begin(3000,300,rect,scopes,2)); // same live traversal cannot be sampled again
 const Key nextInner{10,20,4},nextOuter{30,40,5};const Scope nextScopes[]={{nextInner,200,true},{nextOuter,201,true}};
 Row before=row(nextOuter,111,211,true);before.nameValid=1;std::strcpy(before.name,"CPInformationItems");t.observe(before);
 assert(t.begin(3000,300,rect,nextScopes,2));assert(t.rowCount==1&&t.rows[0].prior&&std::strcmp(t.rows[0].row.name,"CPInformationItems")==0);
 // Map itself is excluded; both Split and Transform-style sibling exits can
 // provide a nearby observation. Closed inner scopes reject late rows.
 Row map=row(nextInner,112,200,true);assert(t.append(map));assert(!t.nearby(map));
 Row after=row(nextInner,113,210,true);after.kind=1;assert(t.append(after)&&t.nearby(after));
 assert(!t.finishIfLast(nextInner,visible));assert(!t.append(after));
 assert(t.finishIfLast(nextOuter,visible)&&visible);t.finish(true);assert(t.traces==1);
 // Identical node/frame in another traversal cannot be associated via reuse.
 Trace reused;reused.observe(row(old,501,22,true));const Scope fresh[]={{{10,20,2},200,true}};
 assert(reused.begin(1500,300,rect,fresh,1)&&reused.rowCount==0);
 Row duplicate=row(fresh[0].key,502,210,true);reused.append(duplicate);duplicate.ownShift=5;reused.append(duplicate);
 assert(reused.rowCount==1&&reused.rows[0].row.ownShift==5);
 reused.abandon();assert(!reused.active&&!reused.append(duplicate));
 // Attempts and buffered rows have hard caps; empty attempts do not raise traces.
 Trace idle;idle.priorNode=outer.node;unsigned exits=0;
 for(unsigned ms=0;ms<30000;ms+=10){
  idle.startPrior(ms,outer.node,ms+1);
  exits+=idle.wantsExit();idle.closePrior(ms+1);
 }
 assert(exits==19&&!idle.wantsExit());
 idle.startPrior(30000,outer.node,30001);idle.abandon();assert(!idle.wantsExit()&&!idle.priorNode);
 Trace capped;
 for(unsigned i=0;i<Trace::MaxAttempts;++i){const Key key{10,20,uint64_t(i+1)};const Scope scope[]={{key,200,true}};assert(capped.begin(1500+i*1500,300,rect,scope,1));
  for(unsigned k=0;k<Trace::MaxRows+3;++k)capped.append(row(key,1000+k,201,false));
  assert(capped.rowCount==Trace::MaxRows&&capped.rowOverflow==3);assert(capped.finishIfLast(key,visible)&&!visible);capped.finish(false);}
 assert(capped.exhausted()&&capped.traces==0&&!capped.due(100000));
 Trace full;for(unsigned i=0;i<Trace::MaxTraces;++i){const Key key{10,20,uint64_t(i+1)};const Scope scope[]={{key,200,true}};assert(full.begin(1500+i*1500,300,rect,scope,1));full.append(row(key,100+i,201,true));
  assert(full.finishIfLast(key,visible)&&visible);full.finish(true);}
 assert(full.exhausted()&&full.traces==Trace::MaxTraces);
 std::puts("PASS outboard traversal: delayed bounded prior/post, live domain serials, visible-only quota and cancellation");
}
