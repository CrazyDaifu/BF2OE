#pragma once
extern "C" __attribute__((noreturn)) void __fastfail(unsigned);
#include <stdint.h>
extern "C" int32_t _InterlockedCompareExchange(volatile int32_t*,int32_t,int32_t);
extern "C" int32_t _InterlockedExchange(volatile int32_t*,int32_t);
