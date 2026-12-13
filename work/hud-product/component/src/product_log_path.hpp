#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <string>

namespace hud_product_log_path {
inline bool separator(wchar_t value) { return value==L'\\' || value==L'/'; }
inline bool component_is(const std::wstring& path,size_t start,size_t count,const wchar_t* expected) {
    size_t i=0;
    while(i<count && expected[i]) {
        wchar_t a=path[start+i],b=expected[i];
        if(a>=L'A'&&a<=L'Z')a=static_cast<wchar_t>(a+(L'a'-L'A'));
        if(b>=L'A'&&b<=L'Z')b=static_cast<wchar_t>(b+(L'a'-L'A'));
        if(a!=b)return false;
        ++i;
    }
    return i==count && expected[i]==0;
}
inline bool product_paths(const wchar_t* modulePath,std::wstring& directory,std::wstring& logFile) {
    directory.clear();logFile.clear();
    if(!modulePath||!*modulePath)return false;
    std::wstring path(modulePath);
    const size_t fileSeparator=path.find_last_of(L"\\/");
    if(fileSeparator==std::wstring::npos||fileSeparator==0||fileSeparator+1>=path.size())return false;
    directory=path.substr(0,fileSeparator);
    const wchar_t* expected[]={L"hud",L"bin"};
    for(const wchar_t* component:expected) {
        if(directory.empty()||separator(directory.back()))return false;
        const size_t end=directory.size();
        const size_t before=directory.find_last_of(L"\\/");
        if(before==std::wstring::npos||before+1>=end||!component_is(directory,before+1,end-before-1,component))return false;
        directory.resize(before);
    }
    if(directory.empty()||separator(directory.back()))return false;
    const size_t before=directory.find_last_of(L"\\/");
    if(before==std::wstring::npos||before+1>=directory.size()||!component_is(directory,before+1,directory.size()-before-1,L"BF2OE"))return false;
    directory+=L"\\logs";
    logFile=directory+L"\\BF2OE.HudProduct.log";
    return true;
}
inline bool ensure_directory(const std::wstring& path,DWORD& error) {
    if(CreateDirectoryW(path.c_str(),nullptr)){error=ERROR_SUCCESS;return true;}
    error=GetLastError();
    if(error!=ERROR_ALREADY_EXISTS)return false;
    const DWORD attributes=GetFileAttributesW(path.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES){error=GetLastError();return false;}
    if(!(attributes&FILE_ATTRIBUTE_DIRECTORY)){error=ERROR_DIRECTORY;return false;}
    error=ERROR_SUCCESS;return true;
}
}
