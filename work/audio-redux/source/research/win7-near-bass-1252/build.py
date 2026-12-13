"""Build the full staged Win7-targeted trio, without deployment."""
from pathlib import Path
import argparse,hashlib,os,shutil,subprocess,sys
p=argparse.ArgumentParser();p.add_argument('--phase',choices=['all','control','near','rebuild','proxy'],default='all');a=p.parse_args()
R=Path(__file__).resolve().parents[2];T=R/'temp/win7-near-bass-1252';T.mkdir(parents=True,exist_ok=True)
S=T/'openal-soft-1.25.2';B=R/'build-proxy-x86/win7-near-bass-1252';O=R/'artifacts/bf2audio-win7-hrtf-near-bass-1.25.2-candidate';O.mkdir(parents=True,exist_ok=True)
VS=Path('C:/Program Files/Microsoft Visual Studio/18/Community')
C=VS/'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
N=VS/'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe'
def run(args):subprocess.run(list(map(str,args)),cwd=R,check=True)
def native(name,commands):
 script='@echo off\nchcp 65001 >nul\nset VSLANG=1033\ncall "'+str(VS/'VC/Auxiliary/Build/vcvars32.bat')+'" -vcvars_ver=14.44\nif errorlevel 1 exit /b 1\n'
 for command in commands:
  script+=subprocess.list2cmdline(list(map(str,command)))+'\nif errorlevel 1 exit /b 1\n'
 path=T/(name+'.cmd');path.write_text(script,encoding='utf-8')
 with (T/(name+'.log')).open('wb') as log:subprocess.run(['cmd','/d','/c',str(path)],cwd=R,stdout=log,stderr=subprocess.STDOUT,check=True)
flags='-D_WIN32_WINNT=0x0601 -DWINVER=0x0601'
common=['-G','Ninja','-DCMAKE_MAKE_PROGRAM='+str(N),'-DCMAKE_BUILD_TYPE=Release','-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded','-DCMAKE_CXX_FLAGS='+flags,'-DCMAKE_C_FLAGS='+flags]
if a.phase in ('all','control'):
 run([sys.executable,R/'research/hrtf-near-bass-1252/prepare.py','--source-root',S])
 native('backend-control',[[C,'--fresh','-S',S,'-B',B/'backend',*common,'-DFORCE_STATIC_VCRT=ON','-DALSOFT_EAX=ON','-DALSOFT_EMBED_HRTF_DATA=ON','-DALSOFT_UTILS=OFF','-DALSOFT_EXAMPLES=OFF','-DALSOFT_TESTS=OFF','-DALSOFT_UPDATE_BUILD_VERSION=OFF'],[C,'--build',B/'backend','--clean-first','--target','OpenAL','--parallel','6']])
 shutil.copy2(B/'backend/OpenAL32.dll',T/'control.dll');print('Win7-targeted LoopFix-only control built',flush=True)
if a.phase in ('all','near'):
 run([sys.executable,R/'research/hrtf-near-bass-1252/prepare.py','--source-root',S,'--near'])
if a.phase in ('all','near','rebuild'):
 native('backend-near',[[C,'--fresh','-S',S,'-B',B/'backend',*common,'-DFORCE_STATIC_VCRT=ON','-DALSOFT_EAX=ON','-DALSOFT_EMBED_HRTF_DATA=ON','-DALSOFT_UTILS=OFF','-DALSOFT_EXAMPLES=OFF','-DALSOFT_TESTS=OFF','-DALSOFT_UPDATE_BUILD_VERSION=OFF'],[C,'--build',B/'backend','--clean-first','--target','OpenAL','--parallel','6']])
 shutil.copy2(B/'backend/OpenAL32.dll',O/'BF2OpenAL_EAXBase.dll');print('Win7-targeted near-bass backend built',flush=True)
if a.phase in ('all','proxy'):
 backend=O/'BF2OpenAL_EAXBase.dll';identity=hashlib.sha256(backend.read_bytes()).hexdigest().upper()
 generated=B/'generated';generated.mkdir(parents=True,exist_ok=True)
 run(['powershell','-NoProfile','-File',R/'proxy/make-exports.ps1','-BaseDll',backend,'-OutputDef',generated/'BF2OpenAL.def','-OutputCpp',generated/'forwarders.cpp','-ExpectedBaseSha256',identity])
 native('proxy',[[C,'--fresh','-S',R/'research/official-1252-local-mono-proxy','-B',B/'proxy',*common,'-DPROXY_EXPORTS_DEF='+str(generated/'BF2OpenAL.def'),'-DPROXY_FORWARDERS_CPP='+str(generated/'forwarders.cpp'),'-DBUILD_PROXY_LOOPBACK_SMOKE=OFF'],[C,'--build',B/'proxy','--clean-first','--target','BF2OpenAL','--parallel','2']])
 shutil.copy2(B/'proxy/BF2OpenAL.dll',O/'BF2OpenAL.dll')
 print('OpenAL backend and proxy staged; no game files changed',flush=True)
