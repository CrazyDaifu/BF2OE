"""Offline checks for the current guide, published INIs and clipboard text."""
from html.parser import HTMLParser
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / 'Source/weapon-actions.manual.json'
FADE_KEYS = ['animationBundle.fadeInTime', 'animationBundle.fadeOutTime']
DURATION_KEY = 'animationManager.length'
DURATION_ACTIONS = ['Action.deploy.first', 'Action.idle.sidezoom', 'Candidate.inspect.1',
                    'Candidate.inspect.2', 'Action.aim.mainToSide',
                    'Action.optic.hip.toAlt', 'Action.optic.hip.toBase',
                    'Candidate.reload.normal.1', 'Candidate.reload.normal.2',
                    'Candidate.reload.fast.1', 'Candidate.reload.fast.2']
spec = importlib.util.spec_from_file_location('manual_builder', ROOT / 'Source/build_weapon_actions_manual.py')
builder = importlib.util.module_from_spec(spec)
spec.loader.exec_module(builder)


class Markup(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids = []
        self.links = []
        self.external = []
        self.code = []
        self.requirements = []
        self.value_hints = []
        self.spans = []
        self.target = None
        self.text = ''

    def handle_starttag(self, tag, pairs):
        attributes = dict(pairs)
        if 'id' in attributes:
            self.ids.append(attributes['id'])
        if tag == 'a':
            self.links.append(attributes.get('href', ''))
        if tag in ('script', 'img', 'link', 'iframe'):
            self.external.append(attributes)
        if tag == 'code' or tag == 'p' and attributes.get('class') == 'required':
            self.target = tag
            self.text = ''
        if tag == 'span' and self.target == 'code':
            self.spans.append(attributes.get('class', ''))

    def handle_endtag(self, tag):
        if tag == 'span' and self.target == 'code':
            self.spans.pop()
        if tag != self.target:
            return
        (self.code if tag == 'code' else self.requirements).append(self.text)
        self.target = None

    def handle_data(self, data):
        if self.target == 'code' and 'value-hint' in self.spans:
            self.value_hints.append({'Key': self.text.rsplit('\n', 1)[-1], 'Text': data.strip(),
                                     'Required': 'required' in self.spans})
        elif self.target:
            self.text += data


def statements(code):
    return [line.split() for line in code.splitlines()
            if line.strip() and not line.lstrip().lower().startswith('rem ')]


class Manual(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.info = json.loads(SOURCE.read_text(encoding='utf-8'))
        cls.outputs = builder.build(cls.info)
        cls.codes = json.loads((ROOT / 'weapon-actions-codes.json').read_text(encoding='utf-8'))
        cls.markup = Markup()
        cls.markup.feed((ROOT / 'weapon-actions.html').read_text(encoding='utf-8'))

    def test_generated_sources_and_package_template(self):
        for relative, content in self.outputs.items():
            with self.subTest(path=relative):
                self.assertEqual((ROOT / relative).read_bytes(), content.encode('utf-8'))
        package_blank = builder.PROFILE_TEMPLATES / builder.BLANK_FILE
        self.assertEqual(package_blank.read_bytes(),
                         (ROOT / builder.EXAMPLES / builder.BLANK_FILE).read_bytes())

    def test_concise_offline_navigation(self):
        self.assertEqual(self.markup.links, ['#start', '#aim', '#reload', '#mcx', '#blank'])
        self.assertEqual(len(self.markup.ids), len(set(self.markup.ids)))
        self.assertTrue(all(link[1:] in self.markup.ids for link in self.markup.links))
        self.assertFalse(self.markup.external)

    def test_english_guide_uses_translated_blank_ini_and_localized_hints(self):
        body = (ROOT / 'weapon-actions.en.html').read_text(encoding='utf-8')
        english = Markup()
        english.feed(body)
        self.assertIn('<html lang="en">', body)
        self.assertIn('BF2OE Weapon Action Guide', body)
        self.assertEqual(english.ids, self.markup.ids)
        self.assertEqual(english.links, self.markup.links)
        self.assertFalse(english.external)
        self.assertEqual(english.code[0], self.markup.code[0])
        raw = (builder.PROFILE_TEMPLATES / builder.BLANK_ENGLISH_FILE).read_text(encoding='utf-8')
        self.assertEqual(english.code[1], raw)
        self.assertEqual(self.codes[1]['EnglishCode'], raw.replace('\n', '\r\n'))
        self.assertNotIn('EnglishCode', self.codes[0])
        self.assertEqual(builder.blank_layout(raw), builder.blank_layout(self.markup.code[1]))
        self.assertNotRegex(raw, r'[\u3400-\u9fff]')
        self.assertEqual(len(english.requirements), len(self.markup.requirements))
        self.assertTrue(any('same base name' in text and 'BF2OE subfolder' in text
                            for text in english.requirements))
        hints = self.codes[1]['ValueHints']
        self.assertEqual(english.value_hints, [
            {'Key': hint['Key'], 'Text': hint['EnglishText'], 'Required': hint['Required']}
            for hint in hints
        ])

    def test_only_mcx_and_blank_export(self):
        self.assertEqual([(row['Id'], row['FileName']) for row in self.codes],
                         [('mcx', 'RIF_MCX_MULTI.ini'), ('blank', 'weapon-template.ini')])
        active_examples = {path.name for path in self.outputs if path.suffix == '.ini'}
        self.assertEqual(active_examples, {'MCX_weapon.ini', 'weapon-template.ini'})
        self.assertEqual(self.markup.code, [row['Code'].replace('\r\n', '\n') for row in self.codes])

    def test_mcx_example_matches_canonical_and_delivery(self):
        mcx = builder.MCX_PROFILE.read_text(encoding='utf-8')
        overlay = builder.PROFILE_TEMPLATES / 'WeaponOverlay/Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini'
        self.assertEqual(mcx, overlay.read_text(encoding='utf-8'))
        self.assertEqual(statements(self.markup.code[0]), statements(mcx))
        self.assertIn(['Action.deploy.first', 'ac_weapon_deploy_first'], statements(mcx))
        clips = [row[1:] for row in statements(mcx) if row[0].startswith('Candidate.inspect.')]
        self.assertEqual(clips, [['1p_MCX_inspect_1.baf'], ['1p_MCX_inspect_2.baf']])
        for (clip,) in clips:
            source = builder.MCX_PROFILE.parent.parent / 'Animations/1p' / clip
            shipped = overlay.parent.parent / 'Animations/1p' / clip
            self.assertEqual(source.read_bytes(), shipped.read_bytes())

    def test_guide_uses_direct_baf_example_without_graph_file_names(self):
        html = (ROOT / 'weapon-actions.html').read_text(encoding='utf-8')
        self.assertIn('Candidate.inspect.1 inspect.baf', html)
        for text in [html] + [row['Code'] for row in self.codes]:
            self.assertNotIn('.inc', text.lower())

    def test_blank_has_every_setting_and_no_values(self):
        mcx, blank = map(statements, self.markup.code)
        self.assertEqual(blank, [row[:1] for row in mcx])
        mk47_path = Path('usrif_mk47/BF2OE/usrif_mk47.ini')
        mk47_source = builder.MCX_PROFILE.parents[2] / mk47_path
        mk47_overlay = builder.PROFILE_TEMPLATES / 'WeaponOverlay/Objects/Weapons/Handheld' / mk47_path
        self.assertEqual(mk47_source.read_bytes(), mk47_overlay.read_bytes())
        self.assertEqual(blank, [row[:1] for row in statements(mk47_overlay.read_text(encoding='utf-8'))])
        optional_fire = ['Fire.sprint', 'Fire.jump']
        self.assertEqual([row for row in blank if row[0] in optional_fire], [[key] for key in optional_fire])
        self.assertTrue(all(len(row) == 1 for row in blank))
        self.assertEqual([blank[i - 1][0] for i, row in enumerate(blank) if row[0] == DURATION_KEY], DURATION_ACTIONS)
        self.assertTrue(all(not row[0].startswith('Action.fire.') for row in blank))
        self.assertIn('每栏都可留空', self.markup.code[1])

    def test_blank_fades_belong_to_each_configurable_action(self):
        keys = [row[0] for row in statements(self.markup.code[1])]
        actions = ['Action.deploy.first', 'Action.idle.sidezoom',
                   'Action.aim.side.in', 'Action.aim.mainToSide',
                   'Action.optic.hip.toAlt', 'Action.optic.hip.toBase']
        actions.extend(f'Candidate.{family}.{index}'
                       for family in ('deploy', 'inspect', 'reload.normal', 'reload.fast') for index in (1, 2))
        for action in actions:
            with self.subTest(action=action):
                start = keys.index(action) + 1
                if action in DURATION_ACTIONS:
                    self.assertEqual(keys[start], DURATION_KEY)
                    start += 1
                self.assertEqual(keys[start:start + len(FADE_KEYS)], FADE_KEYS)
        self.assertEqual([key for key in keys if key in FADE_KEYS], FADE_KEYS * len(actions))
        hints = [hint for hint in self.codes[1]['ValueHints'] if hint['Key'] in FADE_KEYS]
        self.assertEqual(len(hints), len(FADE_KEYS) * len(actions))
        self.assertTrue(all(not hint['Required'] for hint in hints))
        durations = [hint for hint in self.codes[1]['ValueHints'] if hint['Key'] == DURATION_KEY]
        self.assertEqual(len(durations), len(DURATION_ACTIONS))
        self.assertTrue(all(not hint['Required'] and '留空用原时长' in hint['Text'] for hint in durations))

    def test_red_requirements_apply_to_file_and_optional_sound_dependency(self):
        self.assertTrue(any('.tweak 同名' in text and 'BF2OE 子目录' in text
                            for text in self.markup.requirements))
        self.assertTrue(any('自定义检视' in text and '须先填写同号动作' in text
                            for text in self.markup.requirements))
        self.assertFalse(any('开火必须' in text or '语句必须' in text for text in self.markup.requirements))
        self.assertTrue(any('所有配置栏都可留空' in block.get('text', '') for page in self.info['pages']
                            for block in page['blocks'] if page['id'] == 'blank'))

    def test_blank_value_hints_have_all_keys_and_red_only_for_sound_dependencies(self):
        self.assertNotIn('ValueHints', self.codes[0])
        hints = self.codes[1]['ValueHints']
        self.assertEqual([
            {'Key': hint['Key'], 'Text': hint['Text'], 'Required': hint['Required']}
            for hint in hints
        ], self.markup.value_hints)
        self.assertEqual([item['Key'] for item in hints], [row[0] for row in statements(self.codes[1]['Code'])])
        self.assertEqual({item['Key'] for item in hints if item['Required']},
                         {'Candidate.deploy.2', 'Candidate.inspect.1', 'Candidate.inspect.2', 'Candidate.reload.normal.2'})
        self.assertTrue(all('使用同号音效时必填' in item['Text'] for item in hints if item['Required']))

    def test_templates_pair_sounds_and_document_native_fallbacks(self):
        for code in self.markup.code:
            keys = [row[0] for row in statements(code)]
            pairs = [('Action.deploy.first', 'Sound.deploy.first')]
            pairs.extend((f'Action.optic.hip.{direction}', f'Sound.optic.hip.{direction}')
                         for direction in ('toAlt', 'toBase'))
            pairs.extend((f'Candidate.{family}.{index}', f'Sound.{family}.{index}')
                         for family in ('deploy', 'inspect', 'reload.normal', 'reload.fast') for index in (1, 2))
            for action, sound in pairs:
                between = [DURATION_KEY, *FADE_KEYS] if action in DURATION_ACTIONS else FADE_KEYS
                start = keys.index(action) + 1
                self.assertEqual(keys[start:start + len(between) + 1], [*between, sound])
            self.assertRegex(code, r'(?m)^rem 空仓.*原版.*动画.*时长.*声音')
            self.assertIn('Aim.side.zoomFov', keys)
            self.assertIn('单档主瞄留空用当前主瞄', code)
            self.assertIn('多档主瞄（至少 2 个 ADS 档）留空统一用 1× 腰射视野', code)


if __name__ == '__main__':
    unittest.main()
