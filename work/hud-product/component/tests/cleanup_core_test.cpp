#include "../src/cleanup_core.hpp"
#include <cassert>
#include <iostream>
struct Mock {
 bool dead=false;unsigned owned=2, resumes=0,acks=0,cancels=0,closed=0;
 unsigned resumeFailures=0,ackFailures=0,cancelFailures=0;
 bool processExited(){return dead;}
 void releaseExited(){closed+=owned;owned=0;}
 bool cancel(){++cancels;if(cancelFailures){--cancelFailures;return false;}return true;}
 bool resumeOwned(){if(resumeFailures){--resumeFailures;return false;}resumes+=owned;owned=0;return true;}
 bool ack(){++acks;if(ackFailures){--ackFailures;return false;}return true;}
};
int main(){
 {hudtx::CleanupState s; s.ackPending=true;Mock m;m.resumeFailures=2;
 assert(!hudtx::AdvanceCleanup(s,m));assert(m.owned==2&&!s.finished&&m.acks==0);
 assert(!hudtx::AdvanceCleanup(s,m));assert(m.owned==2&&!s.finished);
 assert(hudtx::AdvanceCleanup(s,m));assert(m.resumes==2&&m.acks==1);
 assert(hudtx::AdvanceCleanup(s,m));assert(m.resumes==2&&m.acks==1);}
 {hudtx::CleanupState s; s.ackPending=true;Mock m;m.ackFailures=2;
 assert(!hudtx::AdvanceCleanup(s,m));assert(!m.owned&&s.ackPending&&!s.finished);
 assert(!hudtx::AdvanceCleanup(s,m));assert(!m.owned&&m.resumes==2);
 assert(hudtx::AdvanceCleanup(s,m));assert(m.acks==3&&m.resumes==2);}
 {hudtx::CleanupState s; s.cancelPending=s.ackPending=true;Mock m;m.cancelFailures=1;m.resumeFailures=1;
 assert(!hudtx::AdvanceCleanup(s,m));assert(s.cancelPending&&m.owned==2&&m.acks==0);
 assert(hudtx::AdvanceCleanup(s,m));assert(m.cancels==2&&m.resumes==2&&m.acks==1);}
 {hudtx::CleanupState s; s.ackPending=true;Mock m;m.resumeFailures=9;
 assert(!hudtx::AdvanceCleanup(s,m));m.dead=true;
 assert(hudtx::AdvanceCleanup(s,m));assert(m.closed==2&&!m.owned&&m.resumes==0&&m.acks==0);}
 std::cout<<"cleanup core: resume retry, zero-thread ACK retry, abort retry, process-exit and idempotence passed\n";
}
