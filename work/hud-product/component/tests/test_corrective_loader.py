#!/usr/bin/env python3
"""Compile and execute the actual production wmain parser against a no-action Run spy."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
loader = (root / 'src/loader.cpp').read_text()
api = (root / 'src/diagnostic_api.hpp').read_text()
build = (root / 'BUILD_LIVE.cmd').read_text()
assert 'Version=6' in api
assert 'DWORD version,size,exe,renderer,correctiveTestRequested' in api
assert 'correctiveTestRequested?1u:0u' in loader
assert 'if(productBindingRequested){logAvailable=configureProductLog();if(!logAvailable)warnProductLogUnavailable();}' in loader
assert 'return productExitCode(e,logAvailable);' in loader
assert 'bf2oe_hud_product_exit::LogUnavailable' in loader
assert 'bf2oe_hud_product_exit::OperationFailed' in loader
assert 'hud_protected_corrective.dll' in build and 'hud_protected_corrective_loader.exe' in build
assert 'hud_batch_diagnostic' not in build
assert 'render-thread cache drain' in loader
assert '/std:c++17' in build
# This executes only the extracted, unchanged command-line parser, never Run's
# Windows process APIs. A rejected option must not reach the spy at all.
parser = loader[loader.index('int wmain('):]
unit = r'''
#include <cwchar>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <initializer_list>
#include <cassert>
using DWORD=unsigned long;using ULONGLONG=unsigned long long;
static bool productBindingRequested=false;static ULONGLONG productCreation=0;static DWORD productPid=0;
static void SessionLog(const char*,int,bool,DWORD=0){}
static DWORD GetModuleFileNameW(void*,wchar_t* out,DWORD){const wchar_t* p=L"C:\\fixture\\BF2OE\\bin\\hud\\loader.exe";std::wcscpy(out,p);return DWORD(std::wcslen(p));}
static int _wfreopen_s(FILE** out,const wchar_t*,const wchar_t*,FILE*){*out=nullptr;return 0;}
static bool configureProductLog(){return true;}
static void warnProductLogUnavailable(){}
static int productExitCode(DWORD error,bool){return error?1:0;}

static unsigned calls=0;
static int commandSeen=-1;
static bool correctiveSeen=false;
DWORD Run(DWORD pid,const wchar_t* dll,int command,bool corrective) {
 assert(pid==123 && std::wstring(dll)==L"C:\\hud_protected_corrective.dll");
 ++calls; commandSeen=command; correctiveSeen=corrective;return 0;
}
''' + parser + r'''
static void check(std::initializer_list<const wchar_t*> options,int rc,int command=0,bool corrective=false) {
 std::vector<std::wstring> values{L"loader",L"--pid",L"123",L"--dll",L"C:\\hud_protected_corrective.dll"};
 for(auto s:options)values.emplace_back(s);
 std::vector<wchar_t*> argv;for(auto& s:values)argv.push_back(&s[0]);
 calls=0;commandSeen=-1;correctiveSeen=false;productBindingRequested=false;productCreation=0;
 assert(wmain(int(argv.size()),argv.data())==rc);
 assert(calls==(rc==0?1u:0u));
 if(rc==0)assert(commandSeen==command&&correctiveSeen==corrective);
}
int main() {
 check({},0);check({L"--install"},0);check({L"--install-dry-run"},0);check({L"--dry-run"},0);
 check({L"--corrective"},0,0,true);check({L"--install",L"--corrective"},0,0,true);
 check({L"--corrective",L"--install"},0,0,true);
 check({L"--status"},0,1);check({L"--stop"},0,2);
 check({L"--corrective",L"--status"},2);check({L"--status",L"--corrective"},2);
 check({L"--corrective",L"--stop"},2);check({L"--stop",L"--corrective"},2);
 check({L"--corrective",L"--dry-run"},2);check({L"--install-dry-run",L"--corrective"},2);
 check({L"--corrective",L"--corrective"},2);check({L"--install",L"--status"},2);
 check({L"--apply"},2);check({L"--unknown"},2);
 check({L"--product",L"--creation",L"123",L"--install",L"--corrective"},0,0,true);
 check({L"--product",L"--creation",L"18446744073709551615",L"--install",L"--corrective"},0,0,true);
 check({L"--product",L"--creation",L"123",L"--status"},0,1);
 check({L"--product",L"--creation",L"123",L"--stop"},0,2);
 check({L"--product",L"--corrective"},2);check({L"--creation",L"123",L"--corrective"},2);
 check({L"--product",L"--creation",L"0",L"--corrective"},2);
 check({L"--product",L"--creation",L"-1",L"--corrective"},2);
 check({L"--product",L"--creation",L"18446744073709551616",L"--corrective"},2);
 check({L"--product",L"--creation",L"12x",L"--corrective"},2);
 check({L"--product",L"--creation",L"123",L"--install-dry-run",L"--corrective"},2);
 check({L"--product",L"--creation",L"123",L"--install"},2);
 check({L"--product",L"--product",L"--creation",L"123",L"--corrective"},2);
 check({L"--product",L"--creation",L"123",L"--creation",L"123",L"--corrective"},2);
 std::puts("PASS 33 actual corrective/product loader parser cases; Run spy only; no process access or log writes.");
}
'''
with tempfile.TemporaryDirectory(prefix='hud-corrective-parser-',dir=str(root.parents[2]/'build-logs')) as tmp:
    cpp = Path(tmp)/'parser.cpp'
    exe = Path(tmp)/'parser'
    cpp.write_text(unit)
    if os.name=='nt':
        exe=exe.with_suffix('.exe')
        subprocess.run([os.environ.get('CXX','cl'),'/nologo','/std:c++17','/MT','/O2','/EHsc',str(cpp),'/Fe'+str(exe),'/Fo'+str(Path(tmp)/'parser.obj')],check=True)
    else:
        subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-pedantic',str(cpp),'-o',str(exe)],check=True)
    result = subprocess.run([str(exe)],capture_output=True,text=True,check=True)
    print(result.stdout,end='')
print('PASS corrective protocol/build naming and stop guidance contracts.')
