#pragma once
#include <d3d9.h>
#include <cstring>
#include <cwchar>

namespace bf2oe_auxiliary {
enum class Route { Passthrough, UnwrappedProxy, SystemDevice };

using SystemDirectory = UINT (WINAPI*)(LPWSTR, UINT);

inline bool in_system_directory(const wchar_t* path,SystemDirectory getDirectory) {
    wchar_t expected[MAX_PATH];
    const UINT length=getDirectory(expected,_countof(expected));
    static constexpr wchar_t suffix[]=L"\\d3d9.dll";
    if(!length||length>_countof(expected)-_countof(suffix))return false;
    std::memcpy(expected+length,suffix,sizeof(suffix));
    return CompareStringOrdinal(path,-1,expected,-1,TRUE)==CSTR_EQUAL;
}

inline HMODULE module_for_address(const void* address) {
    HMODULE owner=nullptr;
    if(!address||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(address),&owner))return nullptr;
    return owner;
}

inline bool is_system_device(IDirect3DDevice9* device) {
    // The Windows runtime can allocate the COM dispatch table on the heap.
    // Identify the image implementing the interface, rather than the table's location.
    const void* const* table=nullptr;
    std::memcpy(&table,device,sizeof(table));
    if(!table)return false;
    const HMODULE owner=module_for_address(table[0]); // IUnknown::QueryInterface
    if(!owner)return false;
    wchar_t path[MAX_PATH];
    const DWORD length=GetModuleFileNameW(owner,path,_countof(path));
    if(!length||length>=_countof(path))return false;
    const wchar_t* actual=std::wcsncmp(path,L"\\\\?\\",4)==0?path+4:path;
    // A 32-bit BF2 process can get a SysWOW64 module path on 64-bit Windows.
    if(!in_system_directory(actual,&GetSystemDirectoryW)&&
       !in_system_directory(actual,&GetSystemWow64DirectoryW))return false;
    // IDirect3DDevice9 has 119 ABI slots, from QueryInterface to CreateQuery.
    // Verify dispatch stays within that image, including the replay methods.
    for(unsigned slot=1;slot<119;++slot){
        if(module_for_address(table[slot])!=owner)return false;
    }
    return true;
}

// ReShade v6.8.0 source/com_utils.hpp IID_UnwrappedObject, implemented by
// source/d3d9/d3d9_device.cpp QueryInterface as AddRef(_orig). Ordinary D3D9
// IIDs intentionally return the proxy. Unknown devices stay on passthrough.
inline const GUID UnwrappedObject={0x7f2c9a11,0x3b4e,0x4d6a,{0x81,0x2f,0x5e,0x9c,0xd3,0x7a,0x1b,0x42}};
inline IDirect3DDevice9* acquire(IDirect3DDevice9* proxy,Route& route) {
    route=Route::Passthrough;
    if(is_system_device(proxy)){route=Route::SystemDevice;proxy->AddRef();return proxy;}
    IUnknown* object=nullptr;
    if(SUCCEEDED(proxy->QueryInterface(UnwrappedObject,reinterpret_cast<void**>(&object)))&&object){
        IDirect3DDevice9* native=nullptr;
        const HRESULT hr=object->QueryInterface(__uuidof(IDirect3DDevice9),reinterpret_cast<void**>(&native));
        object->Release();
        if(SUCCEEDED(hr)&&native){if(native!=proxy){route=Route::UnwrappedProxy;return native;}native->Release();}
    }
    proxy->AddRef();return proxy;
}
}
