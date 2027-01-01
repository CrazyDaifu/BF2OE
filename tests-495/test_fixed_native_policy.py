"""Fixed native-policy regression: no product/Windows EXE is built or run.

Actual production headers/functions execute against explicit host-side engine
mocks; pointer/calling-convention adapters do not establish Windows ABI or game QA.
"""
from pathlib import Path
import ctypes
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native'
CORE = NATIVE / 'action_core'
HERE = Path(__file__).resolve().parent


def function(source, signature):
    """Copy one uniquely named production body without rewriting its logic."""
    if source.count(signature) != 1:
        raise ValueError('Unique production signature missing: ' + signature)
    begin = source.index(signature)
    opening = source.index('{', begin)
    depth = 0
    for i in range(opening, len(source)):
        if source[i] == '{':
            depth += 1
        elif source[i] == '}':
            depth -= 1
            if depth == 0:
                return source[begin:i + 1]
    raise ValueError('Unclosed production function: ' + signature)


class FixedNativeStructure(unittest.TestCase):
    def test_retired_switches_do_not_control_native_behaviour(self):
        for path in [NATIVE / 'runtime.cpp', *CORE.glob('*.h'), NATIVE / 'custom_kit_p349/UnifiedMcxResource.hpp']:
            source = path.read_text(encoding='utf-8-sig')
            hits = [line.strip() for line in source.splitlines()
                    if re.search(r'RuntimeConfig\.(?:mouseFix|proneReload|fireAdsEnabled|fineRpm|aimModeSwitch)\b', line)]
            with self.subTest(file=path.name):
                expected = ['FireAimGateSnapshot.flags=(RuntimeConfig.fireAdsEnabled?1:0)|(raw_aim?2:0)|(have_input?4:0);'] if path.name == 'FireAimGate.h' else []
                self.assertEqual(hits, expected)

    def test_side_remains_input_and_resource_scoped(self):
        runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        dispatch = function(runtime, 'static void AimModeSwitchInput(void* ring,void* packet,void* actor) {')
        self.assertIn('if(!ring||!packet||!actor||field<u32>(ring,0x38))', dispatch)
        blocked = dispatch[dispatch.index('if(!ring||'):dispatch.index('if(!aim_mode_switch_state.checked)')]
        for guard in ('aim_mode_cancel_deferred()', 'McxM3CancelGestures(', 'DefaultSideReset()', 'aim_mode_switch_state.down=down;return;'):
            self.assertIn(guard, blocked)
        self.assertIn('const bool authored=AuthoredAimCurrent(weapon,liveContext);', dispatch)
        self.assertIn('if((!authored&&!WeaponProfileAimEnabled(weapon,liveContext))||!aim_mode_switch_state.trigger||!aim_mode_switch_state.context)', dispatch)
        self.assertIn('aim_mode_switch_state.authored={};', blocked)
        self.assertIn('if(!zoom||field<u32>(zoom,0xc)==0)', dispatch)
        self.assertIn('if(!aim_mode_input_allowed(actor,weapon,packet))', dispatch)
        self.assertIn('bool edge=down&&!aim_mode_switch_state.down;', dispatch)
        slide = (CORE / 'SlideSidePresentation.h').read_text(encoding='utf-8-sig')
        self.assertNotIn('SlideSideManualDisabled', runtime + slide)
        self.assertIn('bool presentationOnly=profileIndex>=0;', slide)
        self.assertIn('if(!DefaultSideSlideContract(w,reference))return;', slide)
        self.assertIn('!RuntimeConfig.slideEnabled', slide)
        self.assertIn('if(!c||EquipmentReloadBlockedFor(a,w)||playing_reload(c))return;', slide)
        side = (CORE / 'DefaultSideInput.h').read_text(encoding='utf-8-sig')
        self.assertNotIn('McxProfileRejectedWeapon', side)
        for guard in ('if(default_side.presentationOnly&&!RuntimeConfig.slideEnabled)return false;', '!NativeIdentityLive(default_side.owner.actor,a)', 'if(!DefaultSideCapability(weapon,contract,true))'):
            self.assertIn(guard, side)
        # FB-03 moved the manual SIDE enter/exit into named helpers; the edge
        # still consumes SlideSideDefaultUserEdge and only toggles the
        # presentation state (never a native/global mode).
        enter=side[side.index('static void DefaultSideEnterSide(void* weapon,bool trackingNative){'):]
        enter=enter[:enter.index('\n}')]
        leave=side[side.index('static void DefaultSideExitSide(void* weapon){'):]
        leave=leave[:leave.index('\n}')]
        self.assertIn('SlideSideDefaultUserEdge();', enter)
        self.assertIn('default_side.motion.side=true;', enter)
        self.assertIn('SlideSideDefaultUserEdge();', leave)
        self.assertIn('default_side.motion.side=false;', leave)
        self.assertRegex(side,r'if\(edge\)\{[^{}]*if\(!default_side\.motion\.side\)DefaultSideEnterSide\(weapon,trackingNative\);\s*else DefaultSideExitSide\(weapon\);')

    def test_n1_and_unrelated_mouse_policy_remain_optional(self):
        transition = (CORE / 'NativeTransitionRuntime.h').read_text(encoding='utf-8-sig')
        self.assertIn('if(!NativeFirstPersonTransitionMode)return original;', transition)
        runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        self.assertIn('if(!RuntimeConfig.adsMouseMode) return native;', runtime)


