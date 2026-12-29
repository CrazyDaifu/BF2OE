import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]

def run():
    sys.path.insert(0,str(ROOT/'tests-495'))
    from test_default_side_crosshair import vc_environment
    env,cl=vc_environment()
    with tempfile.TemporaryDirectory(prefix='gun-parts-') as td:
        folder=Path(td)
        env.update(TMP=td,TEMP=td)
        motion=os.getenv('BF2OE_TEST_PART_MOTION')
        if motion:
            assert Path(motion).stat().st_size % (7*64)==0
            shutil.copyfile(motion,folder/'motion.dat')
            print('motion frames',Path(motion).stat().st_size//(7*64))
        assets=os.getenv('BF2OE_TEST_PART_ASSETS')
        if assets:
            shutil.copyfile(assets,folder/'assets.dat')
        subprocess.run([cl,'/nologo','/LD','/O2','/MT','/EHsc','/std:c++17','/utf-8',
                        '/I'+str(ROOT/'work/native/action_core'),'/I'+str(ROOT/'lens-mvp/source'),
                        str(ROOT/'tests-unified/gun_parts.cpp'),'/link','/machine:x86','/NOIMPLIB','/EXPORT:Run=_Run@16'],
                       env=env,cwd=td,check=True)
        subprocess.run([str(Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe'),'gun_parts.dll,Run'],
                       env=env,cwd=td,timeout=45,check=True)
        error,count=map(int,(folder/'checks.txt').read_text().split())
        assert not error,f'Gun parts fixture line {error}'
        if assets:
            masks=list(map(int,(folder/'masks.txt').read_text().splitlines()))
            print('masks',len(masks),[(i,m)for i,m in enumerate(masks)if m])
        print('GUN_PARTS_PASS',count)

if __name__=='__main__':
    run()
