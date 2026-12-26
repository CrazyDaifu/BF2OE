#!/usr/bin/env python3
"""Compile production presentation headers; native boundaries synthetic, no game binary."""
from pathlib import Path
import sys, subprocess,tempfile
HERE=Path(__file__).resolve().parent; ROOT=HERE.parents[1]
regression='--side-regression' in sys.argv
if regression:sys.argv.remove('--side-regression')
runner=ROOT/'tests-unified/run_side_exit_u14_linux.py'
ns={'__file__':str(runner),'__name__':'fixture_support'}
exec(runner.read_text().split("with tempfile.TemporaryDirectory(prefix='side-exit-u14-')")[0],ns)
s=ns['expand'](ROOT/'tests-unified/side_exit_u14.cpp')
profile=(ROOT/'work/native/action_core/NativeRootReloadPolicy.h').read_text()
profile=profile[profile.index('static bool RootSkeletonProfile(void* skeleton){'):];profile=profile[:profile.index('\n// Extract only twist')]
if not regression:s=s.replace('static bool RootSkeletonProfile(void* s){return s&&slot<u32>(s,0x14)==70;}',profile)
if not regression:s=s[:s.index('int main(){')]+(HERE/'display_cases.cpp.inc').read_text()
s=s.replace('template<class T>T engine(u32 va){', '''static bool holsterLayout=true;static u32 holsterQueryId=123;
static void* holsterQuery(void* w,u32){return holsterLayout?(u8*)w+0x170:0;}
template<class T>T engine(u32 va){if(va==0x91c3dc)return (T)&holsterQueryId;''')
with tempfile.TemporaryDirectory(prefix='holster-equipment-display-') as td:
 p=Path(td)/'fixture.cpp';p.write_text(ns['adapt'](s));exe=p.with_suffix('')
 r=subprocess.run(['g++','-m32','-std=c++11','-O1','-ffreestanding','-fno-exceptions','-fno-rtti','-fno-stack-protector','-fno-pie','-no-pie','-nostdlib','-Wl,-e,_start',str(p),'-o',str(exe)],capture_output=True,text=True)
 (HERE/'display_compile.log').write_text(r.stdout+r.stderr)
 if r.returncode:print(r.stderr);raise SystemExit(r.returncode)
 sys.path.insert(0,'/tmp/bf2oe495-python')
 ns['run_fixture'](exe)
