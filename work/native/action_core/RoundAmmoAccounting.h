#pragma once
// U13 integer accounting core. Native adapter supplies mechanism/session guards.
// Offline fixtures prove arithmetic; live transfer/clone paths still require testing.
// No external ledger: slot 0 is the current gun (including chamber), other slots
// contain their actual rounds. Call only on a validated native fill commit.
struct RoundAmmoPlan { unsigned current,reserve,target,transfer,result,discarded; };
static bool RoundAmmoRead(const unsigned* slots,unsigned count,unsigned capacity,RoundAmmoPlan& p){
 if(!slots||!count||count>256||!capacity||capacity>10000||slots[0]>capacity+1)return false;
 unsigned reserve=0;
 for(unsigned i=1;i<count;++i){if(slots[i]>capacity)return false;reserve+=slots[i];}
 p.current=slots[0];p.reserve=reserve;p.target=p.current;p.transfer=0;p.result=p.current;p.discarded=0;return true;
}
static bool RoundAmmoPrepare(unsigned mode,const unsigned* slots,unsigned count,unsigned capacity,bool retainChamber,unsigned threshold,RoundAmmoPlan& p,bool discardMagazine=false){
 if(mode!=1||!RoundAmmoRead(slots,count,capacity,p))return false;
 if(threshold>1000)threshold=3;
 unsigned chamber=retainChamber&&capacity>threshold&&p.current>0?1u:0u;
 p.target=capacity+chamber;
 if(p.current>=p.target)return false;
 // Only the accepted actual fill may request discard. Chamber is part of slot
 // zero, but is not in the discarded magazine. Admission stays read-only and
 // ordinary reloads keep every current round, irrespective of animation name.
 unsigned kept=discardMagazine?chamber:p.current;
 unsigned need=p.target-kept;p.transfer=need<p.reserve?need:p.reserve;
 if(!p.transfer)return false;
 p.discarded=p.current-kept;p.result=kept+p.transfer;return true;
}
// Atomic with respect to validation: rejected inputs do not mutate any slots.
// The native adapter enforces identity, accepted fast receipt and commit time.
// After a successful commit, total_after == total_before - p.discarded.
static bool RoundAmmoCommit(unsigned mode,unsigned* slots,unsigned& count,unsigned capacity,bool retainChamber,unsigned threshold,bool discardMagazine=false){
 RoundAmmoPlan p;if(!RoundAmmoPrepare(mode,slots,count,capacity,retainChamber,threshold,p,discardMagazine))return false;
 unsigned left=p.transfer;
 for(unsigned i=count;i>1&&left;){--i;unsigned take=slots[i]<left?slots[i]:left;slots[i]-=take;left-=take;}
 slots[0]=p.result;
 unsigned end=1;for(unsigned i=1;i<count;++i)if(slots[i])slots[end++]=slots[i];
 // Retired slots are zeroed so a future adapter cannot accidentally resurrect a
 // deleted partial magazine by restoring the former vector end pointer.
 for(unsigned i=end;i<count;++i)slots[i]=0;
 count=end;return true;
}
