// Owned bounded-storage check of the production observation header.
#include <cassert>
#include <array>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <sstream>
#ifdef WORKER_EXECUTION_TEST_NO_WINDOWS
// Test only the header's unsupported-platform observation branch; this does
// not claim the Windows worker/clock executables can run on another platform.
#undef _WIN32
#endif
#include "../source/candidates/ai-worker-transport-20261024/worker_execution_observation.hpp"
int main(){
 worker_execution::Observation o(2);
 // Equal logical numbers in different groups must remain distinct.
 for(unsigned n=0;n<64;++n)o.record(0,static_cast<uint16_t>(n),3);
 o.record(0,0,3);o.record(0,64,3);o.record(0,65,3);o.record(0,0,255);
 const auto&t=o.thread(0);assert(t.used==64&&t.samples==68&&t.overflow==3);
 assert(t.processors[0].group==0&&t.processors[0].samples==2);
 assert(t.processors[63].group==63&&t.processors[63].samples==1);
 assert(o.thread(1).samples==0);
 std::ostringstream out;o.emit(out,"local",7,0);
 assert(out.str().size()<32768&&out.str().find("BF2OE_WORKER_EXEC_V1 ")==0);
 // Unsupported extra slot cannot write past the fixed storage.
 o.record(4,0,0);assert(t.samples==68);
#ifndef _WIN32
 worker_execution::Observation unavailable(1);unavailable.job(0,true);unavailable.job(0,false);
 const auto&u=unavailable.thread(0);assert(u.jobs==2&&u.active_batches==1&&u.samples==0&&u.unavailable==1);
 std::ostringstream missing;unavailable.emit(missing,"local",7,1);
 assert(missing.str().find("\"processorApiAvailable\":false")!=std::string::npos);
#endif
}
