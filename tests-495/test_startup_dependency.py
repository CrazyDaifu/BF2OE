"""Source + generated-expression checks; no C# host, EXE or game execution.

The startup hook is shared conditional infrastructure, not a request to enable
any of its optional consumers. Lens effects, swimming, ADS and debug hotkeys share a component.
"""
from pathlib import Path
import importlib.util
import itertools
import json
import re
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
NATIVE = ROOT / 'work/native'
CONSUMERS = {
    'MissingTextureFallbackEnabled': ('missing-texture-fallback', 'BF2OEMissingTextureFallbackEnabled'),
    'LensRegionRecognitionEnabled': ('lens-magnification-prototype', 'BF2OELensComponentFlags'),
    'InfantrySwimEnabled': (None, 'BF2OESwimSceneEnabled'),
    'AdsReloadEnabled': ('ads-reload', 'BF2OEAdsSightRequested'),
    'DebugHotkeysEnabled': ('debug-hotkeys', 'BF2OEDebugHotkeysEnabled'),
    'AiEnhancementEnabled': ('ai-enhancement', 'BF2OEAIEnhancementEnabled'),
    'AudioEnhancementEnabled': ('audio-enhancement', 'BF2OEAudioEnhancementEnabled'),
    'DynamicCrosshairEnabled': ('dynamic-crosshair', 'BF2OEDynamicCrosshairEnabled'),
    'HudWidescreenMode': ('hud-widescreen', 'BF2OEHudWidescreenEnabled'),
    'FarBotCollisionPrecisionEnabled': (None, 'far-bot-collision-check'),
}
LENS_CONSUMERS = ('LensRegionRecognitionEnabled', 'InfantrySwimEnabled', 'AdsReloadEnabled', 'DebugHotkeysEnabled')


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def function_body(source, name):
    match = re.search(r'\b' + re.escape(name) + r'\(\)\s*\{([^{}]*)\}', source)
    if match is None:
        raise ValueError('Missing simple startup predicate: ' + name)
    return match[1]


def or_terms(expression, native=False):
    """Deliberately bounded: do not evaluate arbitrary C# or C++ source."""
    pattern = r'(BF2OE\w+)\(\)' if native else r's\.(\w+)(!=0)?'
    names = []
    for term in expression.split('||'):
        if native and re.sub(r'\s+', '', term) == (
                '(RuntimeConfig.magic==0x32434642u&&RuntimeConfig.version==RuntimeConfigVersion'
                '&&RuntimeConfig.FarBotCollisionPrecisionEnabled!=0)'):
            names.append('far-bot-collision-check')
            continue
        match = re.fullmatch(pattern, term.strip())
        if match is None:
            raise ValueError('Startup must be an independent-consumer OR: ' + term)
        if not native and bool(match[2]) != (match[1] == 'HudWidescreenMode'):
            raise ValueError('Only HUD enum uses the explicit nonzero predicate')
        names.append(match[1])
    if len(names) != len(set(names)):
        raise ValueError('Duplicate startup consumer')
    return names


def dispatch_expression(source):
    match = re.search(r'case "native-startup":return ([^;]+);', source)
    if match is None:
        raise ValueError('Generated startup dispatcher missing')
    return match[1]


