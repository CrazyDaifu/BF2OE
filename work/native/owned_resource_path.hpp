#pragma once

// Managed files are relative to BF2.exe, even when a mod starts in another directory.
// Win32 consumes UTF-16. The B420 file manager consumes UTF-8.
namespace OwnedResourcePath {
using Wide = unsigned short;
constexpr unsigned WideCapacity = 512;
constexpr unsigned Utf8Capacity = 3 * WideCapacity;

inline bool append(Wide (&path)[WideCapacity],unsigned& length,const char* suffix){
    while(*suffix){
        if(length==WideCapacity-1)return false;
        path[length++]=static_cast<unsigned char>(*suffix++);
    }
    path[length]=0;
    return true;
}

inline bool gameFile(Wide (&path)[WideCapacity],const char* relative,const char* name=""){
    using Module=void* (__stdcall*)(const char*);
    using Proc=void* (__stdcall*)(void*,const char*);
    using ModulePath=unsigned (__stdcall*)(void*,Wide*,unsigned);
    void* kernel=(*(Module*)0x87f148)("kernel32.dll");
    if(!kernel)return false;
    auto modulePath=(ModulePath)(*(Proc*)0x87f14c)(kernel,"GetModuleFileNameW");
    if(!modulePath)return false;
    unsigned n=modulePath(nullptr,path,WideCapacity);
    if(!n||n>=WideCapacity)return false;
    while(n&&path[n-1]!='\\'&&path[n-1]!='/')--n;
    return n&&append(path,n,relative)&&append(path,n,name);
}

inline bool utf8(const Wide* path,char (&out)[Utf8Capacity]){
    using Convert=int (__stdcall*)(unsigned,unsigned,const Wide*,int,char*,int,const char*,int*);
    return (*(Convert*)0x87f18c)(65001,0x80,path,-1,out,Utf8Capacity,nullptr,nullptr)>0;
}

inline void* openRead(const Wide* path){
    using Open=void* (__stdcall*)(const Wide*,unsigned,unsigned,void*,unsigned,unsigned,void*);
    void* file=(*(Open*)0x87f110)(path,0x80000000,1,nullptr,3,0x80,nullptr);
    return file==(void*)-1?nullptr:file;
}
}
