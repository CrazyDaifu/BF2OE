#include "../src/math/finite_float.hpp"
#include "../src/math/group_edge_anchor.hpp"
#include "../src/math/layout_plan.hpp"
#include "../src/math/position_contract.hpp"
#include <cassert>
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <algorithm>
#include <vector>

// The old MSVC/UCRT classification is deliberately kept out of line: the
// candidate must match the actual float classifier, not a folded bit oracle.
__declspec(noinline) static bool legacyFinite(float value)noexcept {return std::isfinite(value);}
__declspec(noinline) static bool candidateFinite(float value)noexcept {return hudmath::finiteFloat(value);}
static uint64_t cases=0;
static bool legacySnanInvalidObserved=false;
static float fromBits(uint32_t bits)noexcept {float value;std::memcpy(&value,&bits,4);return value;}
static void check(uint32_t bits,bool expected){
 const float value=fromBits(bits);const bool old=legacyFinite(value),next=hudmath::finiteFloat(value);
 if(old!=expected||next!=old){std::fprintf(stderr,"finite mismatch bits=%08x old=%u new=%u expected=%u\n",bits,unsigned(old),unsigned(next),unsigned(expected));std::abort();}
 ++cases;
}
static void allNonfiniteAndSubnormal(){
 // Every Infinity, qNaN and sNaN payload, for both signs, plus every signed
 // subnormal and both zero encodings. Nothing is constructed by FP arithmetic.
 for(uint32_t sign:{0u,0x80000000u})for(uint32_t payload=0;payload<=0x007fffffu;++payload){
  check(sign|0x7f800000u|payload,false);check(sign|payload,true);
 }
}
static void normalEdgesAndRandom(){
 const uint32_t mantissas[]={0u,1u,0x003fffffu,0x00400000u,0x007ffffeu,0x007fffffu};
 for(uint32_t sign:{0u,0x80000000u})for(uint32_t exponent=1;exponent<255;++exponent)
  for(uint32_t mantissa:mantissas)check(sign|(exponent<<23)|mantissa,true);
 uint32_t state=0x12345678;
 for(unsigned i=0;i<1048576;++i){state=state*1664525u+1013904223u;check(state,(state&0x7f800000u)!=0x7f800000u);}
}
static void floatingEnvironment(){
 const uint32_t patterns[]={0u,0x80000000u,1u,0x807fffffu,0x00800000u,0xff7fffffu,
  0x7f800000u,0xff800000u,0x7fc00000u,0xffc00001u,0x7f800001u,0xffbfffffu};
 for(uint32_t bits:patterns)for(bool seeded:{false,true})for(bool old:{false,true}){
  float value;std::memcpy(&value,&bits,4);assert(std::feclearexcept(FE_ALL_EXCEPT)==0);
  if(seeded)assert(std::feraiseexcept(FE_INVALID|FE_DIVBYZERO)==0);
  const int before=std::fetestexcept(FE_ALL_EXCEPT);
  const bool finite=old?legacyFinite(value):candidateFinite(value);
  const int after=std::fetestexcept(FE_ALL_EXCEPT);uint32_t observed=0;std::memcpy(&observed,&value,4);
  assert(finite==((bits&0x7f800000u)!=0x7f800000u));
  const bool signaling=(bits&0x7f800000u)==0x7f800000u&&(bits&0x007fffffu)&&!(bits&0x00400000u);
  // This MSVC x86 legacy wrapper loads through x87 before CRT classification,
  // setting INVALID for sNaN. The bit-only candidate leaves status unchanged.
  // Rejection and the caller's original representation remain identical.
  if(old&&signaling&&!(before&FE_INVALID)&&(after&FE_INVALID))legacySnanInvalidObserved=true;
  // Optimized x86 legacy calls can set INVALID; unoptimized pointer-based
  // classification need not. No other status change is allowed. The candidate
  // must always leave every observed flag unchanged, including for sNaN.
  const bool statusMatches=old&&signaling?(after==before||after==(before|FE_INVALID)):after==before;
  if(!statusMatches||observed!=bits){std::fprintf(stderr,"FP state mismatch bits=%08x old=%u seeded=%u before=%x after=%x observed=%08x\n",
   bits,unsigned(old),unsigned(seeded),before,after,observed);std::exit(1);}
 }
 assert(std::feclearexcept(FE_ALL_EXCEPT)==0);
}
static void integrationRejection(){
 const uint32_t bad[]={0x7f800000u,0xff800000u,0x7fc00000u,0xffc00001u,0x7f800001u,0xff800001u};
 for(uint32_t bits:bad){const float value=fromBits(bits);
  hudanchor::Group group;group.add(value,0);assert(group.fault&&!group.vertices);
  hudmath::Matrix m=hudmath::identity();m[1][2]=value;assert(!hudmath::finite(m));assert(!hudmath::close(value,0));
  float parent[5]={value,-300,800,600,1};assert(!hudlayoutplan::Placement::resolve(parent,1,hudlayoutplan::Viewport::make(1600,900)).valid);
 }
 assert(hudmath::finite(hudmath::identity()));assert(hudmath::close(fromBits(0x80000000u),0));
 // Finite inputs may overflow when composed. Preserve the result gate too.
 volatile float largest=std::numeric_limits<float>::max();
 float parent[5]={largest,-300,800,600,1};hudlayoutplan::Viewport viewport;
 viewport.valid=true;viewport.edge=largest;
 assert(!hudlayoutplan::Placement::resolve(parent,1,viewport).valid);
}
static void benchmark(){
 uint32_t words[1024];uint32_t state=1;for(auto& bits:words){state=state*1664525u+1013904223u;bits=state;}
 volatile uint64_t sink=0;std::vector<double> oldTimes,newTimes;
 for(unsigned round=0;round<10;++round)for(unsigned order=0;order<2;++order){const bool old=order==(round&1);
  const auto start=std::chrono::steady_clock::now();
  for(unsigned repeat=0;repeat<10000;++repeat)for(uint32_t bits:words){const float v=fromBits(bits);sink=sink+(old?legacyFinite(v):candidateFinite(v));}
  const double ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/(10000.0*1024);
  (old?oldTimes:newTimes).push_back(ns);
 }
 std::sort(oldTimes.begin(),oldTimes.end());std::sort(newTimes.begin(),newTimes.end());
 std::printf("FIXTURE float predicate plus equal out-of-line call: old %.3f ns/new %.3f ns; ratio %.3f; sink=%llu; no game/FPS measurement\n",
  oldTimes[5],newTimes[5],newTimes[5]/oldTimes[5],static_cast<unsigned long long>(sink));
}
int main(int argc,char**){
 const auto start=std::chrono::steady_clock::now();allNonfiniteAndSubnormal();normalEdgesAndRandom();floatingEnvironment();integrationRejection();
 std::printf("PASS float finite: %llu patterns; all signed nonfinite/subnormal/zero, normal exponent edges, seeded random; qNaN/sNaN input bits unchanged; legacy_snan_new_invalid=%u, candidate preserves flags; finite sum overflow rejected; %.3f seconds\n",
  static_cast<unsigned long long>(cases),unsigned(legacySnanInvalidObserved),std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count());
 if(argc>1)benchmark();
}
