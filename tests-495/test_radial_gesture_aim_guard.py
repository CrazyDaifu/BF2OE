"""Execute the production gesture request, readiness and restore paths."""

import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native/action_core'


def extract(source, marker):
    start = source.index(marker)
    brace = source.index('{', start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end] + (';' if marker.startswith('struct ') else '')


def fixture_source():
    source = (NATIVE / 'RadialGestureP1.h').read_text(encoding='utf-8-sig')
    root = (NATIVE / 'NativeRootReloadPolicy.h').read_text(encoding='utf-8-sig')
    fixture = (ROOT / 'tests-unified/radial_gesture_aim_guard.cpp').read_text(encoding='utf-8-sig')
    exports = {
        'ENABLED': 'static bool GestureEnabled(',
        'STATS': 'struct GestureStats',
        'SESSION': 'struct GestureSession',
        'BORROW': 'struct GestureBorrow',
        'CANCEL': 'static void GestureCancel(',
        'STARTED': 'static bool GestureHasStarted(',
        'HASH': 'static u32 GestureHash(',
        'PROTECTED': 'static u32 GestureProtectedHash(',
        'EQUIPMENT': 'static bool GestureEquipment(',
        'TRANSITION': 'static bool GestureAimTransitionActive(',
        'GUARD': 'static bool GestureAimBlocked(',
        'CONTEXT': 'static void* GestureContext(',
        'OWNER': 'static bool GestureOwnerLive(',
        'EXPIRED': 'static bool GestureExpired(',
        'VISUAL': 'static bool GestureVisualWalkForContext(',
        'MOVE': 'static bool GestureMovementAtSpeed(',
        'IDLE': 'static bool GestureIdleTrigger(',
        'STABLE': 'static GestureHeldPose GestureCheckHeldPose(',
        'LEFT_HAND': 'static bool GestureLeftHandOccupied(',
        'READY': 'static bool GestureCanHold(',
        'ADVANCE': 'static bool GestureAdvance(',
        'DISPATCH': 'static void GestureOnDispatch(',
        'RESTORE': 'static void GestureRestore(',
        'BEGIN': 'static void GestureBegin(',
        'END': 'static void GestureEnd(',
        'PREPARE': 'static bool GesturePrepareFrame(',
        'WRITE_BORROW': 'static bool GestureWriteBorrow(',
    }
    for key, marker in exports.items():
        definition = extract(source, marker)
        if key == 'HASH':
            definition = extract(root, 'static u32 RootBytesHash(') + '\n' + definition
        fixture = fixture.replace(f'@@{key}@@', definition)
    # The separate rig fixture covers the current-owner/name cache.
    rig_policy = """
namespace SemanticRig {
static bool fixedAllowed(void*,void* skeleton,bool direct) {
    const auto shape=FirstPersonRig::fixedShape(skeleton);
    return shape==FirstPersonRig::FixedShape::Standard||
        (direct&&shape==FirstPersonRig::FixedShape::ShortWrist);
}
}
"""
    fixture = fixture.replace('@@SKELETON@@',
                              (NATIVE / 'FirstPersonRig.h').read_text(encoding='utf-8').replace(
                                  '#include "ArmChainPolicy.h"', (NATIVE / 'ArmChainPolicy.h').read_text(encoding='utf-8')) + '\n' +
                               rig_policy +
                              extract(root, 'static bool RootSkeletonProfile(void* skeleton,') + '\n' +
                              extract(source, 'static bool GestureSkeletonProfile('))
    names = (NATIVE / 'WeaponTemplateName.h').read_text(encoding='utf-8-sig')
    parser = (NATIVE / 'WeaponProfileParser.h').read_text(encoding='utf-8-sig')
    fixture = fixture.replace('@@TEMPLATE_NAME@@', extract(names, 'static const char* WeaponProfileTemplateName('))
    fixture = fixture.replace('@@NAME_COMPARE@@', 'namespace WeaponProfile { using Word=u32;\n' +
                              extract(parser, 'static char Fold(') + '\n' +
                              extract(parser, 'static bool EqualCommand(') + '\n}')
    matrices = (NATIVE / 'UniversalRigidPose.h').read_text(encoding='utf8')
    fixture = fixture.replace('@@MATH@@', '\n'.join(extract(matrices, marker) for marker in (
        'static PoseMatrix PoseIdentity(', 'static PoseMatrix PoseMul(',
        'static bool PoseRigid(', 'static PoseMatrix PoseInv(')))
    grip = (NATIVE / 'AdsReloadGrip.h').read_text(encoding='utf8')
    display = (NATIVE / 'UnifiedDisplayScope.h').read_text(encoding='utf8')
    fixture = fixture.replace('@@DISPLAY_TYPES@@', '\n'.join(extract(display, marker) for marker in (
        'struct DisplayPoseScope', 'struct MirrorTemporaryPose', 'struct MirrorDisplayDebugData')))
    fixture = fixture.replace('@@DISPLAY_BORROW@@', '\n'.join(extract(display, marker) for marker in (
        'static bool DisplayMatrixEqual(', 'static void DisplayMirrorRestore(',
        'static bool DisplayOpticPublish(', 'static bool DisplayMirrorPublish(',
        'static void __cdecl DisplayPoseBegin(', 'static void __cdecl DisplayPoseEnd(')))
    fixture = fixture.replace('@@GRIP_DELTA@@', extract(grip, 'static float distance2(') + '\n' +
                              extract(grip, 'static u32 classify('))
    fixture = fixture.replace('@@HELD_PART@@', (NATIVE / 'HeldPartPolicy.h').read_text(encoding='utf8'))
    side_graph = (NATIVE / 'DefaultSideGraph.h').read_text(encoding='utf-8-sig')
    fixture = fixture.replace('@@VECTOR@@', extract(side_graph, 'static bool DefaultSideVector('))
    for key, marker in (
        ('MODE', '#define RadialGestureMode '),
        ('DEADLINES', 'static constexpr u32 GestureDurationMs='),
        ('HELD_POSE', 'enum class GestureHeldPose '),
    ):
        line = next(line for line in source.splitlines() if line.startswith(marker))
        fixture = fixture.replace(f'@@{key}@@', line)

    runtime = (NATIVE.parent / 'runtime.cpp').read_text(encoding='utf-8-sig')
    fixture = fixture.replace('@@ANIMATION_INPUT@@',
                              extract(runtime, 'extern "C" void __fastcall AdsVisualMovement('))
    fixture = fixture.replace('@@OWNS_PRESENTATION@@',
                              extract(runtime, 'static bool GestureOwnsPresentation(){'))
    apply = extract(root, 'static void __cdecl RootLocalApply(')
    assert apply.index('McxMirrorApply') < apply.index('GesturePostBlend(')
    assert apply.index('AuthoredOpticApply') < apply.index('GesturePostBlend(')
    assert extract(root, 'static void __cdecl RootLocalRestore(').index('DisplayPoseEnd(') < extract(
        root, 'static void __cdecl RootLocalRestore(').index('GestureEnd(')
    assert '@@' not in fixture

    guard = extract(source, 'static bool GestureAimBlocked(')
    for function in ('DefaultSidePoseActive(', 'DefaultSideVisualLatched(', 'DefaultSideAdvance(', 'SlideSideAdvance('):
        assert function not in guard
    for function in ('GestureRestore(', 'GestureEnd('):
        assert 'GestureAimBlocked' not in extract(source, 'static void ' + function)
    observer = (NATIVE / 'RadialFollowObserver.h').read_text(encoding='utf-8-sig')
    assert 'GestureDispatchRaw(kind,frame);' in observer
    return fixture


