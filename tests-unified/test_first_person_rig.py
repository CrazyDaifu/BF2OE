"""MSVC x86, isolated DLL. No installation or gameplay process required."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
CORE = ROOT / 'work/native/action_core'


def root_fixture():
    source = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf8')

    def section(a, b):
        start = source.index(a)
        return source[start:source.index(b, start)] + '\n'

    ads = (CORE / 'AdsReferenceRead.h').read_text(encoding='utf8')
    sample = (CORE / 'AdsPoseReference.h').read_text(encoding='utf8')
    return ''.join([
        sample[sample.index('static u32 sample('):sample.index('struct Stable {')],
        'namespace SnapshotCheck {\n',
        ads[ads.index('enum Reason'):ads.index('static Snapshot snapshot')],
        'static Current context;static void* clip;\n',
        'static bool current(Current& c){c=context;return true;}\n',
        'static void* animation(void*,void*){return clip;}\n',
        ads[ads.index('static bool same('):ads.index('// All addresses')],
        ads[ads.index('static bool read(Current&'):ads.index('static void tick(')],
        '}\n',
        section('struct RootTemporaryPose {', '#include "UnifiedDisplayScope.h"'),
        section('static bool RootReloadProfile(', 'static bool RootPrepare('),
        section('static void RootRigInput(', 'extern "C" bool __cdecl RootReloadInput('),
        section('static bool RootArmDistance(', 'static PoseMatrix RootArmInterpolate('),
        section('static void RootLocalRestoreOwned(void* skeleton){', '#include "McxMirrorPresentation.h"'),
        """
static void borrow(const Layout& rig){
 void *skeleton=sk,*weapon=nullptr,*ctx=nullptr;
 bool accepted=true,mechanicalMain=false;float alpha=1;u32 now=1;
 PoseMatrix root=PoseIdentity(),camera=root,corrected=root;corrected.a[13]=.125f;
 AdsReloadGrip::Entry e={63};auto* grip=&e;
 struct {u32 call;} row={};
""",
        section(' if(rig.revision&&(!RootCurrentRig(actor,skeleton,true)', ' const auto result=mechanicalMain?'),
        '}\n',
    ])


def run():
    sys.path.insert(0, str(ROOT / 'tests-495'))
    from test_default_side_crosshair import vc_environment
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(prefix='first-person-rig-') as td:
        folder = Path(td)
        env.update(TMP=td, TEMP=td)
        src = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf8')
        start = src.index('static bool RootSkeletonProfile(void* skeleton,')
        end = src.index('\n}', start) + 2
        (folder / 'profile.inc').write_text(src[start:end].replace('RootSkeletonProfile(', 'fixedNative('), encoding='utf8')
        (folder / 'root.inc').write_text(root_fixture(), encoding='utf8')
        subprocess.run([compiler, '/nologo', '/LD', '/MT', '/O2', '/utf-8', '/std:c++14', '/EHsc',
                        '/I'+str(CORE), '/I'+td, str(HERE / 'first_person_rig.cpp'),
                        '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=td, env=env, check=True)
        subprocess.run([str(Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'),
                        'first_person_rig.dll,Run'], cwd=td, env=env, check=True, timeout=30)
        line, checks = map(int, (folder / 'result.txt').read_text().split())
        assert not line, f'First-person rig failure at fixture line {line}'
        print(f'FIRST_PERSON_RIG_PASS checks={checks}')


if __name__ == '__main__':
    run()
