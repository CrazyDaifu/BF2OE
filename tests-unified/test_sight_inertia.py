"""MSVC x86 DLL only: exercise the actual SIDE seam, carried bolt, and restoration."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


def section(source,start,end):
    i=source.index(start)
    return source[i:source.index(end,i)]+'\n'


def function(source,name):
    start=source.index(' '+name+'(')
    i=source.rindex('\n',0,start)+1
    end=source.index('{', start)+1
    level=1
    while level:
        level+=(source[end]=='{')-(source[end]=='}')
        end+=1
    return source[i:end]+'\n'


def source():
    display=(CORE/'UnifiedDisplayScope.h').read_text()
    aim=(CORE/'BoltAimPresentation.h').read_text()
    fallback=(CORE/'BoltFallbackPresentation.h').read_text()
    root=(CORE/'NativeRootReloadPolicy.h').read_text()
    reload=(CORE/'ModernReload.h').read_text()
    diagnostic=(CORE/'MotionDiagnostic.h').read_text()
    marks=section(diagnostic,'static bf2oe_motion_schedule::Timing timing=', '#include "MotionSprint.h"')
    marks=marks.replace('(*engine<Query*>(0x87f124))(&q);','q=12345;')
    parts={
        'trace':'#include "motion_palette_history.hpp"\nnamespace MotionDiagnostic {static bf2oe_motion_palette::History paletteHistory{};'+marks+'}\n'+section(diagnostic,'static void SightSwitch::observe','extern "C" u32 __cdecl MotionContextBefore'),
        'switch':function((CORE/'WeaponActionFades.h').read_text(),'WeaponActionSetRateForLength')+
            function(reload,'ReloadDedicatedSwitch')+function(reload,'ReloadSwitchSeconds')+
            function(reload,'ModernReloadZoomTransition')+function(aim,'BoltAimBeforePlay'),
        'math':function(root,'RootSmooth')+function(root,'RootArmInterpolate'),
        'display':section(display,'struct LowerTemporaryPose','struct MirrorDisplayDebugData')+
            ''.join(function(display,n) for n in ('DisplayMatrixEqual','DisplayLowerRestore','DisplaySideRestore',
                                                  'DisplayNativeLocalMatrix','DisplayLocalsPublish','DisplayLowerPublish')),
        'fallback':section(fallback,'struct BoltFallbackCache {','static void BoltFallbackAbort(')+
            function(fallback,'BoltFallbackRemember')+function(fallback,'BoltFallbackCommit'),
        'state':section(aim,'struct BoltAimPlayback','static void BoltAimClear'),
        'carry':function(fallback,'BoltPreLowerRoot')+
            ''.join(function(aim,n) for n in ('BoltAimRemember','BoltAimCommit','BoltAimStartCarry','BoltAimAssetTime',
                                               'BoltAimBeforeSideSwitch','BoltPrepareSteady','BoltSteadyApply','BoltAimApply')),
    }
    s=Path(__file__).with_name('sight_inertia.cpp').read_text(encoding='utf8')
    for name,part in parts.items():
        s=s.replace('@@'+name+'@@',part)
    return s


def run():
    sys.path.insert(0,str(ROOT/'tests-495'))
    from test_default_side_crosshair import vc_environment
    env,cl=vc_environment()
    with tempfile.TemporaryDirectory(prefix='sight-inertia-') as td:
        folder=Path(td)
        env.update(TMP=td,TEMP=td)
        if os.getenv('BF2OE_TEST_BOLT_FRAMES'):
            import shutil
            shutil.copyfile(os.environ['BF2OE_TEST_BOLT_FRAMES'],folder/'bolt.dat')
        (folder/'test.cpp').write_text(source(),encoding='utf8')
        subprocess.run([cl,'/nologo','/LD','/O2','/MT','/EHsc','/std:c++14','/utf-8','/I'+str(CORE),'/I'+str(ROOT/'lens-mvp/source'),
                        'test.cpp','/link','/machine:x86','/NOIMPLIB','/EXPORT:Run=_Run@16'],env=env,cwd=td,check=True)
        subprocess.run([str(Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe'),'test.dll,Run'],
                       env=env,cwd=td,timeout=30,check=True)
        error,count=map(int,(folder/'checks.txt').read_text().split())
        assert not error,f'Expanded C++ fixture line {error}'
        if os.getenv('BF2OE_TEST_BOLT_FRAMES'):
            print((folder/'bolt.txt').read_text())
        print('SIGHT_INERTIA_PASS checks='+str(count))


if __name__=='__main__':
    run()
