#pragma once

namespace OwnedZipOpen {
inline unsigned char pathByte(unsigned char c){
    if(c=='/')return '\\';
    return c>='A'&&c<='Z'?static_cast<unsigned char>(c+('a'-'A')):c;
}

inline bool equal(const char* a,const char* b){
    for(;pathByte(*a)==pathByte(*b);++a,++b)if(!*a)return true;
    return false;
}

inline const char* archiveName(const char* path){
    // ASCII paths already work through the original minizip callback.
    const char* name=path;
    bool unicode=false;
    for(;*path;++path){
        if(pathByte(*path)=='\\')name=path+1;
        if(static_cast<unsigned char>(*path)>=128)unicode=true;
    }
    if(!unicode)return nullptr;
    if(equal(name,"BF2OE.resources.zip"))return "BF2OE.resources.zip";
    if(equal(name,"BF2OE.CustomKit.Experimental.zip"))return "BF2OE.CustomKit.Experimental.zip";
    if(equal(name,"BF2OEMenu.zip"))return "BF2OEMenu.zip";
    if(equal(name,"Smoke.zip"))return "Smoke.zip";
    return nullptr;
}
}

extern "C" __declspec(naked) void ZipOpenOriginal(){__asm{
    push ebp
    mov ebp,esp
    push ebx
    mov ebx,[ebp+8]
    push 0747A57h
    ret
}}

extern "C" __declspec(dllexport) void* __fastcall OpenOwnedZip(void* opaque,const char* filename,unsigned mode){
    using Original=void* (__fastcall*)(void*,const char*,unsigned);
    const char* name=filename&&mode==5?OwnedZipOpen::archiveName(filename):nullptr;
    if(name){
        OwnedResourcePath::Wide path[OwnedResourcePath::WideCapacity];
        char utf8[OwnedResourcePath::Utf8Capacity];
        if(OwnedResourcePath::gameFile(path,"BF2OE\\resources\\",name)&&
           OwnedResourcePath::utf8(path,utf8)&&OwnedZipOpen::equal(filename,utf8)){
            // Keep the returned FILE in the same CRT that minizip uses for reads and close.
            using Module=void* (__stdcall*)(const char*);
            using Proc=void* (__stdcall*)(void*,const char*);
            using Open=void* (__cdecl*)(const OwnedResourcePath::Wide*,const wchar_t*);
            void* crt=(*(Module*)0x87f148)("MSVCR71.dll");
            auto open=crt?(Open)(*(Proc*)0x87f14c)(crt,"_wfopen"):nullptr;
            return open?open(path,L"rbS"):nullptr;
        }
    }
    return ((Original)ZipOpenOriginal)(opaque,filename,mode);
}
