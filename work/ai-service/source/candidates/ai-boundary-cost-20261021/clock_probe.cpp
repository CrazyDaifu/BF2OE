#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <intrin.h>
#include <cstdint>
#include <iostream>
#include <iomanip>
struct Stamp { uint64_t tsc; uint32_t aux; int64_t qpc; };
static Stamp sample() {
 unsigned aux=0;
 _mm_lfence();
 const uint64_t t=__rdtscp(&aux);
 _mm_lfence();
 LARGE_INTEGER q; QueryPerformanceCounter(&q);
 return {t,aux,q.QuadPart};
}
int main() {
 int cpu[4]={}; __cpuid(cpu,static_cast<int>(0x80000000u));
 const unsigned highest=static_cast<unsigned>(cpu[0]);
 bool rdtscp=false,invariant=false;
 if(highest>=0x80000001u){__cpuid(cpu,static_cast<int>(0x80000001u));rdtscp=(static_cast<unsigned>(cpu[3])&(1u<<27))!=0;}
 if(highest>=0x80000007u){__cpuid(cpu,static_cast<int>(0x80000007u));invariant=(static_cast<unsigned>(cpu[3])&(1u<<8))!=0;}
 __cpuid(cpu,1);const bool sse2=(static_cast<unsigned>(cpu[3])&(1u<<26))!=0;
 std::cout<<std::setprecision(15);
 if(!rdtscp||!sse2){std::cout<<"{\"supported\":false,\"rdtscp\":"<<(rdtscp?"true":"false")<<",\"sse2\":"<<(sse2?"true":"false")<<",\"invariant_tsc\":"<<(invariant?"true":"false")<<"}\n";return 0;}
 LARGE_INTEGER frequency;if(!QueryPerformanceFrequency(&frequency)||frequency.QuadPart<=0)return 2;
 std::cout<<"{\"supported\":true,\"rdtscp\":true,\"sse2\":true,\"invariant_tsc\":"<<(invariant?"true":"false")<<",\"qpc_frequency\":"<<frequency.QuadPart<<",\"calibrations\":[";
 for(unsigned n=0;n<2;++n){
  const Stamp a=sample();
  LARGE_INTEGER q; do {Sleep(1);QueryPerformanceCounter(&q);}while(static_cast<double>(q.QuadPart-a.qpc)/static_cast<double>(frequency.QuadPart)<0.150);
  const Stamp b=sample();
  const double seconds=static_cast<double>(b.qpc-a.qpc)/static_cast<double>(frequency.QuadPart);
  const double hz=static_cast<double>(b.tsc-a.tsc)/seconds;
  if(n)std::cout<<",";
  std::cout<<"{\"tsc_hz\":"<<hz<<",\"qpc_ticks\":"<<(b.qpc-a.qpc)<<",\"elapsed_seconds\":"<<seconds<<",\"tsc_start\":"<<a.tsc<<",\"tsc_end\":"<<b.tsc<<",\"tsc_aux_start\":"<<a.aux<<",\"tsc_aux_end\":"<<b.aux<<"}";
 }
 std::cout<<"]}\n";return 0;
}
