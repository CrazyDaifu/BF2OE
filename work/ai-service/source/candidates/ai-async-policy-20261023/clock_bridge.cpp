#include <windows.h>
#include <intrin.h>
#include <cstdint>
extern "C" __declspec(dllexport) int sample_tsc(uint64_t* value,uint32_t* aux) {
    int regs[4]{}; __cpuid(regs,static_cast<int>(0x80000000u));
    if(static_cast<uint32_t>(regs[0])<0x80000007u) return 0;
    __cpuid(regs,static_cast<int>(0x80000001u)); if(!(regs[3]&(1<<27)))return 0;
    __cpuid(regs,static_cast<int>(0x80000007u)); if(!(regs[3]&(1<<8)))return 0;
    _mm_lfence(); unsigned a=0;*value=__rdtscp(&a);_mm_lfence();*aux=a;return 1;
}
