"""FB-01/FB-03 source gates and x86 pure fixture.

The fixture extracts the production level predicates and temporary main-level
state helpers from the current headers. No game, build output or external
process beyond the temporary compiler output is used.
"""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


def text(relative):
    return (ROOT / relative).read_text(encoding='utf-8-sig')


def function(source, signature):
    if source.count(signature) != 1:
        raise ValueError('Unique production signature missing: ' + signature)
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def between(source, begin, end):
    start = source.index(begin)
    return source[start:source.index(end, start)]


class WeaponMultiZoomSideSource(unittest.TestCase):
    def test_root_reload_level_policy_and_pose_allowlist(self):
        root = text('work/native/action_core/NativeRootReloadPolicy.h')
        helper = function(root, 'static bool RootAimLevelAllowed(void* z)')
        self.assertIn('if(level<=1)return true;', helper)
        self.assertIn('if(RuntimeConfig.aimMode>1)return false;', helper)
        self.assertIn('return !bolt_template(z);', helper)
        # The four session/presentation entry points must use the policy,
        # not a bare >1 level test.
        self.assertEqual(root.count('RootAimLevelAllowed('), 5)  # helper + 4 callers
        self.assertIn('if(!ammo||!z||!RootAimLevelAllowed(z)||!ac', root)
        self.assertIn('zoom&&RootAimLevelAllowed(zoom)&&field<u8>(weapon,0x1cc)', root)
        self.assertIn('!zoom||!RootAimLevelAllowed(zoom)||!RootCurrentRig', root)
        self.assertIn('!RootAimLevelAllowed(zoom)||!AdsReloadEnabledFor(weapon)', root)
        # The full Root ADS pose gates now treat every main ADS level as aimed.
        for marker in (
            'root_cache.hasLastShownAim=output.level>0;',
            'root_cache.parkedHands&&level>0&&live',
            'mainLayers&&level>0&&state<=1',
            'field<u32>(zoom,0xc)>0&&DisplayMatrixEqual(pose,camera)',
            'root_cache.hasLastShownAim=level>0&&root_cache.valid;',
            'root_reload.exiting&&level>0&&',
            'if(level>0&&accepted&&!root_reload.exiting&&!side_temporary.active',
            '!mechanicalSide&&!mechanicalMain&&level>0&&!SideZoomLodNativeMainPoseCompatible',
            'live&&level>0&&!default_side.owns',
            'edgeEligible=live&&level>0&&',
            'splitParts=accepted&&level>0&&',
        ):
            self.assertIn(marker, root, marker)
        # Two-level event/input semantics stay untouched for multi-level guns.
        self.assertIn('zoom_level_count(zoom)==2', root)
        self.assertIn('field<u32>(temp,0x1c)-field<u32>(temp,0x18)!=8', root)

    def test_modern_reentry_event_accepts_promoted_level(self):
        modern = text('work/native/action_core/ModernReload.h')
        event = function(modern, 'static bool ReloadReentryEvent(void* zoom,u32 event)')
        self.assertIn('!RuntimeConfig.aimMode&&have_input&&raw_aim&&field<u32>(zoom,0xc)!=0', event)
        self.assertIn('ReloadReentrySession(reload_reentry_actor,reload_reentry_weapon)', event)
        # Modern ADS keep/guard logic remains level-agnostic and untouched.
        self.assertIn('int accepted=ReloadAcceptedZoomGuard(z);if(accepted>=0)return accepted!=0;', modern)
        self.assertIn('if(!field<u32>(zoom,0xc))return 0;', modern)

    def test_default_side_high_level_state_machine(self):
        side = text('work/native/action_core/DefaultSideInput.h')
        capability = function(side, 'static bool DefaultSideCapability(void* weapon,DefaultSideContract& out,bool dedicatedAlreadyRejected=false,bool allowHigherLevels=false)')
        self.assertIn('DefaultSideLevelEligible(level,RuntimeConfig.aimMode,allowHigherLevels)', capability)
        self.assertNotIn('DefaultSideConsumerZoom(z)>1', capability)
        self.assertIn('static bool DefaultSideAvailable(void* weapon){DefaultSideContract c;return DefaultSideCapability(weapon,c,true,true);}', side)
        # Level 0/1 remains the old path; higher levels need click/hold aim.
        self.assertIn('if(level<=1)return true;', side)
        self.assertIn('return allowHigherLevels&&aimMode<=1;', side)
        self.assertIn('if(!currentLevel&&default_side_main.mainLevel>1&&mainIdentity&&weapon){', side)
        self.assertIn('remembered->side=0;remembered->defaultSide=1;', side)
        self.assertIn('default_side.motion.side=false;', side)
        self.assertIn('if(!mainIdentity||!currentLevel)DefaultSideMainClear();', side)
        # Higher main level edge: save, lower to 1, pending entry/pending restore.
        self.assertIn('currentLevel>1&&DefaultSideLevelEligible(currentLevel,RuntimeConfig.aimMode,true)', side)
        self.assertIn('default_side_main.mainLevel=currentLevel;', side)
        self.assertIn('default_side_main.pendingEntry=true;', side)
        self.assertIn('default_side_main.pendingRestore=true;', side)
        self.assertIn('if(default_side_main.pendingEntry&&default_side_main.mainLevel>1&&currentLevel>1){', side)
        self.assertIn('if(!default_side.motion.side)DefaultSideEnterSide(weapon,trackingNative);', side)
        self.assertIn('else DefaultSideExitSide(weapon);', side)
        self.assertIn('if(!default_side.motion.side&&default_side_main.mainLevel>1)default_side_main.pendingRestore=true;', side)
        self.assertIn('!ReloadReentrySession(actor,weapon)&&!playing_reload(context)', side)
        self.assertIn('DefaultSideSavedMainLevel(weapon,saved)', side)
        self.assertIn('DefaultSideSetMainLevel(weapon,sideZoom,saved)', side)
        # Existing level-1 side visual/HUD/FOV path stays strict.
        self.assertIn('if(!z||field<u32>(z,0xc)>1){DefaultSideRestoreNativeZoom(z!=0);return false;}', side)
        self.assertIn('if(DefaultSideConsumerZoom(z)>1)return false;', side)
        self.assertIn('return z&&DefaultSideConsumerZoom(z)==1&&default_side.motion.side;', side)
        # Generic SIDE FOV: multi-level inherited/unconfigured uses hip FOV.
        mapfov = function(side, 'static bool DefaultSideMapFov(void* player,float& target,float& duration)')
        self.assertIn('DefaultSideMultiLevelHipFov(configured,zoom_level_count(z))', mapfov)
        self.assertIn('mapped=PlayerFovAccess::resolveNativeFov(p,0);', mapfov)
        self.assertIn('AimProfileSideFov(default_side.weapon,native,mapped)', mapfov)
        # Helpers exposed for the lead/parallel WeaponMultiZoom integration.
        for helper in (
            'static bool DefaultSideSavedMainLevel(void* weapon,u32& level){',
            'static bool DefaultSideTemporaryMainActive(){',
            'static bool DefaultSideEntryPending(void* actor,void* weapon){',
            'static bool DefaultSideLevelEligible(u32 level,u32 aimMode,bool allowHigherLevels){',
            'static bool DefaultSideMultiLevelHipFov(u32 configured,u32 levelCount){',
        ):
            self.assertIn(helper, side, helper)
        # FB-04 bridge: pending entry is announced before SIDE motion commits,
        # but only at the committed level-1 downgrade and with live identity.
        bridge = function(side, 'static bool DefaultSideEntryPending(void* actor,void* weapon)')
        self.assertIn('default_side_main.pendingEntry', bridge)
        self.assertIn('field<u32>(z,0xc)==1', bridge)

    def test_hud_action14_and_untouched_contracts(self):
        hud = text('work/native/action_core/AimModeHud.h')
        self.assertIn('if(!aim_mode_input_allowed(actor,weapon,packet))return native;', hud)
        self.assertIn('if(!aim_mode_capability(weapon,contract)&&!DefaultSideAvailable(weapon))return native;', hud)
        # The engine's effective HUD availability now consults the high-level
        # admitted capability; the native input test still owns its edge.
        side = text('work/native/action_core/DefaultSideInput.h')
        self.assertIn('DefaultSideCapability(weapon,c,true,true)', side)
        # Crosshair/INI semantics and thermal toggle are outside this patch.
        parser = text('work/native/action_core/WeaponProfileParser.h')
        self.assertIn('An explicit blank HUD line hides SIDE. Omitting the command keeps the native choice.', parser)
        runtime = text('work/native/runtime.cpp')
        for unchanged in ('ThermalToggleAttempt', 'Hud.crosshair.side'):
            self.assertIn(unchanged, runtime + parser)

    def test_lead_integration_points_when_present(self):
        """The file boundary leaves WeaponMultiZoom.h/runtime.cpp integration to
        lead/parallel work. Once present, enforce the two required hooks rather
        than silently testing only the pure helpers."""
        header = text('work/native/action_core/WeaponMultiZoom.h')
        if 'DefaultSideSavedMainLevel' not in header:
            self.skipTest('WeaponMultiZoom integration patch (lead/parallel) not applied yet')
        self.assertIn('if(DefaultSideTemporaryMainActive())return false;', header)
        self.assertIn('const bool temporarySideMain=DefaultSideSavedMainLevel(weapon,savedSideMain)&&savedSideMain>0&&savedSideMain<count;', header)
        self.assertIn('if(!temporarySideMain&&level&&count>=3&&!side&&entry&&preferredMain>1&&preferredMain<count)', header)
        self.assertIn('if(!temporarySideMain&&remembered>1&&remembered<count)WeaponMultiZoomSetLevel', header)
        self.assertIn('if(temporarySideMain&&entry)entry->mainLevel=savedSideMain;', header)
        runtime = text('work/native/runtime.cpp')
        if 'DefaultSideEntryPending' in runtime:
            self.assertIn('DefaultSideEntryPending(actor,weapon)', runtime)


