#include <windows.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include "live_binding_core.hpp"
#include "live_binding.generated.hpp"
#include "live_binding_windows.hpp"

struct TempFile {
    HANDLE handle=INVALID_HANDLE_VALUE;
    wchar_t path[MAX_PATH]{};
    ~TempFile() {
        if(handle!=INVALID_HANDLE_VALUE) CloseHandle(handle);
        if(path[0]) DeleteFileW(path);
    }
};

static bool rewind_file(HANDLE file) {
    LARGE_INTEGER zero{};
    return SetFilePointerEx(file,zero,nullptr,FILE_BEGIN)!=0;
}

int wmain() {
    wchar_t directory[MAX_PATH]{};
    const DWORD directoryBytes=GetTempPathW(MAX_PATH,directory);
    if(!directoryBytes||directoryBytes>=MAX_PATH) {
        std::cerr<<"FAIL GetTempPathW\n";
        return 1;
    }
    TempFile temp;
    if(!GetTempFileNameW(directory,L"b2h",0,temp.path)) {
        std::cerr<<"FAIL GetTempFileNameW\n";
        return 1;
    }
    temp.handle=CreateFileW(temp.path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,
        nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_TEMPORARY,nullptr);
    if(temp.handle==INVALID_HANDLE_VALUE) {
        std::cerr<<"FAIL CreateFileW\n";
        return 1;
    }
    const unsigned char input[]={'a','b','c'};
    DWORD written=0;
    if(!WriteFile(temp.handle,input,sizeof(input),&written,nullptr)||written!=static_cast<DWORD>(sizeof(input))||
       !FlushFileBuffers(temp.handle)) {
        std::cerr<<"FAIL WriteFile\n";
        return 1;
    }
    const std::string expected="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    try {
        for(int i=0;i<128;++i) {
            if(!rewind_file(temp.handle)) throw std::runtime_error("SetFilePointerEx before hash");
            if(bf2oe_live::fileSha256(temp.handle,static_cast<uint64_t>(sizeof(input)))!=expected)
                throw std::runtime_error("repeated SHA-256 mismatch");
            if(!rewind_file(temp.handle)) throw std::runtime_error("SetFilePointerEx before injected exception");
            bool injected=false;
            try {
                bf2oe_live::detail::fileSha256WithAfterCreate(temp.handle,static_cast<uint64_t>(sizeof(input)),[]() {
                    throw std::runtime_error("injected after BCryptCreateHash");
                });
            } catch(const std::runtime_error& error) {
                injected=std::string(error.what())=="injected after BCryptCreateHash";
            }
            if(!injected) throw std::runtime_error("injected exception path was not observed");
        }
    } catch(const std::exception& error) {
        std::cerr<<"FAIL "<<error.what()<<"\n";
        return 1;
    }
    std::cout<<"PASS 128 repeated file hashes and 128 post-BCryptCreateHash exceptions\n";
    return 0;
}