#include "ai_product_coordinator.hpp"
#include <cassert>
#include <cstdio>
using namespace bf2oe_ai_product;
struct Platform {
    bool inner=false,outer=false, exited=false; Word refs=0,closed=0;
    void lock(){assert(!inner);inner=true;}void unlock(){assert(inner);inner=false;}
    void engine_lock(){assert(!outer);outer=true;}void engine_unlock(){assert(outer);outer=false;}
    RetainResult retain_from_address(Word){assert(outer&&!inner);++refs;return {0x10000000,0,true};}
    ReleaseResult release_module(Word m){assert(outer&&!inner&&m==0x10000000&&refs);--refs;return {0,true};}
    Word open_owner(Word pid,Id c){assert(outer);return pid&&c.low==9?pid:0;}
    bool owner_exited(Word h,Word pid,Id c){return h==pid&&c.low==9&&exited;}
    bool close_owner(Word){++closed;return true;}
};
static Command command(Word op,Snapshot s,Word lane=0) {
    Command c{};c.w[0]=CommandMagic;c.w[1]=2;c.w[2]=128;c.w[3]=op;c.w[4]=1;
    c.w[5]=s.session.module.incarnation.low;c.w[6]=s.session.module.incarnation.high;
    c.w[7]=s.session.nonce.low;c.w[8]=s.session.nonce.high;c.w[9]=s.lease.low;c.w[10]=s.lease.high;
    c.w[11]=s.stopRequest.low;c.w[12]=s.stopRequest.high;c.w[13]=lane;
    c.w[14]=100+lane;c.w[15]=9;c.w[17]=AllProof;c.w[18]=7;c.w[19]=8;
    return c;
}
static Snapshot ready(Product<Platform>& p){
    ModuleToken m{};assert(p.bind_verified(0x10000000,0x200000,0x241d0,m)==Ok);
    assert(p.native_init_result(0x10000000,true)==Ok);p.load_succeeded(123,456);
    assert(p.snapshot().phase==LoadSucceeded);assert(p.safe_tick(123,456,true)==Ok);
    return p.snapshot();
}
int main(){
    {Platform x;Product<Platform> p(x);auto s=ready(p);assert(s.phase==MapReady&&x.refs==0&&zero(s.lease));
     Event e{};assert(p.peek_event(e)&&e.type==EventReady);p.acknowledge_event(e);
     StopToken t{};assert(p.request_transition(1,t)==1);assert(x.refs==0);
     assert(p.before_native_cleanup(0x10000000)==Ok);assert(p.native_module_absent(0x10000000)==Ok);
     assert(!p.peek_event(e));auto newer=ready(p);assert(!same(newer.session,s.session));}
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();assert(x.refs==1&&!zero(s.lease));
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);
     assert(same(p.snapshot().lease,s.lease)&&x.refs==1); // lost reply retry
     for(Word i=0;i<2;++i)assert(p.command(command(ClaimLaneOp,s,i),r,7,Id{8,0})==Ok);
     StopToken t{};assert(p.request_transition(3,t)==0);assert(p.before_native_cleanup(0x10000000)==NotQuiescent);
     s=p.snapshot();assert(p.command(command(ClaimLaneOp,s),r,7,Id{8,0})==AdmissionClosed);
     assert(p.command(command(RetireLaneOp,s),r,7,Id{8,0})==OwnerStillRunning);
     x.exited=true;for(Word i=0;i<2;++i)assert(p.command(command(RetireLaneOp,s,i),r,7,Id{8,0})==Ok);
     StopToken repeated{};assert(p.request_transition(3,repeated)==0&&x.refs==1);
     assert(same(repeated,t)); // native polling cannot steal supervisor release ordering
     assert(p.command(command(ReleaseOp,s),r,7,Id{8,0})==Ok);assert(x.refs==0&&x.closed==2);
     StopToken echoed{};assert(p.poll_transition(t,echoed)==1&&same(t,echoed));
     assert(p.before_native_cleanup(0x10000000)==NotQuiescent); // proof is not permission
     p.allowed(t,3);
     assert(p.before_native_cleanup(0x10000000)==Ok);assert(p.native_module_absent(0x10000000)==Ok);
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})!=Ok);}
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();
     // Ready was seen but supervisor has not admitted either lane: local proof.
     StopToken t{};assert(p.request_transition(1,t)==1);assert(x.refs==0&&p.snapshot().retiredLanes==BothLanes);
     assert(p.command(command(ClaimLaneOp,s),r,7,Id{8,0})==AdmissionClosed);}
    {Platform x;Product<Platform> p(x);ModuleToken m{};
     assert(p.bind_verified(0x10000000,0x200000,0x241d0,m)==Ok);
     assert(p.native_init_result(0x10000000,true)==Ok);p.load_succeeded(123,456);p.load_failed();
     assert(p.safe_tick(123,456,true)!=Ok&&x.refs==0);
     assert(p.before_native_cleanup(0x10000000)==Ok);assert(p.native_module_absent(0x10000000)==Ok);}
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};auto c=command(AcquireLeaseOp,s);c.w[31]=1;
     assert(p.command(c,r,7,Id{8,0})==InvalidInput&&x.refs==0);c.w[31]=0;c.w[19]=99;
     assert(p.command(c,r,7,Id{8,0})==InvalidInput&&x.refs==0);}
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();
     // lane Popen occurred but explicit PREPARE barrier is still CLOSED.
     StopToken t{};assert(p.request_transition(1,t)==1);
     assert(p.command(command(ClaimLaneOp,s),r,7,Id{8,0})==AdmissionClosed);
     assert(x.refs==0); // caller MUST NOT publish PREPARE after denied claim
     p.allowed(t,1);
     assert(p.before_native_cleanup(0x10000000)==Ok);
     assert(p.before_native_cleanup(0x10000000)==Ok); // cleanup/deinit guards idempotent
    }
    {Platform x;Product<Platform> p(x);for(int i=0;i<30;++i){ready(p);StopToken t{};
     assert(p.request_transition(1,t)==1);assert(p.before_native_cleanup(0x10000000)==Ok);
     assert(p.native_module_absent(0x10000000)==Ok);}Event e{};assert(!p.peek_event(e));}
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();
     assert(p.command(command(ClaimLaneOp,s),r,7,Id{8,0})==Ok);
     StopToken t{};assert(p.request_transition(1,t)==0);s=p.snapshot();
     auto c=command(CancelUnstartedOp,s);c.w[17]=NeverTargetProof;
     assert(p.command(c,r,7,Id{8,0})==OwnerStillRunning);x.exited=true;
     assert(p.command(c,r,7,Id{8,0})==Ok);
     assert(p.command(command(ReleaseOp,s),r,7,Id{8,0})==Ok);
     p.allowed(t,1);
     assert(p.before_native_cleanup(0x10000000)==Ok&&x.refs==0);
    }
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();
     assert(p.command(command(ClaimLaneOp,s,1),r,7,Id{8,0})==Ok);
     auto inspect=command(SnapshotOp,s,1);inspect.w[17]=1;
     assert(p.command(inspect,r,7,Id{8,0})==Ok);inspect.w[14]++;
     assert(p.command(inspect,r,7,Id{8,0})==OwnerMismatch);
     StopToken t{};assert(p.request_transition(1,t)==0);s=p.snapshot();x.exited=true;
     auto retire=command(RetireLaneOp,s,1);retire.w[17]=PreparedWithoutWorkersProof;
     assert(p.command(retire,r,7,Id{8,0})==Ok);
     assert(p.command(command(ReleaseOp,s),r,7,Id{8,0})==Ok);p.allowed(t,1);
     assert(p.before_native_cleanup(0x10000000)==Ok);
    }
    {Platform x;Product<Platform> p(x);auto s=ready(p);Response r{};
     assert(p.command(command(AcquireLeaseOp,s),r,7,Id{8,0})==Ok);s=p.snapshot();
     assert(p.command(command(BeginPreflightOp,s),r,7,Id{8,0})==Ok);
     StopToken t{};assert(p.request_transition(1,t)==0&&x.refs==1);
     assert(p.snapshot().executions[0]==1&&p.snapshot().retiredLanes==2);
     assert(p.before_native_cleanup(0x10000000)==NotQuiescent);
     assert(p.command(command(EndPreflightOp,s),r,7,Id{8,0})==Ok&&x.refs==0);
     assert(r.w[6+7]==Released);p.allowed(t,1);
     assert(p.before_native_cleanup(0x10000000)==Ok);
    }
    {Platform x;Product<Platform> p(x);ready(p);Event old{},next{};assert(p.peek_event(old));
     StopToken t{};assert(p.request_transition(1,t)==1);assert(p.before_native_cleanup(0x10000000)==Ok);
     assert(p.native_module_absent(0x10000000)==Ok);ready(p);
     p.acknowledge_event(old);assert(p.peek_event(next)&&!same(old.snapshot.session,next.snapshot.session));
    }
    std::puts("11 product coordinator integration groups passed");
}
