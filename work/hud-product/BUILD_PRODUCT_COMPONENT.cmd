@echo off
setlocal
cd /d "%~dp0component"
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x86" exit /b 2
if not exist build mkdir build
if not exist src\product_binding.generated.hpp exit /b 2
ml /nologo /c /coff /Fobuild\live_stubs.obj abi\live_stubs.asm
if errorlevel 1 exit /b 1
cl /nologo /c /std:c++17 /MT /O2 /W4 /EHsc /GS /volatile:ms /DHUD_PRODUCT_BINDING_HEADER=\"product_binding.generated.hpp\" /Fobuild\diagnostic_dll.obj src\diagnostic_dll.cpp
if errorlevel 1 exit /b 1
cl /nologo /c /std:c++17 /MT /O2 /Oi /W4 /EHsc /GS- /Fobuild\transaction.obj src\transaction.cpp
if errorlevel 1 exit /b 1
link /nologo /dll /machine:x86 /NOIMPLIB /out:build\HudCorrective.dll /def:src\exports_product.def build\diagnostic_dll.obj build\transaction.obj build\live_stubs.obj kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1
if not defined HUD_PRODUCT_PYTHON exit /b 2
"%HUD_PRODUCT_PYTHON%" ..\write_dll_identity.py
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /GS /DHUD_PRODUCT_BINDING_HEADER=\"product_binding.generated.hpp\" /DHUD_PRODUCT_DLL_IDENTITY_HEADER=\"product_dll_identity.generated.hpp\" /Febuild\HudCorrectiveLoader.exe /Fobuild\ src\loader.cpp src\loader_transaction.cpp /link /machine:x86 kernel32.lib bcrypt.lib
exit /b %errorlevel%
