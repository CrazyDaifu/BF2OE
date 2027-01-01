"""R188S4 wheel step options: policy fixture, event/HUD wiring and config fields."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native'
HEADER_PATH = NATIVE / 'action_core/WeaponMultiZoom.h'
POLICY_PATH = NATIVE / 'action_core/WeaponMultiZoomPolicy.h'
CONFIG_PATH = NATIVE / 'runtime_config.generated.hpp'
FIXTURE = Path(__file__).with_name('weapon_multi_zoom_policy_fixture.cpp')
EVENT_SIGNATURE = 'extern "C" void __fastcall WeaponMultiZoomWheelEvent(void* queue,void*,void* event)'
HUD_SIGNATURE = 'extern "C" bool __fastcall WeaponMultiZoomHudAction(void* packet,void*,u32 action)'


def text(path):
    return path.read_text(encoding='utf-8-sig')


def function_body(source, signature):
    """Return the brace-balanced body of one C/C++ function definition."""
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == '{':
            depth += 1
        elif source[index] == '}':
            depth -= 1
            if depth == 0:
                return source[brace + 1:index]
    raise AssertionError('unbalanced braces after ' + signature)


class WheelOptionsSource(unittest.TestCase):
    def setUp(self):
        self.header = text(HEADER_PATH)
        self.policy = text(POLICY_PATH)
        self.config = text(CONFIG_PATH)
        self.event = function_body(self.header, EVENT_SIGNATURE)
        self.hud = function_body(self.header, HUD_SIGNATURE)

    def test_policy_api_surface(self):
        for marker in (
            'static constexpr unsigned WheelStepWaitMinimumMs = 0;',
            'static constexpr unsigned WheelStepWaitMaximumMs = 5000;',
            'static constexpr unsigned DefaultWheelStepWaitMs = 300;',
            'static constexpr unsigned WheelTravelCapNotches = 40;',
            'inline unsigned wheel_step_wait_ms(unsigned configured)',
            'inline bool wheel_cooldown_active(unsigned now, unsigned lastStep, unsigned waitMs)',
            'inline int wheel_travel_accumulate(int travel, int delta, unsigned threshold, bool discardExcess)',
            'inline int wheel_step_consume(int travel, unsigned threshold, bool discardExcess)',
            'return configured <= WheelStepWaitMaximumMs ? configured : DefaultWheelStepWaitMs;',
            'return waitMs && (unsigned)(now - lastStep) < waitMs;',
            '? (int)(threshold * WheelNotchUnits) * 2',
            ': (int)(WheelTravelCapNotches * WheelNotchUnits);',
        ):
            self.assertIn(marker, self.policy)
        # The old three-argument accumulate contract and the always-discard
        # behavior are gone: callers must pass the discard option explicitly.
        self.assertNotIn('inline int wheel_travel_accumulate(int travel, int delta, unsigned threshold)',
                         self.policy)
        self.assertNotIn('a step always discards\n// the remainder of the gesture', self.policy)
        self.assertNotIn('WheelStepWaitMaximumMs = 5001', self.policy)

    def test_event_wrapper_order_and_cooldown_drop(self):
        event = self.event
        # 1. The original enqueue always runs first with the original arguments.
        self.assertLess(event.index('engine<Enqueue>(0x6ae4c0)(queue,event);'),
                        event.index('if(type!=8u)return;'))
        # 2. Only wheel events proceed; custom-kit-zeroed events clear the whole state.
        self.assertLess(event.index('if(type!=8u)return;'),
                        event.index('if(!delta) {'))
        self.assertLess(event.index('if(!delta) {'),
                        event.index('if(!WeaponMultiZoomActive()||!WeaponMultiZoomKeyDown()) {'))
        delta_start = event.index('if(!delta) {')
        delta_end = event.index('if(!WeaponMultiZoomActive()||!WeaponMultiZoomKeyDown()) {')
        delta_block = event[delta_start:delta_end]
        for marker in ('weapon_multi_zoom_wheel_travel=0;',
                       'weapon_multi_zoom_wheel_stepped=false;',
                       'weapon_multi_zoom_wheel_step_ms=0;'):
            self.assertIn(marker, delta_block)
        # 3. Feature inactive or V not held clears travel, stepped and the step time.
        inactive_start = event.index('if(!WeaponMultiZoomActive()||!WeaponMultiZoomKeyDown()) {')
        inactive_end = event.index('const u32 now=clock_ms();')
        inactive_block = event[inactive_start:inactive_end]
        for marker in ('weapon_multi_zoom_wheel_travel=0;',
                       'weapon_multi_zoom_wheel_stepped=false;',
                       'weapon_multi_zoom_wheel_step_ms=0;'):
            self.assertIn(marker, inactive_block)
        # 4./5. Options are read after the clock, then the discard branch gates on
        # the fixed cooldown before the gesture window and before accumulate.
        now = event.index('const u32 now=clock_ms();')
        discard = event.index('const bool discard=RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;')
        wait = event.index('const unsigned wait=bf2oe_weapon_zoom::wheel_step_wait_ms(')
        wait_field = event.index('RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);')
        branch = event.index('if(discard) {')
        cooldown = event.index(
            'bf2oe_weapon_zoom::wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)')
        reset = event.index('if(weapon_multi_zoom_wheel_stepped) {', cooldown)
        expiry = event.index(
            'bf2oe_weapon_zoom::wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms)', reset)
        mixed_start = event.index('} else {', expiry)
        refresh = event.index('weapon_multi_zoom_wheel_last_ms=now;')
        accumulate = event.index('weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_travel_accumulate(')
        ordered = (now, discard, wait, wait_field, branch, cooldown, reset, expiry,
                   mixed_start, refresh, accumulate)
        self.assertEqual(ordered, tuple(sorted(ordered)),
                         'event order: now -> discard/wait -> cooldown drop -> expiry -> refresh -> accumulate')
        # Cooldown drop: clears travel and returns without refreshing last_ms or step_ms.
        drop = event[cooldown:reset]
        self.assertIn('weapon_multi_zoom_wheel_travel=0;', drop)
        self.assertIn('return;', drop)
        self.assertNotIn('last_ms=now', drop)
        self.assertNotIn('step_ms=now', drop)
        self.assertNotIn('step_ms=0', drop)
        # A step whose cooldown elapsed releases the latch and clears the step time.
        reset_end = event.index('}', reset) + 1
        reset_block = event[reset:reset_end]
        self.assertIn('weapon_multi_zoom_wheel_stepped=false;', reset_block)
        self.assertIn('weapon_multi_zoom_wheel_step_ms=0;', reset_block)
        self.assertNotIn('return;', reset_block)
        self.assertNotIn('weapon_multi_zoom_wheel_travel=0;', reset_block)
        # The 300 ms window only clears residual travel while not in cooldown.
        self.assertIn('if(weapon_multi_zoom_wheel_stepped&&\n'
                      '           bf2oe_weapon_zoom::wheel_cooldown_active(', event)
        expiry_block = event[expiry:mixed_start]
        self.assertIn('weapon_multi_zoom_wheel_travel=0;', expiry_block)
        self.assertNotIn('stepped=false', expiry_block)
        # Carry mode: latch cleared, wait ignored, no gesture expiry, no discarding.
        mixed = event[mixed_start:refresh]
        for marker in ('weapon_multi_zoom_wheel_stepped=false;',
                       'weapon_multi_zoom_wheel_step_ms=0;'):
            self.assertIn(marker, mixed)
        for marker in ('wheel_gesture_expired', 'wheel_cooldown_active',
                       'wheel_step_consume', 'wheel_step_wait_ms'):
            self.assertNotIn(marker, mixed)
        self.assertIn('weapon_multi_zoom_wheel_travel,delta,threshold,discard);', event)
        self.assertEqual(event.count('wheel_gesture_expired'), 1)
        self.assertEqual(event.count('weapon_multi_zoom_wheel_last_ms=now;'), 1)
        self.assertEqual(event.count('weapon_multi_zoom_wheel_step_ms=now;'), 0)

    def test_event_has_no_old_one_step_per_gesture_logic(self):
        event = self.event
        # The old wrapper armed an unconditional "stepped -> travel=0; return"
        # latch; stepping is now only armed by the HUD and bounded by the cooldown.
        self.assertNotIn('// One gesture may produce one step', self.header)
        self.assertNotIn('One gesture may produce one step', event)
        self.assertNotIn('produces at most one step; the remainder is discarded', self.header)
        self.assertNotIn('weapon_multi_zoom_wheel_stepped=true;', event)
        self.assertEqual(event.count('if(weapon_multi_zoom_wheel_stepped) {'), 1)
        old_drop = event.index('if(weapon_multi_zoom_wheel_stepped) {')
        self.assertNotIn('return;', event[old_drop:old_drop + 160])
        self.assertNotIn('weapon_multi_zoom_wheel_travel=0;', event[old_drop:old_drop + 160])
        self.assertNotIn('wheel_cooldown_active(now,weapon_multi_zoom_wheel_last_ms', self.header)

    def test_hud_reset_branches_clear_step_time(self):
        hud = self.hud
        for start_marker, end_marker in (
            ('if(!WeaponMultiZoomActive()) {', 'return raw;'),
            ('if(!WeaponMultiZoomKeyDown()) {', 'return swallow?false:raw;'),
            ('if(!zoom||!field<u32>(zoom,0xc)||WeaponMultiZoomCurrentSide(weapon)) {', 'return false;'),
        ):
            start = hud.index(start_marker)
            end = hud.index(end_marker, start)
            block = hud[start:end]
            for marker in ('weapon_multi_zoom_wheel_travel=0;',
                           'weapon_multi_zoom_wheel_stepped=false;',
                           'weapon_multi_zoom_wheel_step_ms=0;'):
                self.assertIn(marker, block, start_marker)

    def test_hud_discard_wait_and_consume_wiring(self):
        hud = self.hud
        guard = hud.index('if(!weapon_multi_zoom_wheel_travel&&!weapon_multi_zoom_wheel_stepped)return false;')
        now = hud.index('const u32 now=clock_ms();')
        discard = hud.index('const bool discard=RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;')
        wait = hud.index('const unsigned wait=bf2oe_weapon_zoom::wheel_step_wait_ms(')
        wait_field = hud.index('RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);')
        branch = hud.index('if(discard) {', now)
        cooldown_guard = hud.index('if(weapon_multi_zoom_wheel_stepped&&', branch)
        cooldown = hud.index(
            '!bf2oe_weapon_zoom::wheel_cooldown_active(now,weapon_multi_zoom_wheel_step_ms,wait)',
            cooldown_guard)
        expiry_guard = hud.index('if(!weapon_multi_zoom_wheel_stepped&&', cooldown)
        expiry = hud.index(
            'bf2oe_weapon_zoom::wheel_gesture_expired(now,weapon_multi_zoom_wheel_last_ms)', expiry_guard)
        mixed_start = hud.index('} else {', expiry)
        early = hud.index('if(weapon_multi_zoom_wheel_stepped) {', mixed_start)
        travel_guard = hud.index('if(!weapon_multi_zoom_wheel_travel) return false;', early)
        ready = hud.index('bf2oe_weapon_zoom::wheel_ready(weapon_multi_zoom_wheel_travel,threshold,direction)',
                          travel_guard)
        pending = hud.index('if(weapon_multi_zoom_pending.direction==0) {', ready)
        consume = hud.index('weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_step_consume(', pending)
        arm = hud.index('if(discard) {', consume)
        step_true = hud.index('weapon_multi_zoom_wheel_stepped=true;', arm)
        step_now = hud.index('weapon_multi_zoom_wheel_step_ms=now;', step_true)
        ordered = (guard, now, discard, wait, wait_field, branch, cooldown_guard, cooldown,
                   expiry_guard, expiry, mixed_start, early, travel_guard, ready, pending,
                   consume, arm, step_true, step_now)
        self.assertEqual(ordered, tuple(sorted(ordered)),
                         'HUD order: options -> latch release/expiry -> stepper guard -> ready -> '
                         'pending -> consume -> arm cooldown')
        # Expired cooldown releases the latch and clears the stored step time.
        release = hud[cooldown_guard:expiry_guard]
        self.assertIn('!bf2oe_weapon_zoom::wheel_cooldown_active(', release)
        self.assertIn('weapon_multi_zoom_wheel_stepped=false;', release)
        self.assertIn('weapon_multi_zoom_wheel_step_ms=0;', release)
        # Sub-threshold travel is only expired while the latch is released.
        expiry_block = hud[expiry_guard:mixed_start]
        self.assertIn('weapon_multi_zoom_wheel_travel=0;', expiry_block)
        self.assertNotIn('stepped=false', expiry_block)
        # Carry mode clears the latch, ignores the wait and never expires travel.
        mixed = hud[mixed_start:early]
        for marker in ('weapon_multi_zoom_wheel_stepped=false;',
                       'weapon_multi_zoom_wheel_step_ms=0;'):
            self.assertIn(marker, mixed)
        for marker in ('wheel_gesture_expired', 'wheel_cooldown_active',
                       'wheel_step_consume', 'wheel_step_wait_ms'):
            self.assertNotIn(marker, mixed)
        # While the cooldown is active the HUD clears travel and swallows the pulse.
        early_block = hud[early:travel_guard]
        self.assertIn('weapon_multi_zoom_wheel_travel=0;', early_block)
        self.assertIn('return false;', early_block)
        # Pending registration: the travel is consumed by wheel_step_consume, not
        # zeroed; the cooldown starts only when this HUD call really queues a step.
        pending_block = hud[pending:arm]
        self.assertIn('weapon_multi_zoom_pending.direction=direction;', pending_block)
        self.assertIn('weapon_multi_zoom_wheel_travel=bf2oe_weapon_zoom::wheel_step_consume(', pending_block)
        self.assertIn('weapon_multi_zoom_wheel_travel,threshold,discard);', hud)
        self.assertNotIn('weapon_multi_zoom_wheel_travel=0;', pending_block)
        self.assertNotIn('weapon_multi_zoom_wheel_stepped=true;', pending_block)
        arm_block = hud[arm:arm + 320]
        self.assertIn('weapon_multi_zoom_wheel_stepped=true;', arm_block)
        self.assertIn('weapon_multi_zoom_wheel_step_ms=now;', arm_block)
        self.assertEqual(hud.count('weapon_multi_zoom_wheel_stepped=true;'), 1)
        self.assertEqual(hud.count('weapon_multi_zoom_wheel_step_ms=now;'), 1)
        self.assertEqual(hud.count('wheel_gesture_expired'), 1)
        self.assertEqual(hud.count('wheel_step_consume'), 1)
        # Neither path keeps the old unconditional discard-on-step.
        self.assertNotIn('weapon_multi_zoom_wheel_travel=0;\n            '
                         'weapon_multi_zoom_wheel_stepped=true;', hud)

    def test_runtime_config_field_names(self):
        for field in ('WeaponMultiZoomWheelDiscardExcess', 'WeaponMultiZoomWheelStepWaitMs'):
            self.assertIn('RuntimeConfig.' + field, self.event, field)
            self.assertIn('RuntimeConfig.' + field, self.hud, field)
            self.assertIn(field, self.config, field)
        self.assertIn('RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;', self.event)
        self.assertIn('RuntimeConfig.WeaponMultiZoomWheelDiscardExcess!=0;', self.hud)
        self.assertIn('RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);', self.event)
        self.assertIn('RuntimeConfig.WeaponMultiZoomWheelStepWaitMs);', self.hud)


@unittest.skipUnless(os.name == 'nt', 'Windows x86 target fixture')
class WheelOptionsPolicyFixture(unittest.TestCase):
    def test_policy_fixture(self):
        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        scratch_root = ROOT / 'temp'
        scratch_root.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='r188s4-wheel-', dir=scratch_root) as tmp:
            scratch = Path(tmp)
            dll = scratch / 'fixture.dll'
            compile_result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/EHsc', '/utf-8', '/MT', '/std:c++14',
                 '/I' + str(NATIVE / 'action_core'), '/Fe' + str(dll), str(FIXTURE),
                 '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=120)
            self.assertEqual(compile_result.returncode, 0,
                             compile_result.stdout + compile_result.stderr)
            runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
            result = subprocess.run([str(runner), f'{dll},Run'], cwd=scratch, timeout=60)
            report = (scratch / 'weapon-multi-zoom-fixture.txt').read_text(encoding='ascii').splitlines()
            self.assertEqual(len(report), 2, report)
            count, failure = report
            self.assertEqual(failure, '')
            self.assertEqual(result.returncode, 0)
            self.assertGreaterEqual(int(count), 100)
            print(f'R188S4 wheel options policy: {count} checks in an x86 fixture.')


if __name__ == '__main__':
    unittest.main(verbosity=2)
