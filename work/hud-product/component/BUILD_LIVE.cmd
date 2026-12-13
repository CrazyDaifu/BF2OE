@echo off
setlocal
cd /d "%~dp0"
rem COMPILE ONLY. Never launch loader, DLL, game, modifier or product build.
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x86" (
 echo ERROR: Run in an x86 MSVC Native Tools prompt.
 exit /b 2
)
if not exist build mkdir build
ml /nologo /c /coff /Fobuild\live_stubs.obj abi\live_stubs.asm
if errorlevel 1 exit /b 1
cl /nologo /c /std:c++17 /MT /O2 /W4 /EHsc /GS /Fobuild\diagnostic_dll.obj src\diagnostic_dll.cpp
if errorlevel 1 exit /b 1
rem Frozen worker is isolated. Disassembly call audit remains mandatory before live use.
cl /nologo /c /std:c++17 /MT /O2 /Oi /W4 /EHsc /GS- /Fobuild\transaction.obj src\transaction.cpp
if errorlevel 1 exit /b 1
rem Explicit LoadLibrary/GetProcAddress consumers need no import archive.
rem Do not touch an old hud_protected_corrective.lib; no target links against it.
link /nologo /dll /machine:x86 /out:build\hud_protected_corrective.dll /NOIMPLIB /pdb:build\hud_protected_corrective.pdb /def:src\exports.def build\diagnostic_dll.obj build\transaction.obj build\live_stubs.obj kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /GS /Febuild\hud_protected_corrective_loader.exe /Fobuild\ src\loader.cpp src\loader_transaction.cpp /link /machine:x86 kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1
rem Isolated native ABI probe: compilation only, NEVER run here.
ml /nologo /c /coff /Fobuild\native_probe_asm.obj abi\native_probe.asm
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\native_abi_probe.exe /Fobuild\ abi\native_probe.cpp build\native_probe_asm.obj build\live_stubs.obj /link /machine:x86 kernel32.lib
if errorlevel 1 exit /b 1
dumpbin /disasm build\live_stubs.obj > build\live_stubs.disasm.txt
if errorlevel 1 exit /b 1
dumpbin /disasm build\transaction.obj > build\transaction.disasm.txt
if errorlevel 1 exit /b 1
dumpbin /imports build\hud_protected_corrective.dll > build\dll.imports.txt
if errorlevel 1 exit /b 1
rem Compile portable production-core fixtures; do not execute them here.
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\batch_core_test.exe /Fobuild\ tests\batch_core_test.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\transaction_core_test.exe /Fobuild\ tests\transaction_core_test.cpp
if errorlevel 1 exit /b 1

rem Portable production observation helper: compile only.
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\batch_observation_test.exe /Fobuild\ tests\batch_observation_test.cpp
if errorlevel 1 exit /b 1

rem Bounded live capture/structural helpers, compile only.
for %%T in (batch_math_capture_test batch_shader_capture_test batch_shader_inspect_test) do (
 cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\%%T.exe /Fobuild\ tests\%%T.cpp
 if errorlevel 1 exit /b 1
)

rem Real D3D9 same-device Reset/cache lifecycle fixture: link only, NEVER run here.
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\windows_reset_probe.exe /Fobuild\ tests\windows_reset_probe.cpp /link /machine:x86 kernel32.lib user32.lib d3d9.lib
if errorlevel 1 exit /b 1

echo Compile complete. NO binary was executed. Review disassembly and independent review before authorized live testing.
