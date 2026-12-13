"""Cross-platform source/registry regression. No generator, host or EXE runs.

The separate Linux runner exercises the unchanged production SideZoomLod.h
against synthetic engine/identity adapters; these checks remain pure Python.
"""
from pathlib import Path
import ast
import copy
import gzip
import itertools
import json
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
NATIVE = ROOT / 'work/native'
GROUP = 'zoom-lod-shared'
SITE_VA = 0x8F59FC
SITE_RAW = 5194236


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def evaluate(expression, values):
    """Read only Boolean literals/property/AND/OR expressions, never code."""
    tree = ast.parse(expression.replace('||', ' or ').replace('&&', ' and '), mode='eval')
    def visit(node):
        if isinstance(node, ast.Expression):
            return visit(node.body)
        if isinstance(node, ast.Name) and node.id in ('true', 'false'):
            return node.id == 'true'
        if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name) and node.value.id == 's':
            return values[node.attr]
        if isinstance(node, ast.BoolOp):
            items = [visit(item) for item in node.values]
            if isinstance(node.op, ast.Or):
                return any(items)
            if isinstance(node.op, ast.And):
                return all(items)
        raise ValueError('Unsupported shared LOD expression')
    return visit(tree)


def production_owner_completion_loop():
    # Execute only this parsed dictionary ownership loop on synthetic inputs.
    # Importing/running build_current_native.py would build an EXE: prohibited.
    tree = ast.parse((ROOT / 'work/build_current_native.py').read_text(encoding='utf-8-sig'))
    matches = [node for node in tree.body if isinstance(node, ast.For)
               and isinstance(node.target, ast.Name) and node.target.id == 'p'
               and isinstance(node.iter, ast.Name) and node.iter.id == 'conditional']
    if len(matches) != 1:
        raise ValueError('Unique conditional ownership completion loop missing')
    return compile(ast.Module(body=matches, type_ignores=[]), '<production-owner-completion>', 'exec')


