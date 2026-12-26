"""Run the production pair preparation and configuration in a temporary x86 DLL."""
import argparse
import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / name) for name in ('build-tools', 'tests-495', 'work/bf2-native', 'work/ai-service')]
from test_default_side_crosshair import vc_environment
import build as pipeline
import build_current as host
import prepare_product_runtime as service


def exercise(wd, reference):
    os.environ['TMP'] = os.environ['TEMP'] = str(wd)
    env, cl = vc_environment()
    path = next(v for k, v in env.items() if k.upper() == 'PATH')
    os.environ['BF2OE_ML'] = shutil.which('ml.exe', path=path)
    native = ROOT / 'work/native'
    pipeline.ROOT = wd
    pipeline.WORK = wd / 'work'
    pipeline.ART = wd / 'work/artifacts/bf2-native-v440'
    pipeline.SRC = host.S = wd / 'work/bf2-native'
    pipeline.LOGDIR = wd / 'logs'
    host.O = wd
    bridge = 'work/ai-service/source/candidates/ai-aidll-bridge-20261024'
    for name in ('work/bf2-native/ai-enhancement-component.json', 'work/bf2-native/Assets/BF2OE.AIDLL.V022.dll',
                 'work/ai-parent-integration/produce_binding.py', bridge + '/bridge_abi.hpp'):
        (wd / name).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, wd / name)
    output = wd / bridge / 'output'
    spec = importlib.util.spec_from_file_location('bridge', ROOT / bridge / 'build_bridge.py')
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    mod.main(output=output, layout_path=output.parent / 'bridge_layout.hpp')
    pipeline.prepare_ai_trajectory()
    pipeline.sync_r5_ai_bridge_v2()
    pipeline.generate_native_ai_bridge_identity()
    service.verify_bridge_inputs(wd)
    descriptor = host.prepare_ai_component()
    assert 'Trajectory=true, AsyncTrajectory=true' in (wd / 'AiEnhancementComponentInfo.g.cs').read_text()
    for kind, dll in [('ordinary', wd / descriptor['componentSource']), ('async', output / 'AIDLL.dll')]:
        print(kind, dll.stat().st_size, pipeline.sha(dll.read_bytes()))
        if reference:
            assert dll.read_bytes() == (reference / kind / 'AIDLL.dll').read_bytes()
        shutil.copyfile(dll, wd / (kind + '.dll'))
    if reference:
        assert pipeline.read_json(output / 'ABI.json') == pipeline.read_json(reference / 'async/AIDLL.ABI.json')
    for source in (native / 'runtime.cpp', native / 'missing_texture_startup/missing_texture_startup.cpp'):
        subprocess.run([cl, '/nologo', '/c', '/O2', '/MT', '/GS-', '/GR-', '/Zl', '/std:c++14', '/utf-8',
                        '/I' + str(native / 'missing_texture_startup/ai-product/core'), '/I' + str(pipeline.ART),
                        str(source)], cwd=wd, env=env, check=True)
    source = (native / 'runtime.cpp').read_text(encoding='utf-8-sig')
    start = source.index('extern "C" unsigned long __cdecl BF2OEAITrajectoryRequested()')
    (wd / 'getter.hpp').write_text(source[start:source.index('\n}', start)+2])
    subprocess.run([cl, '/nologo', '/LD', '/MT', '/EHsc', '/std:c++14', '/I' + str(native), '/I' + str(wd),
                    str(ROOT / 'tests-495/trajectory_switch.cpp'), '/Fe:switch.dll', '/link', '/NOIMPLIB',
                    '/EXPORT:Run=_Run@16'], env=env, cwd=wd, check=True)
    subprocess.run([Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe', 'switch.dll,Run'],
                   cwd=wd, timeout=20, check=True)
    result = (wd / 'result').read_text()
    print(result)
    assert result.startswith('PASS')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--scratch', required=True, type=Path)
    parser.add_argument('--reference', type=Path, help='Optional AIDLL ordinary/async handoff directory')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=args.scratch.resolve()) as folder:
        exercise(Path(folder), args.reference)
