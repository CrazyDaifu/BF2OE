"""Compile/run only isolated HUD diagnostic tests after the reviewed patch is applied.

Never launches a product modifier, loader, controller, or game. All compilation
outputs and logs remain under the explicit --output directory.
"""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess

SOURCE=Path(__file__).resolve().parent.parent


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args();OUT=args.output.resolve()
    OUT.mkdir(parents=True,exist_ok=True)
    vswhere=Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
    installation=subprocess.check_output([str(vswhere),'-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-utf8','-property','installationPath'],text=True,encoding='utf-8').strip()
    if not installation:
        raise RuntimeError('installed MSVC x86 toolchain not found')
    vcvars=Path(installation)/'VC/Auxiliary/Build/vcvarsall.bat'
    bootstrap=dict(os.environ,BF2OE_HUD_TEST_VCVARS=str(vcvars))
    command='cmd.exe /d /u /c call "%BF2OE_HUD_TEST_VCVARS%" x86 && set'
    captured=subprocess.run(command,cwd=OUT,env=bootstrap,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,check=True)
    env={}
    for line in captured.stdout.decode('utf-16-le',errors='replace').lstrip('\ufeff').splitlines():
        if '=' in line and not line.startswith('='):
            k,v=line.split('=',1)
            if k and k!='BF2OE_HUD_TEST_VCVARS':
                env[k]=v
    path=next((v for k,v in env.items() if k.upper()=='PATH'),None)
    if path is None or not any(k.upper()=='INCLUDE' for k in env):
        raise RuntimeError('incomplete x86 tool environment')
    compiler=shutil.which('cl.exe',path=path)
    if not compiler:
        raise RuntimeError('cl.exe missing from installed x86 tool environment')
    csc=Path(os.environ.get('WINDIR','C:/Windows'))/'Microsoft.NET/Framework/v4.0.30319/csc.exe'
    outcomes=[]
    def run(label,args):
        result=subprocess.run([str(x) for x in args],cwd=OUT,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        (OUT/(label+'.log')).write_text(result.stdout,encoding='utf-8')
        print(label+': exit='+str(result.returncode),flush=True)
        print(result.stdout,flush=True)
        outcomes.append({'label':label,'exitCode':result.returncode})
        if result.returncode:
            raise subprocess.CalledProcessError(result.returncode,args)
    component=SOURCE/'work/hud-product/component'
    common=[compiler,'/nologo','/std:c++17','/MT','/O2','/W4','/EHsc']
    for stem in ('batch_shader_inspect_test','hud_monitor_v3_test'):
        exe=OUT/(stem+'.exe')
        run('compile-'+stem,common+['/Fe:'+str(exe),'/Fo:'+str(OUT/(stem+'.obj')),component/('tests/'+stem+'.cpp')])
        run(stem,[exe])
    dll=OUT/'HudMonitorV3Fixture.dll'
    run('compile-native-read-fixture',common+['/LD','/Fe:'+str(dll),'/Fo:'+str(OUT/'hud_monitor_v3_fixture.obj'),component/'tests/hud_monitor_v3_fixture.cpp','/link','/machine:x86','/NOIMPLIB','/def:'+str(component/'tests/hud_monitor_v3_fixture.def'),'kernel32.lib'])
    host=SOURCE/'work/bf2-native'
    reader=host/'Host/Diagnostics/HudRuntimeMonitorReader.cs'
    gate=OUT/'HudRuntimeMonitorLogGateTests.exe'
    run('compile-managed-log-gate',[csc,'/nologo','/target:exe','/platform:x86','/codepage:65001','/r:System.Core.dll','/out:'+str(gate),reader,host/'tests/HudRuntimeMonitorLogGateTests.cs'])
    run('managed-log-gate',[gate])
    managed=OUT/'HudRuntimeMonitorReadTests.exe'
    run('compile-managed-self-read',[csc,'/nologo','/target:exe','/platform:x86','/codepage:65001','/r:System.Core.dll','/r:System.Web.Extensions.dll','/out:'+str(managed),reader,host/'Host/Application/HudRuntimeMonitorController.cs',host/'Host/Application/AiAsyncServiceController.cs',host/'Host/Application/MonitorObservation.cs',host/'tests/HudRuntimeMonitorReadTests.cs',host/'tests/MonitorObservationTests.cs'])
    run('managed-native-self-read',[managed,dll])
    run('managed-bad-embedded-loader',[managed,dll,'bad-loader'])
    run('managed-bad-embedded-export',[managed,dll,'bad-export'])
    (OUT/'RESULT.json').write_text(json.dumps({'status':'PASSED','scope':'source/native owned fixtures and Host ReadProcessMemory of owned test processes; no BF2 runtime or visual acceptance','outcomes':outcomes},indent=2)+'\n',encoding='utf-8')
    print('HUD_V3_TARGETED_CHECKS_PASSED; no BF2/product execution')


if __name__=='__main__':
    main()
