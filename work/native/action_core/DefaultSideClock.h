#pragma once
// SIDE presentation only. Gameplay, native records and slide leases keep their
// original clocks. Existing B420 QPF/QPC imports; no CRT or new imports.
namespace DefaultSideTime {
struct State {long long counter;unsigned int stamp,mode;}; // 0 unbound, 1 QPC, 2 fallback
static long long frequency=0;
static bool Counter(long long& value){
 typedef int (__stdcall* Query)(long long*);
 if(!frequency){long long f=0;if(!(*engine<Query*>(0x87f120))(&f)||f<=0)return false;frequency=f;}
 return (*engine<Query*>(0x87f124))(&value)!=0&&value>=0;
}
static void Anchor(State& s,unsigned int now){
 long long q=0;s.mode=Counter(q)?1:2;s.counter=q;s.stamp=now;
}
// Signed-32 -> double only: do not introduce MSVC x86 __ltod3/__ultod3
// (or a 64-bit division helper) into the /NODEFAULTLIB payload.
static double PositiveCounter(long long value){
 union Words {long long whole;unsigned int word[2];} v;v.whole=value;
 return (double)(int)(v.word[0]&0x7fffffffu)+(v.word[0]&0x80000000u?2147483648.0:0.0)+(double)(int)v.word[1]*4294967296.0;
}
static float Elapsed(State& s,unsigned int now,unsigned int priorStamp){
 long long q=0;bool valid=Counter(q);float elapsed=0;
 // A copied/frozen motion stamp is a new anchor, never permission to catch up.
 if(s.mode&&s.stamp==priorStamp){
  if(valid&&s.mode==1&&q>=s.counter)elapsed=(float)((PositiveCounter(q-s.counter)*1000.0)/PositiveCounter(frequency));
  else if(!valid&&s.mode==2)elapsed=(float)(now-priorStamp);
 }
 s.counter=q;s.mode=valid?1:2;s.stamp=now;
 // Failure/recovery changes modes with zero delta; long suspends/backwards
 // counters also re-anchor, exactly as the old policy discarded >1s gaps.
 return elapsed>=0&&elapsed<=1000?elapsed:0;
}
}
