#pragma once
#include "DefaultSideClock.h"
static bool DisplayPoseCanEvaluate();
static unsigned int DisplayPoseSerial();
// Private display segments only. Native receipts, input and gameplay keep
// their original DWORD clocks. Caller owns the existing thread/owner gate.
namespace PresentationTime {
struct State {DefaultSideTime::State clock;float elapsed;unsigned int serial,bound;};
static void Begin(State& s,unsigned int now,unsigned int serial=0,bool inPass=false){
 DefaultSideTime::Anchor(s.clock,now);s.elapsed=0;s.serial=serial;s.bound=inPass?1:0;
}
static void Freeze(State& s,unsigned int now){
 DefaultSideTime::Anchor(s.clock,now);s.bound=0;
}
static float Step(State& s,unsigned int now,unsigned int serial=0,bool inPass=false){
 // Only a live hierarchy scope may deduplicate. An old scope serial must
 // never freeze input/context calls made outside a hierarchy evaluation.
 if(inPass&&s.bound&&s.serial==serial)return 0;
 float delta=DefaultSideTime::Elapsed(s.clock,now,s.clock.stamp);
 s.elapsed+=delta;s.serial=serial;s.bound=inPass?1:0;return delta;
}
static float Elapsed(State& s,unsigned int now,unsigned int serial=0,bool inPass=false){
 Step(s,now,serial,inPass);return s.elapsed;
}
}
