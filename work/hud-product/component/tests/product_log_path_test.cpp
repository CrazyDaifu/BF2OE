#include <windows.h>
#include <string>
#include <cassert>
#include <cstdio>
#include "../src/product_log_path.hpp"

int wmain(int argc,wchar_t** argv) {
    assert(argc==2);
    const std::wstring root=argv[1];
    const std::wstring loader=root+L"\\BF2OE\\bin\\hud\\HudCorrectiveLoader.exe";
    const std::wstring expectedDirectory=root+L"\\BF2OE\\logs";
    const std::wstring expectedLog=expectedDirectory+L"\\BF2OE.HudProduct.log";
    std::wstring logDirectory,logFile;
    assert(hud_product_log_path::product_paths(loader.c_str(),logDirectory,logFile));
    assert(logDirectory==expectedDirectory);
    assert(logFile==expectedLog);
    assert(GetFileAttributesW(expectedDirectory.c_str())==INVALID_FILE_ATTRIBUTES);
    const std::wstring wrongDirectory=root+L"\\logs";
    assert(GetFileAttributesW(wrongDirectory.c_str())==INVALID_FILE_ATTRIBUTES);
    DWORD error=ERROR_SUCCESS;
    assert(hud_product_log_path::ensure_directory(logDirectory,error));
    assert(error==ERROR_SUCCESS);
    const DWORD attributes=GetFileAttributesW(expectedDirectory.c_str());
    assert(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY));
    assert(GetFileAttributesW(wrongDirectory.c_str())==INVALID_FILE_ATTRIBUTES);
    assert(hud_product_log_path::ensure_directory(logDirectory,error)&&error==ERROR_SUCCESS);
    assert(!hud_product_log_path::product_paths((root+L"\\hud\\HudCorrectiveLoader.exe").c_str(),logDirectory,logFile));
    std::puts("PASS actual Hud loader depth, Unicode/space path, missing BF2OE\\logs creation, root\\logs untouched.");
    return 0;
}
