#pragma once
namespace hudtx {
// Terminal cleanup is distinct from a completed patch operation. Each successful
// stage is consumed exactly once; retry never removes an already-resumed increment.
struct CleanupState { bool cancelPending=false,ackPending=false,finished=false; };
template<class Backend> bool AdvanceCleanup(CleanupState& s,Backend& b) {
 if(s.finished)return true;
 if(b.processExited()){b.releaseExited();s.cancelPending=s.ackPending=false;s.finished=true;return true;}
 if(s.cancelPending&&b.cancel())s.cancelPending=false;
 const bool resumed=b.resumeOwned();
 if(!resumed||s.cancelPending)return false;
 if(s.ackPending){if(!b.ack())return false;s.ackPending=false;}
 s.finished=true;return true;
}
}
