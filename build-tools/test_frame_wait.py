"""Owned x86 fixture for the native frame-wait seam; never starts BF2."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
parser=argparse.ArgumentParser()
parser.add_argument('--benchmark',action='store_true')
parser.add_argument('--debug',action='store_true')
parser.add_argument('--output',type=Path,default=ROOT/'build-logs/framewait-r34')
args=parser.parse_args()
out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
from build import capture_vc_environment
vs=Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
install=subprocess.check_output([str(vs),'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-property','installationPath'],text=True).strip()
env=capture_vc_environment(Path(install)/'VC/Auxiliary/Build/vcvarsall.bat')
cl=shutil.which('cl.exe',path=next(v for k,v in env.items() if k.upper()=='PATH'))
assert cl,'x86 compiler missing'
fixture=ROOT/'work/native/missing_texture_startup/tests/frame_wait_fixture.cpp'
rows=[]
result=dict(status='RUNNING',scope='Owned policy/API/mapped-image/borrowed-state fixture; optional wait model is not game CPU/FPS acceptance',checks=rows,sourceHashes={
    name:hashlib.sha256((ROOT/name).read_bytes()).hexdigest() for name in (
    'work/native/missing_texture_startup/frame_wait.hpp',
    'work/native/missing_texture_startup/tests/frame_wait_fixture.cpp',
    'build-tools/test_frame_wait.py')})
receipt=out/'RESULT.json'
for mode,opt in [('release','/O2')]+([('debug','/Od')] if args.debug else []):
    exe=out/(mode+'.exe')
    command=[cl,'/nologo','/std:c++14','/MT','/W4','/WX','/EHsc','/fp:strict',opt,
        '/Fe:'+str(exe),'/Fo:'+str(out/(mode+'.obj')),str(fixture)]
    if mode=='debug':command.insert(-1,'/RTC1')
    for stage,cmd in [('compile',command),('run',[str(exe)]+(['--benchmark'] if args.benchmark else []))]:
        p=subprocess.run(cmd,cwd=out,env=env,capture_output=True,text=True,errors='replace',timeout=45)
        (out/(mode+'-'+stage+'.log')).write_text(p.stdout+p.stderr,encoding='utf-8')
        rows.append(dict(mode=mode,stage=stage,exitCode=p.returncode,log=str(out/(mode+'-'+stage+'.log'))))
        print(mode,stage,p.returncode,p.stdout[-2400:]+p.stderr[-1000:],flush=True)
        result['status']='FAILED' if p.returncode else 'RUNNING'
        receipt.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
        if p.returncode:raise SystemExit(p.returncode)
result['status']='PASS'
receipt.write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
print('Frame-wait product fixture PASS:',receipt)
