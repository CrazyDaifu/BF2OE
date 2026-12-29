"""Run the production long-R routing and native/custom inspect draw in an x86 fixture."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest

from test_reload_sound_references import function

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'
HERE = Path(__file__).resolve().parent

@unittest.skipUnless(sys.platform == 'win32', 'Windows x86 target fixture')
class InspectCandidates(unittest.TestCase):
    def test_long_r_routes_and_draws_once(self):
        runtime = (ROOT / 'work/native/runtime.cpp').read_text(encoding='utf-8')
        reload = (CORE / 'ModernReload.h').read_text(encoding='utf-8')
        native_root = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf-8')
        fixture = (HERE / 'inspect_candidates_fixture.cpp.in').read_text(encoding='utf-8')
        routes = runtime[runtime.index('enum InspectRoute {'):runtime.index('static const u32 inspect_request_ms')]
        gesture = reload[reload.index('enum ReloadKeyPhase {'):reload.index('static ActionOwnerSession reload_gesture_owner')]
        structures = runtime[runtime.index('struct InspectCandidate {'):runtime.index('static bool InspectSameSound(')]
        definitions = [
            'static void InspectClearRequest() {',
            'static bool InspectRequestLive() {',
            'static bool InspectQueue(void* actor,void* weapon,void* context,u32 now,InspectRoute route) {',
            'static void InspectClearPlayback() {',
            'static void InspectEndConfiguredPlayback(void* context) {',
            'static bool InspectPlaying(void* context) {',
            'static void InspectMaintainPlayback() {',
            'static void* inspect_idle_child(void* trigger) {',
            'static bool InspectSameSound(const WeaponProfile::SoundReference& first,const WeaponProfile::SoundReference& second) {',
            'static bool InspectConfiguredBundle(void* bundle) {',
            'static void* InspectConfiguredFactory(void* weapon,void* context) {',
            'static bool InspectConfiguredRevisionLive(const InspectPool& pool,void* weapon,void* context) {',
            'static u32 InspectConfiguredCandidates(void* weapon,void* context,InspectPool& pool) {',
            'static u32 InspectConfiguredPool(void* weapon,void* context,InspectPool& pool) {',
            'static bool InspectNativeBundlesValid(void* child) {',
            'static bool InspectNativeIdleAvailable(void* context) {',
            'static bool InspectConfiguredDispatch(void* context) {',
            'static bool inspect_dispatch(void* trigger,void* child,void* context) {',
            'static bool FindInspectNativePath(void* context,InspectNativePath& path) {',
            'static InspectRoute InspectRouteFor(void* weapon,void* context) {',
            'static void InspectFallback(void* context) {',
            'extern "C" bool __fastcall InspectIdle(void* trigger,void*,void* context) {',
        ]
        runtime_code = '\n'.join(function(runtime, signature) for signature in definitions)
        membership = function(native_root, 'static bool RootPlayedMember(void* context,void* bundle,void* instance,void*& actualTrigger){')
        reload_code = function(reload, 'static float ReloadKeyDecision(void* packet,void* actor,void* weapon,bool down,const actioninput::ButtonEdges& edges,float nativeR) {')
        fixture = fixture.replace('@@ROUTES@@', routes).replace('@@GESTURE@@', gesture)
        fixture = fixture.replace('@@FUNCTIONS@@', '\n'.join((membership, structures, runtime_code, reload_code)))

        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        with tempfile.TemporaryDirectory(prefix='inspect-candidates-', dir=ROOT / 'temp') as tmp:
            scratch = Path(tmp)
            cpp = scratch / 'fixture.cpp'
            dll = scratch / 'fixture.dll'
            cpp.write_text(fixture, encoding='utf-8')
            result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/I' + str(CORE), '/Fe' + str(dll), str(cpp), '/link', '/machine:x86',
                 '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=60,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            subprocess.run([str(runner), f'{dll},Run'], cwd=scratch, check=True, timeout=30)
            count, failure = (scratch / 'inspect-fixture.txt').read_text(encoding='ascii').split('\n', 1)
            self.assertEqual(failure.strip(), '')
            self.assertGreater(int(count), 32)
            print(f'Inspect routing and native/custom draws: {count} checks in an x86 fixture.')

if __name__ == '__main__':
    unittest.main(verbosity=2)
