#include <windows.h>
#include <cstdio>
int main(int argc,char**argv){SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);FILETIME a,b,c,d;GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d);printf("%lu %llu\n",GetCurrentProcessId(),((unsigned long long)a.dwHighDateTime<<32)|a.dwLowDateTime);fflush(stdout);Sleep(1500);if(argc>1){volatile int* p=(int*)0x1234;*p=42;}Sleep(12000);return 0;}