class StartupDependency(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_json(HOST / 'settings-registry.json')
        cls.contracts = read_json(HOST / 'feature-contracts.json')
        cls.row = next(r for r in cls.registry['sharedDispatchExpressions']
                       if r['group'] == 'native-startup')
        cls.runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        body = function_body(cls.runtime, 'BF2OENativeStartupRequested')
        cls.native_expression = re.fullmatch(r'\s*return\s+([^;]+);\s*', body)[1]
        # generate(host_only=True) still rewrites two files under SRC, so run it
        # only against private copies. No existing build or source is changed.
        with tempfile.TemporaryDirectory(prefix='bf2oe-startup-contract-', dir=ROOT/'temp') as td:
            root = Path(td)
            source = root / 'bf2-native'
            source.mkdir()
            for name in ('settings-registry.json', 'feature-contracts.json'):
                (source / name).write_bytes((HOST / name).read_bytes())
            spec = importlib.util.spec_from_file_location('startup_settings_generator', HOST / 'generate_settings.py')
            generator = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(generator)
            generator.SRC = source
            generator.generate(root / 'out', host_only=True)
            cls.generated = (root / 'out/CurrentDispatch.g.cs').read_text(encoding='utf-8-sig')
            cls.generated_contracts = read_json(source / 'feature-contracts.json')
            cls.generated_config = read_json(source / 'native-config-generated.json')

    def test_declared_consumers_and_owners_match_runtime(self):
        properties = (set(CONSUMERS) - set(LENS_CONSUMERS)) | {'LensComponentRequired'}
        owners = {owner for owner, _ in CONSUMERS.values() if owner}
        functions = {function for _, function in CONSUMERS.values()}
        self.assertEqual(set(or_terms(self.row['currentCv90Expression'])), properties)
        self.assertEqual(set(or_terms(self.row['sourceExpression'])), properties)
        self.assertEqual(set(or_terms(self.native_expression, native=True)), functions)
        self.assertEqual(set(self.row['declaredFeatureOwners']), owners)
        self.assertEqual(set(self.contracts['Groups']['native-startup']['Owners']), owners)
        self.assertFalse(self.row.get('mandatoryInfrastructure', False))
        self.assertFalse(self.contracts['Groups']['native-startup'].get('MandatoryInfrastructure', False))
        # Confirm the function/property mapping against real native ABI members.
        source = self.runtime + (NATIVE / 'action_core/DynamicCrosshair.h').read_text(encoding='utf-8-sig')
        fields = {field['currentProperty']: field for field in self.registry['fields']}
        for prop, (_, function) in CONSUMERS.items():
            if prop in ('FarBotCollisionPrecisionEnabled','LensRegionRecognitionEnabled','InfantrySwimEnabled'):
                continue
            member = fields[prop]['nativeEncoding']['member']
            body = function_body(source, function)
            used = set(re.findall(r'RuntimeConfig\.(\w+)', body))
            self.assertEqual(used, {'magic', 'version', member}, function)
        settings=(HOST/'Settings.cs').read_text(encoding='utf-8-sig')
        requires = re.search(r'LensComponentRequired\s*\{\s*get\s*\{\s*return\s+([^;]+);', settings)[1]
        self.assertCountEqual([term.strip() for term in requires.split('||')], LENS_CONSUMERS)
        lens=(ROOT/'lens-mvp/source/lens_effect_policy.hpp').read_text(encoding='utf-8-sig')
        self.assertIn('return recognize ? (PostProcessing |', lens)
        self.assertIn('RuntimeConfig.LensRegionRecognitionEnabled!=0',function_body(source,'BF2OELensComponentFlags'))
        self.assertIn('return SwimRuntime::enabled()',function_body(source,'BF2OESwimSceneEnabled'))
        swim=(NATIVE/'action_core/SwimRuntime.h').read_text(encoding='utf-8-sig')
        self.assertIn('RuntimeConfig.swimEnabled == 1',function_body(swim,'enabled'))
        self.assertIn('RuntimeConfig.hudWidescreenMode==2',function_body(source,'BF2OEHudWidescreenEnabled'))

    def test_generated_dispatch_and_ownership_preserved(self):
        self.assertEqual(dispatch_expression(self.generated), self.row['currentCv90Expression'])
        self.assertEqual(self.generated_contracts['Groups'], self.contracts['Groups'])
        existing = read_json(HOST / 'native-config-generated.json')
        self.assertEqual(self.generated_config, existing)
        self.assertEqual(self.generated_config['ConfigVersion'], self.registry['runtimeAbi']['configVersion'])
        self.assertEqual(self.generated_config['ConfigBytes'], self.registry['runtimeAbi']['configBytes'])

    def test_all_supported_startup_combinations(self):
        host_names = or_terms(dispatch_expression(self.generated))
        by_function = {function: prop for prop, (_, function) in CONSUMERS.items()}
        native_names = [by_function[name] for name in or_terms(self.native_expression, native=True)]
        for bits in itertools.product(*[(0,2) if key=='HudWidescreenMode' else (False,True) for key in CONSUMERS]):
            values = dict(zip(CONSUMERS, bits))
            values['LensComponentRequired'] = any(values[name] for name in LENS_CONSUMERS)
            before = values.copy()
            with self.subTest(settings=values):
                host = any(values[name] for name in host_names)
                runtime = any(values[name] for name in native_names)
                self.assertEqual(host, runtime)
                self.assertEqual(host, any(bits))
                self.assertEqual(values, before)  # Request only; no feature mutation.

    def test_each_consumer_alone_and_all_off(self):
        names = or_terms(dispatch_expression(self.generated))
        all_off = dict.fromkeys(set(CONSUMERS)|{'LensComponentRequired'}, False)
        self.assertFalse(any(all_off[name] for name in names))
        for prop in CONSUMERS:
            values = dict(all_off, **{prop: 2 if prop=='HudWidescreenMode' else True})
            values['LensComponentRequired'] = any(values[name] for name in LENS_CONSUMERS)
            with self.subTest(only=prop):
                self.assertTrue(any(values[name] for name in names))
                self.assertEqual([name for name in CONSUMERS if values[name]], [prop])

    def test_or_reader_rejects_always_on_or_coupled_behavior(self):
        for bad in ('true', 's.DynamicCrosshairEnabled&&s.LensMagnificationPrototypeEnabled',
                    's.DynamicCrosshairEnabled||true', 's.DynamicCrosshairEnabled=true',
                    's.HudWidescreenMode', 's.HudWidescreenMode==1', 's.DynamicCrosshairEnabled!=0'):
            with self.subTest(expression=bad), self.assertRaises(ValueError):
                or_terms(bad)

    def test_host_uses_dispatch_for_actual_conditional_bytes(self):
        host = (HOST / 'Host/Build/CurrentPeBuilder.cs').read_text(encoding='utf-8-sig')
        self.assertIn('foreach(var p in conditional)', host)
        self.assertIn('CurrentDispatch.Enabled(p.Group,s)', host)
        self.assertIn('PatchEngine.DecodeHex(enabled?p.After:p.Before)', host)
        assembler = (NATIVE / 'assemble.py').read_text(encoding='utf-8-sig')
        start = assembler.index('site=0x83D618;')
        hook = assembler[start:assembler.index('\n\n', start)]
        self.assertIn("symbols['MissingTextureWinMain']", hook)
        self.assertIn("conditional.append(dict(Group='native-startup'", hook)

    def test_crosshair_attachment_is_a_real_startup_dependency(self):
        startup = (NATIVE / 'missing_texture_startup/missing_texture_startup.cpp').read_text(encoding='utf-8-sig')
        crosshair = (NATIVE / 'action_core/DynamicCrosshair.h').read_text(encoding='utf-8-sig')
        self.assertIn('BF2OEMissingTextureStartup(mainModule)', startup)
        self.assertIn('!BF2OENativeStartupRequested()', startup)
        self.assertIn('BF2OEDynamicCrosshairRendererAttach(module,crosshair?1u:0u,rendererReadRange)', startup)
        self.assertIn('static volatile u32 rendererBase=0;', crosshair)
        self.assertIn('u32 base=rendererBase;if(!base){reason=2;return false;}', crosshair)
        self.assertIn('if(!world(camera,fov,aspect,worldReason))', crosshair)


if __name__ == '__main__':
    unittest.main(verbosity=2)