@unittest.skipUnless(os.name == 'nt', 'Windows x86 target fixture')
class WeaponMultiZoomSideFixture(unittest.TestCase):
    def test_extracted_level_and_state_helpers(self):
        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        root = text('work/native/action_core/NativeRootReloadPolicy.h')
        side = text('work/native/action_core/DefaultSideInput.h')
        fixture = Path(__file__).with_name('weapon_multi_zoom_side_fixture.cpp').read_text(encoding='utf-8')
        replacements = {
            '@@ROOT_AIM_LEVEL@@': function(root, 'static bool RootAimLevelAllowed(void* z)'),
            '@@SIDE_LEVEL@@': function(side, 'static bool DefaultSideLevelEligible(u32 level,u32 aimMode,bool allowHigherLevels)'),
            '@@SIDE_FOV_POLICY@@': function(side, 'static bool DefaultSideMultiLevelHipFov(u32 configured,u32 levelCount)'),
            '@@SIDE_MAIN_STATE@@': between(side, 'struct DefaultSideMainState', 'static bool DefaultSideSetMainLevel'),
        }
        for marker, replacement in replacements.items():
            self.assertEqual(fixture.count(marker), 1)
            fixture = fixture.replace(marker, replacement)
        scratch = ROOT / 'temp'
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='weapon-multi-zoom-side-', dir=scratch) as tmp:
            tmp = Path(tmp)
            cpp = tmp / 'fixture.cpp'
            dll = tmp / 'fixture.dll'
            cpp.write_text(fixture, encoding='utf-8')
            compile_result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/Fe' + str(dll), str(cpp),
                 '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                cwd=tmp, capture_output=True, text=True, errors='replace', timeout=90)
            self.assertEqual(compile_result.returncode, 0, compile_result.stdout + compile_result.stderr)
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            result = subprocess.run([str(runner), f'{dll},Run'], cwd=tmp, timeout=30)
            report = tmp / 'weapon-multi-zoom-side-fixture.txt'
            self.assertTrue(report.is_file())
            count, failure = report.read_text(encoding='ascii').splitlines()
            self.assertEqual(failure, '')
            self.assertEqual(result.returncode, 0)
            self.assertGreater(int(count), 35)
            print(f'Weapon multi-zoom side/level: {count} checks in an x86 fixture.')


if __name__ == '__main__':
    unittest.main(verbosity=2)
