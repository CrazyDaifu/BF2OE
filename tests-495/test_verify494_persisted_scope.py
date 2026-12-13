"""Source-only guard for Verify494's registry scope; does not execute C#/EXEs."""
from pathlib import Path
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def verify_scope(source):
    compact = re.sub(r'\s+', '', source)
    declaration = 'varpersistedBoolFields=registryFields.Where(field=>(bool)field["persist"]&&(string)field["type"]=="bool").ToArray();'
    if compact.count(declaration) != 1:
        raise ValueError('persisted bool scope must include the registry persist flag')
    scoped_loop = 'foreach(varfieldinpersistedBoolFields)if(!fixedValues.ContainsKey((string)field["currentProperty"]))'
    if compact.count(scoped_loop) != 2:
        raise ValueError('both snapshot and roundtrip optional assertions need persisted scope')
    if 'foreach(varfieldinregistryFields)if((string)field["type"]=="bool"' in compact:
        raise ValueError('unfiltered derived properties must not enter optional-off assertions')
    # Input writes/raw-state checks must continue to use the generator's stored Fields.
    if compact.count('T("SettingsRegistry").GetField("Fields",F).GetValue(null)') != 2:
        raise ValueError('raw input checks must retain the actual stored field registry')
    if compact.count('foreach(varpairinfixedValues)Check(') != 2:
        raise ValueError('fixed-six snapshot and roundtrip assertions must remain')


class PersistedScope(unittest.TestCase):
    def setUp(self):
        self.source = (ROOT / 'tests-unified/Verify494.cs').read_text(encoding='utf-8-sig')
        self.registry = json.loads((ROOT / 'work/bf2-native/settings-registry.json').read_text(encoding='utf-8-sig'))

    def test_both_real_verifier_scopes(self):
        verify_scope(self.source)

    def test_real_registry_keeps_every_optional_persistent_bool(self):
        fields = self.registry['fields']
        fixed = {row['key'] for row in self.registry['fixedFeaturePolicy']['fields']}
        selected = [row for row in fields if row['persist'] and row['type'] == 'bool' and row['stableKey'] not in fixed]
        self.assertTrue(selected)
        self.assertNotIn('Any', {row['currentProperty'] for row in selected})
        self.assertTrue(any(row['currentProperty'] == 'Any' and not row['persist'] for row in fields))
        for row in fields:
            self.assertEqual(row in selected, row['persist'] and row['type'] == 'bool' and row['stableKey'] not in fixed)
        self.assertIn('DynamicCrosshairEnabled', {row['currentProperty'] for row in selected})

    def test_mutation_missing_persist_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'persist flag'):
            verify_scope(self.source.replace('(bool)field["persist"]&&', ''))

    def test_mutation_one_loop_reverts_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'both snapshot and roundtrip'):
            verify_scope(self.source.replace('foreach(var field in persistedBoolFields)', 'foreach(var field in registryFields)', 1))


if __name__ == '__main__':
    unittest.main(verbosity=2)
