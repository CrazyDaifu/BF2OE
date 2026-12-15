"""Run with py -3 -B test_smoke_aliases.py. Optional: BF2_ALIAS_SAMPLE=G:/BF2."""
import os
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

import smoke_aliases as tool


class AliasTest(unittest.TestCase):
    def setUp(self):
        scratch = next((p / 'temp' for p in Path(__file__).resolve().parents
                        if p.name == 'BF2NativeModifier'), Path.cwd() / 'temp')
        scratch.mkdir(exist_ok=True)
        t = tempfile.TemporaryDirectory(dir=scratch)
        self.addCleanup(t.cleanup)
        self.root = Path(t.name) / '中文 目录'
        (self.root / 'mods').mkdir(parents=True)

    def mod(self, name, body):
        mod = self.root / 'mods' / name
        mod.mkdir()
        (mod / 'ServerArchives.con').write_text('fileManager.mountArchive "objects test.zip" Objects\n')
        (mod / 'ClientArchives.con').write_text('fileManager.mountArchive "objects test.zip" Objects\n')
        with zipfile.ZipFile(mod / 'objects test.zip', 'w') as archive:
            archive.writestr('data/smoke.con', 'ObjectTemplate.create GenericFireArm launcher\n')
            archive.writestr('data/smoke.tweak', body)

    def query(self, names, **kwargs):
        return tool.resolve(dict(game_root=str(self.root), names=names, **kwargs))

    def test_no_custom_names(self):
        self.assertEqual(tool.resolve(dict(names=[])), dict(aliases=[], issues=[]))
        self.assertEqual(tool.resolve(dict(names=['E_SMOKEGRENADE'])), dict(aliases=[], issues=[]))

    def test_unique_per_mod(self):
        for mod in ['bf2', '中文模组']:
            target = 'e_base' if mod == 'bf2' else 'e_other'
            self.mod(mod, f"""ObjectTemplate.activeSafe GenericFirearm LAUNCHER
ObjectTemplate.projectileTemplate p
ObjectTemplate.create GenericProjectile P
ObjectTemplate.addTemplate other
ObjectTemplate.detonation.endEffectTemplate {target.upper()}
ObjectTemplate.create EffectBundle {target}
ObjectTemplate.create EffectBundle other""")
        with patch.object(tool, '_index', wraps=tool._index) as index:
            result = self.query(['launcher', 'P', 'p', 'e_base', 'missing'])
            self.assertEqual(index.call_count, 2)
        self.assertEqual(result['issues'], [])
        self.assertEqual([(i['mod'], i['name'], i['effect']) for i in result['aliases']],
                         [('bf2','launcher','e_base'),('bf2','P','e_base'),
                          ('中文模组','launcher','e_other'),('中文模组','P','e_other')])
        self.assertEqual(len(self.query(['p'], mods=['BF2'])['aliases']), 1)

    def test_child_and_ambiguity(self):
        self.mod('bf2', """ObjectTemplate.create GenericProjectile child
ObjectTemplate.addTemplate S_start
ObjectTemplate.addTemplate e_one
ObjectTemplate.create GenericProjectile ambiguous
ObjectTemplate.detonation.endEffectTemplate e_one
ObjectTemplate.detonation.endEffectTemplate e_two
ObjectTemplate.create GenericProjectile unknown
ObjectTemplate.detonation.endEffectTemplate e_missing
ObjectTemplate.create EffectBundle e_one
ObjectTemplate.create EffectBundle e_two""")
        result = self.query(['child', 'ambiguous', 'unknown'])
        self.assertEqual(result['aliases'], [dict(mod='bf2', name='child', effect='e_one')])
        self.assertEqual([r['reason'] for r in result['issues']], ['effect-reference', 'effect-definition'])

    def test_bad_archive_and_outside(self):
        self.mod('broken', '')
        (self.root / 'mods/broken/objects test.zip').write_bytes(b'bad zip')
        self.mod('valid', 'ObjectTemplate.create GenericProjectile p\nObjectTemplate.addTemplate e\nObjectTemplate.create EffectBundle e')
        (self.root / 'mods/valid/ClientArchives.con').write_text(
            'fileManager.mountArchive ../../../foreign.zip Objects\n')
        (self.root.parent / 'foreign.zip').write_bytes(b'not a zip')
        result = self.query(['p'])
        self.assertEqual(result['aliases'], [dict(mod='valid', name='p', effect='e')])
        self.assertEqual([r['reason'] for r in result['issues']], ['unreadable-mod', 'missing-archive'])
        with self.assertRaises(ValueError):
            self.query(['p'], mods=['../bad'])

    @unittest.skipUnless(os.getenv('BF2_ALIAS_SAMPLE'), 'no local BF2 sample')
    def test_local_bf2(self):
        result = tool.resolve(dict(game_root=os.environ['BF2_ALIAS_SAMPLE'], mods=['bf2'],
                                   names=['hgr_smoke','hgr_smoke_Projectile']))
        self.assertEqual([r['effect'].lower() for r in result['aliases']], ['e_hgr_smokegrenade']*2)


if __name__ == '__main__':
    unittest.main()
