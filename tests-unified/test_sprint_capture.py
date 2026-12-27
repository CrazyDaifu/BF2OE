"""x86 syntax and constexpr checks; no object, DLL, EXE, game or deployment."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'
LENS = ROOT / 'lens-mvp/source'
sys.path.insert(0, str(ROOT/'tests-495'))
from test_default_side_crosshair import vc_environment


def main():
    header = (CORE/'MotionSprint.h').read_text()
    tracker = header[header.index('namespace MovementCapture'):header.index('static Tracker tracker')]
    sample = (CORE/'NativeTransitionRuntime.h').read_text()
    assert sample.count('call NativeTransitionChooseWeightBits\n    add esp,12') == 2
    assert 'mov eax,[ebp+8]\n    push dword ptr [eax+14h]\n    push 1' in sample
    assert 'push 3f800000h\n    push 0' in sample
    assert 'field<u32>(instance,0x20),field<u32>(instance,0x24)' in header
    env, cl = vc_environment()
    scratch = ROOT.parents[3]/'temp' if ROOT.parent.name == 'BF2OE-5.2.0' else ROOT/'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch, prefix='sprint-check-') as td:
        folder = Path(td)
        env.update(TMP=td,TEMP=td)
        code = Path(__file__).with_suffix('.cpp.in').read_text()
        test = folder/'tracker.cpp'
        test.write_text(code.replace('@TRACKER@',tracker+'\n}'),encoding='utf8')
        for path in (test,ROOT/'work/native/runtime.cpp',LENS/'component.cpp'):
            subprocess.run([cl,'/nologo','/Zs','/std:c++17','/utf-8','/EHsc','/I'+str(LENS),str(path)],
                           env=env,cwd=td,check=True)
    print('PASS sprint tracking, native and capture syntax (x86, no link)')


if __name__=='__main__':
    main()