class FixedNativeProductionFixture(unittest.TestCase):
    def test_actual_production_policy_with_both_legacy_slot_values(self):
        if sys.platform not in ('linux', 'darwin'):
            self.skipTest('POSIX shared-library fixture')
        compiler = shlex.split(os.environ.get('CXX', 'c++'))
        if not compiler or not shutil.which(compiler[0]):
            raise RuntimeError('CXX or c++ compiler required for production-policy fixture')
        runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        resource = (NATIVE / 'custom_kit_p349/UnifiedMcxResource.hpp').read_text(encoding='utf-8-sig')
        fixture = (HERE / 'fixed_native_policy_fixture.cpp.in').read_text(encoding='utf-8')
        start, end = runtime.index('struct FineRpmEntry {'), runtime.index('extern "C" u32 __cdecl FineRpmInterval')
        fixture = fixture.replace('@@FINE_RPM_PRODUCTION@@', runtime[start:end] + function(runtime, 'extern "C" u32 __cdecl FineRpmInterval(void* fire)'))
        fixture = fixture.replace('@@PRONE_RELOAD_PRODUCTION@@', function(runtime, 'extern "C" void __fastcall ProneReloadPose(void* context,void*,u32 pose)'))
        fixture = fixture.replace('@@RESOURCE_REQUEST_PRODUCTION@@', function(resource, 'static bool UnifiedMcxResourceGraphPath(const char* path)'))
        with tempfile.TemporaryDirectory(prefix='bf2oe-fixed-native-',dir=ROOT/'temp') as directory:
            cpp = Path(directory) / 'fixture.cpp'
            library = Path(directory) / ('fixture.dylib' if sys.platform == 'darwin' else 'fixture.so')
            cpp.write_text(fixture, encoding='utf-8')
            cmd = compiler + ['-std=c++11', '-O2', '-fpermissive', '-fno-strict-aliasing', '-fPIC', '-dynamiclib' if sys.platform == 'darwin' else '-shared', '-I', str(CORE), str(cpp), '-o', str(library)]
            result = subprocess.run(cmd, text=True, capture_output=True, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            native = ctypes.CDLL(str(library))
            native.fixed_native_run.restype = ctypes.c_int
            native.fixed_native_error.restype = ctypes.c_char_p
            count = native.fixed_native_run()
            self.assertGreater(count, 3600, native.fixed_native_error().decode('utf-8'))
            print(f'Fixed native production checks={count}; legacy slots 0 and 1; synthetic engine, not game/Windows ABI.')


if __name__ == '__main__':
    unittest.main(verbosity=2)
