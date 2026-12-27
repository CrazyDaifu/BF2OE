"""MSVC x86 DLL fixture for mounted action evidence and live contribution weights."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
CORE = ROOT / 'work/native/action_core'


def run():
    sys.path.insert(0, str(ROOT / 'tests-495'))
    from test_default_side_crosshair import vc_environment
    from test_sight_inertia import function
    env, compiler = vc_environment()
    graph = ''
    for name, functions in [
        ('AuthoredAimGraph', ['NativeAimSwitch', 'NativeAimMountedBranch', 'AuthoredAimSingleBundle']),
        ('DefaultSideGraph', ['DefaultSideVector', 'WeaponNativeFirePoseLeaf']),
        ('DefaultSideInput', ['DefaultSideSingle', 'DefaultSideIdleTrigger']),
        ('NativeRootReloadPolicy', ['RootSingleAnimation']),
    ]:
        body = (CORE / (name+'.h')).read_text(encoding='utf8')
        graph += ''.join(function(body, key) for key in functions)
    with tempfile.TemporaryDirectory(prefix='mounted-ads-') as td:
        tmp = Path(td)
        env.update(TMP=td, TEMP=td)
        (tmp/'mounted.inc').write_text(graph, encoding='utf8')
        if os.getenv('BF2OE_TEST_ADS_GRAPH_FRAMES'):
            shutil.copyfile(os.environ['BF2OE_TEST_ADS_GRAPH_FRAMES'], tmp/'frames.dat')
        if os.getenv('BF2OE_TEST_ADS_CYCLE'):
            shutil.copyfile(os.environ['BF2OE_TEST_ADS_CYCLE'], tmp/'cycle.dat')
        subprocess.run([compiler, '/nologo', '/LD', '/O2', '/MT', '/EHsc', '/std:c++14',
                        '/utf-8', '/I'+td, '/I'+str(CORE), str(HERE/'mounted_ads_motion.cpp'),
                        '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       env=env, cwd=tmp, check=True)
        subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe',
                        'mounted_ads_motion.dll,Run'], cwd=tmp, env=env, check=True, timeout=30)
        line, checks, cases, hits = map(int, (tmp/'report.txt').read_text().split())
        assert not line, f'Mounted ADS fixture line {line}'
        if os.getenv('BF2OE_TEST_ADS_CYCLE'):
            print((tmp/'cycle.txt').read_text())
        print(f'MOUNTED_ADS_PASS checks={checks} samples={cases} candidates={hits}')


if __name__ == '__main__':
    run()