class LodSharedDependency(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_json(HOST / 'settings-registry.json')
        cls.rows = {row['group']: row for row in cls.registry['sharedDispatchExpressions']}
        cls.contracts = read_json(HOST / 'feature-contracts.json')
        cls.catalog = read_json(HOST / 'current-catalog-definition.json')

    def test_fixed_aim_installs_lod_with_all_optional_consumers_off(self):
        row = self.rows[GROUP]
        by_key = {field['stableKey']: field for field in self.registry['fields']}
        fixed = {by_key[item['key']]['currentProperty']: item['value']
                 for item in self.registry['fixedFeaturePolicy']['fields']}
        self.assertIs(fixed['AimModeSwitch'], True)
        self.assertIs(fixed['EquipmentLifecycleEnabled'], True)
        self.assertNotIn('GenericHolsterEnabled', fixed)
        self.assertEqual(row['currentCv90Expression'], 'true')
        self.assertEqual(self.rows['aim-mode-hud']['currentCv90Expression'], 'true')
        self.assertEqual(row['sourceExpression'], row['fixedFeatureSourceExpression'])
        self.assertEqual(row['sourceExpression'], 's.AimModeSwitch||s.GenericHolsterEnabled')

        # Pure registry proof, not a claim to execute C# normalization or build
        # an image. The host gate separately exercises ValidatedSettings.Copy.
        for incoming_aim, equipment, holster in itertools.product((False, True), repeat=3):
            values = {field['currentProperty']: False for field in self.registry['fields']
                      if field['type'] == 'bool'}
            values.update(AimModeSwitch=incoming_aim, EquipmentLifecycleEnabled=equipment,
                          GenericHolsterEnabled=holster)
            normalized = dict(values, **fixed)
            with self.subTest(incoming_aim=incoming_aim, equipment=equipment, holster=holster):
                self.assertTrue(evaluate(row['currentCv90Expression'], values))
                self.assertTrue(evaluate(row['sourceExpression'], normalized))
                self.assertIs(normalized['EquipmentLifecycleEnabled'], True)
                self.assertEqual(normalized['GenericHolsterEnabled'], holster)
                self.assertEqual({key: value for key, value in normalized.items() if key not in fixed},
                                 {key: value for key, value in values.items() if key not in fixed})

        # Conditional is the production projection format, not an optionality
        # promise: a registry true dispatch selects After even for all-off UI.
        host = (HOST / 'Host/Build/CurrentPeBuilder.cs').read_text(encoding='utf-8-sig')
        self.assertIn('conditional=current.Conditional.Select(', host)
        self.assertIn('new RuntimeProjection(configOffset,conditional,template,settings)', host)
        self.assertIn('foreach(var p in conditional)', host)
        self.assertIn('bool enabled=CurrentDispatch.Enabled(p.Group,s);', host)
        self.assertIn('PatchEngine.DecodeHex(enabled?p.After:p.Before)', host)

    def test_exact_ownership_split(self):
        expected = {'aim-mode-switch', 'equipment-lifecycle'}
        self.assertEqual(set(self.rows[GROUP]['declaredFeatureOwners']), expected)
        self.assertEqual(set(self.contracts['Groups'][GROUP]['Owners']), expected)
        self.assertEqual(self.contracts['Groups']['aim-mode-hud']['Owners'], ['aim-mode-switch'])
        self.assertEqual(self.rows['aim-mode-hud']['declaredFeatureOwners'], ['aim-mode-switch'])
        owned = [site for site in self.catalog['OwnedSites'] if site['Group'] == GROUP]
        self.assertEqual(owned, [{'Offset': SITE_RAW, 'Length': 4, 'Group': GROUP}])
        overlap = [site for site in self.catalog['OwnedSites']
                   if max(site['Offset'], SITE_RAW) < min(site['Offset'] + site['Length'], SITE_RAW + 4)]
        self.assertEqual(overlap, owned)
        self.assertFalse(any(site['Group'] == GROUP for site in self.catalog['HostStaticPatches']))
        self.assertFalse(any(site['Group'] == GROUP for site in self.contracts['ConditionalSiteAliases']))

    def test_exact_stock_mapping_and_original_pointer(self):
        # Read the supplied stock only; no output image is made or executed.
        data = gzip.decompress((ROOT / 'work/inputs/stock-bf2-150.gz').read_bytes())
        pe = struct.unpack_from('<I', data, 0x3C)[0]
        self.assertEqual(data[pe:pe + 4], b'PE\0\0')
        count, optional = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
        image_base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
        self.assertEqual(image_base, 0x400000)
        def image_offset(va, length):
            rva, mapped = va - image_base, []
            for i in range(count):
                at = pe + 24 + optional + i * 40
                _, start, size, offset = struct.unpack_from('<IIII', data, at + 8)
                if start <= rva and rva + length <= start + size:
                    mapped.append(offset + rva - start)
            self.assertEqual(len(mapped), 1)
            return mapped[0]

        self.assertEqual(image_offset(SITE_VA, 4), SITE_RAW)
        self.assertEqual(data[SITE_RAW:SITE_RAW + 4], struct.pack('<I', 0x606980))
        # Delayed LOD vcall, followed by native completion of the pending byte.
        at = image_offset(0x606B07, 7)
        self.assertEqual(data[at:at + 7], bytes.fromhex('FF 52 44 C6 46 14 00'))

    def test_assembler_has_one_narrow_conditional(self):
        source = (NATIVE / 'assemble.py').read_text(encoding='utf-8-sig')
        start = source.index('site=0x8f59fc;')
        block = source[start:source.index('\n\n', start)]
        self.assertIn("before=struct.pack('<I',0x606980)", block)
        self.assertIn("after=struct.pack('<I',symbols['SideZoomLod'])", block)
        self.assertIn("conditional.append(dict(Group='zoom-lod-shared'", block)
        self.assertEqual(source.count("Group='zoom-lod-shared'"), 1)
        self.assertNotIn("Group='aim-mode-hud'", block)

    def test_production_owner_completion_reuses_explicit_site(self):
        catalog = {'OwnedSites': copy.deepcopy(self.catalog['OwnedSites'])}
        before = copy.deepcopy(catalog)
        env = {'c': catalog, 'base': bytes(self.catalog['BaselineLength']),
               'conditional': [{'Offset': SITE_RAW, 'Group': GROUP, 'Before': '80696000', 'After': '78563412'}]}
        loop = production_owner_completion_loop()
        exec(loop, env)
        exec(loop, env)
        self.assertEqual(catalog, before)
        self.assertEqual([site['Group'] for site in catalog['OwnedSites'] if site['Offset'] == SITE_RAW], [GROUP])

    def test_runtime_consumers_and_later_sync_are_preserved(self):
        lod = (NATIVE / 'action_core/SideZoomLod.h').read_text(encoding='utf-8-sig')
        side = (NATIVE / 'action_core/DefaultSideInput.h').read_text(encoding='utf-8-sig')
        holster = (NATIVE / 'action_core/GenericHolsterPresentation.h').read_text(encoding='utf-8-sig')
        runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        self.assertIn('GenericHolsterDisplayOwns(a,w)', lod)
        self.assertIn('SideZoomLodManualLive(z)', lod)
        self.assertIn('SideZoomLodUsesNativeMain(float phase)', lod)
        self.assertNotIn('SideZoomLodFromHip()', lod)
        zoom = (NATIVE / 'action_core/ZoomTrace.h').read_text(encoding='utf-8-sig')
        native_zoom = zoom.index('((SetZoomMethod)AdsFovOriginalSetZoom)(complete,level,immediate)')
        self.assertLess(zoom.index('SideZoomLodObserveZoomRequest(complete,level)'), native_zoom)
        self.assertLess(native_zoom, zoom.index('SideZoomLodFinishZoomRequest(complete,provisionalSide&&!enclosingEntry)'))
        self.assertIn('engine<SetLod>(0x606980)(complete,chosen)', lod)
        self.assertIn('SideZoomLodDispatch(complete,requested,_ReturnAddress())', lod)
        self.assertIn('caller==engine<void*>(0x606b0a)', lod)
        self.assertIn('!field<u32>(z,0xc)&&!DefaultSideConsumerZoom(z)&&requested==SideZoomNativeLod(z)', lod)
        self.assertNotIn('RuntimeConfig.aimModeSwitch', side)
        self.assertIn('if(!default_side.valid)return false;', side)
        self.assertIn('if(default_side.presentationOnly&&!RuntimeConfig.slideEnabled)return false;', side)
        self.assertIn('!LocalInfantryAccess::aliveAndControlled(a)', side)
        self.assertIn('!NativeIdentityLive(default_side.owner.actor,a)', side)
        self.assertIn('void* z=!default_side.presentationOnly&&DefaultSideGraphCurrent()', side)
        self.assertIn('DefaultSideConsumerZoom(z)==1&&default_side.motion.side', side)
        self.assertIn('return RuntimeConfig.genericHolsterEnabled!=0;', holster)
        equipment = (NATIVE / 'action_core/EquipmentLifecycle.h').read_text(encoding='utf-8-sig')
        ads_exit = (NATIVE / 'action_core/EquipmentAdsExit.h').read_text(encoding='utf-8-sig')
        self.assertIn('if(!GenericHolsterEnabled()||selector!=0', equipment)
        self.assertIn('return GenericHolsterEnabled()&&phase.adsExit', ads_exit)
        update = runtime[runtime.index('extern "C" void __fastcall HoldUpdate('):runtime.index('extern "C" void __stdcall PayloadEntry()')]
        self.assertLess(update.index('engine<UpdateMethod>(0x606ad0)(z, a, b)'), update.index('SideZoomLodSync(z)'))
        self.assertIn('ActionBareClear(side_lod.owner);side_lod.mode=SideLodNative;', lod)
        self.assertIn('bool aimed=field<u32>(z,0xc)!=0;', lod)
        self.assertIn('aimed?SideZoomNativeLod(z):0', lod)
        root = (NATIVE / 'action_core/NativeRootReloadPolicy.h').read_text(encoding='utf-8-sig')
        restore = root[root.index('static void __cdecl RootLocalRestore(void* skeleton)'):root.index('extern "C" __declspec(naked) void RootHierarchyHook()')]
        self.assertLess(restore.index('SideZoomLodPresent('), restore.index('DisplayPoseEnd(skeleton)'))
        self.assertNotIn('SideZoomLodPresent', (NATIVE / 'action_core/DefaultSideInput.h').read_text(encoding='utf-8-sig'))

    def test_mandatory_hud_preserves_eligibility_not_retired_aim_switch(self):
        hud = (NATIVE / 'action_core/AimModeCrosshair.h').read_text(encoding='utf-8-sig')
        select = (NATIVE / 'action_core/AimModeHud.h').read_text(encoding='utf-8-sig')
        presentation = (NATIVE / 'action_core/DefaultSidePresentation.h').read_text(encoding='utf-8-sig')
        self.assertNotIn('RuntimeConfig.aimModeSwitch', hud)
        self.assertNotIn('RuntimeConfig.aimModeSwitch', select)
        self.assertIn('if(DefaultSideReticleHud())return true;', hud)
        lod = (NATIVE / 'action_core/SideZoomLod.h').read_text(encoding='utf-8-sig')
        self.assertNotIn('DefaultSideReticleHud', lod)
        self.assertIn('AimFovBinding(p,a,w,c,z)&&mcx_live(c)', hud)
        self.assertIn('if(!native || (action!=14 && action!=16))return native;', select)
        self.assertIn('if(!aim_mode_input_allowed(actor,weapon,packet))return native;', select)
        self.assertIn('!aim_mode_capability(weapon,contract)&&!DefaultSideAvailable(weapon)', select)
        self.assertIn('if(default_side.presentationOnly||!DefaultSidePresentationAdvance()', presentation)
        # GenericHolster's root display uses the independent resident hierarchy
        # route, not DefaultSideInstanceApply or another HUD call site.
        root = (NATIVE / 'action_core/NativeRootReloadPolicy.h').read_text(encoding='utf-8-sig')
        self.assertIn('DefaultSideDisplay(skeleton,actor,caller,requirePair,boltCarried)', root)

    def test_expression_reader_accepts_fixed_literals_not_arbitrary_code(self):
        self.assertTrue(evaluate('true', {}))
        self.assertFalse(evaluate('false', {}))
        for expression in ('1', 's.AimModeSwitch=True', 's.AimModeSwitch||True', 's.AimModeSwitch()'):
            with self.subTest(expression=expression), self.assertRaises((ValueError, SyntaxError)):
                evaluate(expression, {'AimModeSwitch': False})


if __name__ == '__main__':
    unittest.main(verbosity=2)