def run_fixture(source):
    scratch = ROOT / 'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='radial-gesture-guard-', dir=scratch) as tmp:
        folder = Path(tmp)
        cpp = folder / 'fixture.cpp'
        cpp.write_text(source, encoding='utf-8')
        if os.name == 'nt':
            from test_default_side_crosshair import vc_environment

            env, compiler = vc_environment()
            dll = folder / 'fixture.dll'
            subprocess.run(
                [compiler, '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/Fe' + str(dll), str(cpp), '/link', '/machine:x86', '/NOIMPLIB',
                 '/EXPORT:Run=_Run@16'],
                cwd=folder, env=env, timeout=60, check=True,
            )
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            subprocess.run([str(runner), f'{dll},Run'], cwd=folder, timeout=30, check=True)
            report = (folder / 'gesture-guard-result.txt').read_text(encoding='ascii')
            print(report.strip())
            assert report.startswith('RADIAL_GESTURE_AIM_GUARD_PASS')
        else:
            exe = folder / 'fixture'
            subprocess.run(['g++', '-std=c++11', '-O2', '-fpermissive', '-w', str(cpp), '-o', str(exe)],
                           cwd=folder, timeout=60, check=True)
            subprocess.run([str(exe)], cwd=folder, timeout=30, check=True)


if __name__ == '__main__':
    run_fixture(fixture_source())
