"""Focused source/registry retirement checks; not game or ABI execution."""
from pathlib import Path
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native'
HOST = ROOT / 'work/bf2-native'

class TransitionRetirement(unittest.TestCase):
    def test_reserved_slots_preserve_layout(self):
        registry = json.loads((HOST / 'settings-registry.json').read_text(encoding='utf-8-sig'))
        slots = {s['offset']: s for s in registry['reservedNativeSlots']}
        for offset, name in [(488, 'reservedFirstPersonTransitionFadeThreshold'),
                             (492, 'reservedTransientPoseWindow')]:
            self.assertEqual((slots[offset]['bytes'], slots[offset]['member'], slots[offset]['value']),
                             (4, name, 0))
        properties = {f['currentProperty'] for f in registry['fields'] if 'currentProperty' in f}
        self.assertNotIn('FirstPersonTransitionFadeThresholdMs', properties)
        self.assertNotIn('TransientPoseWindowMs', properties)
        active = [f for f in registry['fields'] if f.get('stableKey') == 'first-person-transition.enabled']
        self.assertEqual(len(active), 1)
        self.assertEqual(active[0]['type'], 'bool')
        self.assertTrue(active[0]['persist'])
        self.assertEqual(active[0]['nativeEncoding']['kind'], 'static-patch-group')

    def test_reserved_slots_have_no_native_consumers(self):
        for path in NATIVE.rglob('*'):
            if path.suffix not in ('.h', '.hpp', '.cpp'):
                continue
            content = path.read_text(encoding='utf-8-sig')
            self.assertIsNone(re.search(r'(?:\.|->)\s*reserved(?:FirstPersonTransitionFadeThreshold|TransientPoseWindow)\b', content), str(path))

    def test_only_movement_loop_weight_path_admitted(self):
        runtime = (NATIVE / 'action_core/NativeTransitionRuntime.h').read_text(encoding='utf-8-sig')
        policy = (NATIVE / 'action_core/NativeTransitionWeightPolicy.h').read_text(encoding='utf-8-sig')
        self.assertIn('MovementTriggerAllowed(trigger)', runtime)
        self.assertIn('field<unsigned char>(bundle,0x2b)', runtime)
        self.assertIn('if(!NativeFirstPersonTransitionMode)return original;', runtime)
        self.assertIn('ListContains(in.context,instance)', runtime)
        self.assertIn('OrdinarySquareConsistent(nativeBase,nativeEffective)', policy)
        # Old generic history protection must not creep into the N1 sampler.
        for name in ('DeployProtected', 'FireProtected', 'TransientPose', 'FadeThreshold'):
            self.assertNotIn(name, runtime)
            self.assertNotIn(name, policy)

    def test_retired_fields_not_user_controls(self):
        module = (HOST / 'WeaponActionModule.cs').read_text(encoding='utf-8-sig')
        catalog = (HOST / 'MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
        movement = next(line for line in catalog.splitlines() if 'new[]{"mouse-fix"' in line)
        self.assertIn('"first-person-transition"', movement)
        for retired in ('FirstPersonTransitionFadeThreshold', 'TransientPoseWindow'):
            self.assertNotIn(retired, module + catalog)
        for old in ('FirstPersonTransitionRuntime.h', 'FirstPersonTransitionPolicy.h', 'TransientPoseRuntime.h'):
            self.assertFalse((NATIVE / 'action_core' / old).exists(), old)

if __name__ == '__main__':
    unittest.main(verbosity=2)
