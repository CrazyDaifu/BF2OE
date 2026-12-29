"""Source-level F-00 checks: engine clamps, fixed UI row and menu overlay contracts.

These tests do not build or run the game. They pin the reviewed F-00 behavior
against the registry/catalog/contracts and the stock BF2 1.5 bytes.
"""
from pathlib import Path
import gzip
import importlib.util
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
FIXED_NAME = 'COOP模式BOT数量可调最大255个'
FIELD = 'coop-bot-cap.enabled'


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def feature_relations():
    spec = importlib.util.spec_from_file_location('f00_feature_relations', ROOT / 'build-tools/feature_relations.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class F00Events(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_json(HOST / 'settings-registry.json')
        cls.contracts = read_json(HOST / 'feature-contracts.json')
        cls.catalog = read_json(HOST / 'current-catalog-definition.json')
        cls.project = read_json(HOST / 'project.json')
        cls.fields = {row['stableKey']: row for row in cls.registry['fields']}

    def test_fixed_host_only_field_and_counts(self):
        field = self.fields[FIELD]
        self.assertEqual(field['featureId'], 'coop-bot-cap')
        self.assertIs(field['default'], True)
        self.assertIs(field['persist'], True)
        self.assertEqual(field['type'], 'bool')
        self.assertEqual(field['nativeEncoding'], {'kind': 'host-only', 'offset': None, 'bytes': 0, 'member': None})
        self.assertEqual(field['currentProperty'], 'CoopBotCapEnabled')
        fixed = {row['key']: row['value'] for row in self.registry['fixedFeaturePolicy']['fields']}
        self.assertIs(fixed[FIELD], True)
        self.assertEqual(len(fixed), 11)
        self.assertEqual(self.registry['featurePredicates']['coop-bot-cap'], {'key': FIELD, 'eq': True})
        self.assertEqual(self.registry['counts'], {
            'inventoryRows': 94, 'extraDerivedRows': 4, 'allRows': 222,
            'persistedCanonicalKeys': 218, 'nativeConfigFields': 206,
            'nativeConfigMappedInventoryFields': 92, 'staticInventoryFields': 6,
            'hostOnlyPersistentFields': 11,
        })
        self.assertEqual(len(self.registry['fields']), 222)
        self.assertEqual(self.registry['runtimeAbi'], {'configVersion': 148, 'configBytes': 824, 'configWords': 206})
        self.assertEqual(self.project['SettingsKeys'], 218)

    def test_catalog_module_and_ui_row(self):
        modules = {m['Id']: m for m in self.catalog['Modules']}
        self.assertIn('coop-bot-cap', modules)
        self.assertEqual(modules['coop-bot-cap']['Name'], FIXED_NAME)
        rows = (HOST / 'FeatureUiRows.cs').read_text(encoding='utf-8-sig')
        row = next(line for line in rows.splitlines() if 'new FeatureUiRow("coop-bot-cap"' in line)
        self.assertIn('"'+FIXED_NAME+'"', row)
        self.assertIn('new[]{"coop-bot-cap","coop-bot-cap"}', row)
        self.assertIn('v=>v.CoopBotCapEnabled?1:0)', row)
        # The new fixed row is append-only: it must not shift existing row indexes.
        lines = rows.rstrip().splitlines()
        index = next(i for i, line in enumerate(lines) if line.startswith('new FeatureUiRow("coop-bot-cap"'))
        end = next(i for i in range(index + 1, len(lines)) if lines[i].strip() == '};')
        self.assertTrue(all(line.startswith('new FeatureUiRow(') for line in lines[index + 1:end]))
        # Every allowed module is covered by exactly the catalog plus the two host-only UI rows.
        allowed = set(modules) | {'audio-enhancement', 'smoke'}
        row_lines = [line for line in rows.splitlines() if line.startswith('new FeatureUiRow(')]
        modules_used = set()
        for line in row_lines:
            arrays = re.findall(r'new(?: string\[\]|\[\])\{([^}]+)\}', line)
            self.assertEqual(len(arrays), 2, line)
            modules_used.update(re.findall(r'"([^"]+)"', arrays[1]))
        self.assertEqual(modules_used, allowed)

    def test_workspace_prerequisite_group_and_localization(self):
        catalog = (HOST / 'MainForm.WorkspaceCatalog.cs').read_text(encoding='utf-8-sig')
        sections = catalog.split('WorkspaceFeatureKeys={', 1)[1].split('};', 1)[0]
        groups = [re.findall(r'"([^"]+)"|([A-Za-z_][\w]*)', group) for group in re.findall(r'new\[\]\{([^}]*)\}', sections)]
        prerequisites = [{a or b for a, b in group} for group in groups]
        self.assertIn({'large-address', 'coop-bot-cap'}, prerequisites)
        english = (HOST / 'Host/Localization/EnglishText.cs').read_text(encoding='utf-8-sig')
        self.assertIn('"'+FIXED_NAME+'"', english)
        self.assertIn('COOP bot count adjustable up to 255', english)
        self.assertIn('allowing the COOP BOT count slider to reach 255', english)

    def test_engine_clamps_match_stock_and_contracts(self):
        source = (ROOT / 'work/native/assemble.py').read_text(encoding='utf-8-sig')
        self.assertLess(source.index('conditional=[]'), source.index('F-00 COOP 255 BOT'))
        sites = [(0x2ceae, '83f8307e036a3058', '83f830eb036a3058'),
                 (0xc68ea, '83f8207e1a', '83f8407e1a'),
                 (0xc6924, '83fe405e7e1e', '83fe405eeb1e')]
        stock = gzip.decompress((ROOT / 'work/inputs/stock-bf2-150.gz').read_bytes())
        for offset, before, after in sites:
            self.assertIn(before, source)
            self.assertIn(after, source)
            self.assertEqual(stock[offset:offset + len(bytes.fromhex(before))], bytes.fromhex(before))
        self.assertIn("Group='coop-bot-cap'", source)
        group = self.contracts['Groups']['coop-bot-cap']
        self.assertEqual(group['Owners'], ['core'])
        self.assertIs(group['MandatoryInfrastructure'], True)
        self.assertIn('coop-bot-cap', self.contracts['FeatureIds'])
        self.assertEqual(set(self.contracts['FeatureIds']), {m['Id'] for m in self.catalog['Modules']})
        dispatch = next(row for row in self.registry['sharedDispatchExpressions'] if row['group'] == 'coop-bot-cap')
        self.assertEqual(dispatch['sourceExpression'], 'true')
        self.assertEqual(dispatch['currentCv90Expression'], 'true')
        self.assertIs(dispatch['mandatoryInfrastructure'], True)
        self.assertEqual(dispatch['declaredFeatureOwners'], ['core'])

    def test_resource_startup_owns_f00_menu_window(self):
        owners = {'crawl', 'real-equipment-drop', 'custom-kit', 'equipment-lifecycle', 'aim-mode-switch',
                  'modern-reload', 'ads-reload', 'mcx-chamber', 'slide', 'coop-bot-cap'}
        row = next(row for row in self.registry['sharedDispatchExpressions'] if row['group'] == 'resource-startup')
        self.assertEqual(set(row['declaredFeatureOwners']), owners)
        self.assertIn('s.CoopBotCapEnabled', row['sourceExpression'])
        self.assertEqual(row['sourceExpression'], row['fixedFeatureSourceExpression'])
        self.assertEqual(set(self.contracts['Groups']['resource-startup']['Owners']), owners)
        self.assertIn('coop-bot-cap', self.contracts['Groups']['resource-startup']['SharedReason'])

    def test_feature_relations_and_fixed_verifier_expectations(self):
        f = feature_relations()
        registry = f.read(HOST / 'settings-registry.json')
        contracts = f.read(HOST / 'feature-contracts.json')
        self.assertEqual(f.fixed_contracts(registry, contracts)['fields'], 11)
        result = f.check(ROOT)
        self.assertEqual(result['status'], 'PASS')
        self.assertEqual(result['fixedAvailability']['fields'], 11)
        self.assertEqual(result['reviewedHostOnlySettings'], 9)
        self.assertEqual(result['reviewedLayoutAppend'], 41)
        reduced = f.reviewed_smoke_host_additions(registry)
        self.assertNotIn(FIELD, {row['stableKey'] for row in reduced['fields']})
        self.assertEqual(f.layout_digest(reduced), f.read(ROOT / 'build-tools/feature-relations.json')['preservedLayoutSHA256'])
        verify = (ROOT / 'tests-unified/Verify494.cs').read_text(encoding='utf-8-sig')
        self.assertIn('fixedValues.Count==11', verify)
        self.assertIn('Equals(fixedValues["CoopBotCapEnabled"],true)', verify)
        relations_test = (ROOT / 'build-tools/test_feature_relations.py').read_text(encoding='utf-8-sig')
        self.assertIn("self.assertEqual(result['fields'],11)", relations_test)


if __name__ == '__main__':
    unittest.main(verbosity=2)
