"""Source-only checks. Run in a Git checkout without game inputs."""
from contextlib import redirect_stdout
from io import BytesIO, StringIO
import hashlib
from pathlib import Path
import tempfile
import check_development as dev
import json
import posixpath
import re
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import release_metadata as meta
import source_inputs
import source_package as package
import verify_source_zip as verifier


class SourcePackage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.paths = package.paths()
        cls.project = json.loads(package.read(meta.PROJECT))

    def test_public_navigation(self):
        # Plain headings in the visitor guides. The archive check covers file paths.
        for page in ('README.md', 'README.en.md', 'START_HERE.md', 'GITHUB.md',
                     'docs/README.md', 'docs/BUILD.md', 'docs/modding.md',
                     'docs/user/guide.md', 'docs/user/guide.en.md', 'docs/user/troubleshooting.md'):
            content = package.read(page).decode('utf-8-sig')
            for link in re.findall(r'\]\(([^)]+)\)', content):
                path, _, fragment = link.partition('#')
                if not fragment or '://' in path:
                    continue
                dest = posixpath.normpath(posixpath.join(posixpath.dirname(page), path)) if path else page
                if dest.endswith('.md'):
                    headings = re.findall(r'^#{1,6} (.+)$', package.read(dest).decode('utf-8-sig'), re.M)
                    anchors = {re.sub(r'[^\w -]', '', h.lower()).replace(' ', '-') for h in headings}
                    self.assertIn(fragment, anchors, f'{page} -> {link}')
        for lang in ('README.md', 'README.en.md'):
            text = package.read(lang).decode('utf-8-sig')
            for target in ('docs/modding.md', 'docs/BUILD.md', 'START_HERE.md', 'releases/latest'):
                self.assertIn(target, text, lang)

    def test_migrated_suite_paths(self):
        for path in ('tests/compatibility/VerifyStrongCompatibility.cs',
                     'tests/bots/test_built_wrapper_abi.py',
                     'tests/kits/traveler/native_boundary.hpp',
                     'tests/kits/traveler/swap_cases.cpp.inc',
                     'tests/holster/display_cases.cpp.inc',
                     'tests/python/runner_native_contract_fixture.cpp.in'):
            self.assertIn(path, self.paths)
        suite = 'tests/kits/traveler-runtime-fix/'
        for name in ('integration_native.hpp', 'integration_select.hpp', 'integration_equipment.hpp',
                     'integration_traveler.hpp', 'integration_cases.cpp.inc', 'baseline/traveler.hpp',
                     'baseline/EquipmentLifecycle.h'):
            self.assertIn(suite + name, self.paths)

    def test_production_inputs(self):
        source_inputs.check(self.paths, package.read)

    def test_missing_dependencies(self):
        for name in (
            'work/native/action_core/AdsReloadGrip.h',
            'work/native/action_core/WeaponTemplateName.h',
            'lens-mvp/source/motion_action_json.hpp',
            'work/native/smoke_occlusion/assets/Meshes/bf2oe_fog_v1_2.collisionmesh',
            'work/native/smoke_occlusion/assets/bf2oe_fog_v1_4_bind.con',
            'lens-mvp/source/glass_bounds_shader.hlsl',
            'work/bf2-native/Settings.cs',
            'work/ai-service/source/candidates/ai-joint-cancel-race-20261024/product_controller.py',
            'work/ai-service/source/candidates/ai-native-policy-20261023/test_worker.py',
            'work/ai-service/source/candidates/ai-worker-material-20261024/local_model.cpp',
            'work/ai-service/source/candidates/ai-joint-cancel-race-20261024/local_runtime.py',
            'work/ai-service/source/candidates/ai-async-policy-20261023/clock_bridge.cpp',
            'work/ai-service/source/candidates/ai-aidll-bridge-20261024/bridge_core.cpp',
            'work/ai-parent-integration/ail2_owner_snapshot.hpp',
            'build-tools/prepare_resource_inputs.py',
            'build-tools/ai_trajectory/__init__.py',
            'build-tools/ai_trajectory/height_loop.asm',
        ):
            with self.subTest(name=name), self.assertRaises(ValueError) as error:
                source_inputs.check(self.paths - {name}, package.read)
            self.assertIn(name, str(error.exception))

    def test_plan_does_not_execute_tests(self):
        out = StringIO()
        with redirect_stdout(out), patch.object(dev, 'run') as execute:
            dev.plan(['work/ai-service/prepare_product_runtime.py', 'work/bf2-native/settings-registry.json',
                      'other/unknown.txt'], None)
        execute.assert_not_called()
        report = json.loads(out.getvalue())
        self.assertIn('ai', report['suggestedGroups'])
        self.assertIn('inputs', report['suggestedGroups'])
        self.assertIn('settings', report['affected'])
        self.assertIn('other/unknown.txt', report['unmapped'])

    def test_zip_handoff(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            archive = root / 'source.zip'
            with ZipFile(archive, 'w') as z:
                z.writestr('BF2OE-main/START_HERE.md', 'before')
                z.writestr('BF2OE-main/work/bf2-native/project.json', '{}')
                z.writestr('BF2OE-main/old.txt', 'old')
            (root/'START_HERE.md').write_text('after')
            (root/'work/bf2-native').mkdir(parents=True)
            (root/'work/bf2-native/project.json').write_text('{}')
            (root/'new.txt').write_text('new')
            (root/'temp').mkdir()
            (root/'temp/scratch.txt').write_text('ignore')
            self.assertEqual(dev.zip_changes(archive, root),
                             dict(modified=['START_HERE.md'], added=['new.txt'], deleted=['old.txt']))
            self.assertEqual(dev.zip_changes(archive, root/'work'/'..')['added'], ['new.txt'])
            self.assertFalse((root/'.git').exists())
            self.assertEqual((root/'START_HERE.md').read_text(), 'after')

    def test_reject_non_source_zip(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ('player/guide.md', 'root/../escape'):
                with ZipFile(root/'other.zip', 'w') as z:
                    z.writestr(name, 'fixture')
                with self.assertRaises(ValueError):
                    dev.zip_changes(root/'other.zip', root)

    def test_ai_diff_distinguishes_changed_and_corrupt(self):
        name = 'source/candidates/ai-joint-cancel-race-20261024/product_controller.py'
        body = b'previous snapshot'
        for corrupt in (False, True):
            stream = BytesIO()
            row = dict(path=name, bytes=len(body), sha256=hashlib.sha256(body).hexdigest())
            with ZipFile(stream, 'w') as archive:
                archive.writestr('PRODUCT_RUNTIME_MANIFEST.json', json.dumps(dict(entry=name, files=[row])))
                archive.writestr(name, body + b'!' if corrupt else body)
            out = StringIO()
            with patch.object(package, 'paths', return_value={'work/ai-service/' + name}), redirect_stdout(out):
                if corrupt:
                    with self.assertRaisesRegex(ValueError, 'content mismatch'):
                        dev.compare_ai(stream)
                else:
                    dev.compare_ai(stream)
                    self.assertEqual(json.loads(out.getvalue())['changed'], [name])

    def test_ai_input_manifest_identity(self):
        def altered(path):
            data = package.read(path)
            return data + b' ' if path.endswith('PACKAGE_MANIFEST.json') else data
        with self.assertRaisesRegex(ValueError, 'AI input manifest'):
            source_inputs.check(self.paths, altered)

    def test_untracked_input(self):
        with redirect_stdout(StringIO()), patch.object(package, 'paths', side_effect=[self.paths, {'work/native/new.h'}]), \
                self.assertRaisesRegex(ValueError, 'new.h'):
            package.check()

    def test_git_comparison(self):
        for files, message in ((['a', 'b'], 'Git tree mismatch'), (['a'], 'Git blob mismatch')):
            with self.subTest(files=files), ZipFile(BytesIO(), 'w') as archive:
                for name in files:
                    archive.writestr('root/' + name, b'different')
                with self.assertRaisesRegex(ValueError, message):
                    verifier.audit(archive, {'a': '0' * 40})

    def test_new_round(self):
        revision = meta.round_name(self.project)
        new = 'R' + str(int(revision[1:]) + 1)
        change = package.read('CHANGELOG.md').decode('utf-8-sig')
        notes = '## ' + new + '\n\n- 示例\n\n' + change[change.index('## '):]
        with self.assertRaisesRegex(ValueError, 'CHANGELOG'):
            meta.player_notes(change, new)
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            meta.player_notes(notes + '\n## ' + new + '\n', new)
        rendered = meta.player_notes(notes, new)
        self.assertIn('## 本版改动\n\n- 示例', rendered)
        self.assertIn('### ' + revision + '\n', rendered)
        updates = {meta.PROJECT: json.dumps(dict(self.project, BuildOutputSubdirectory='BF2OE_' + new)).encode(),
                   'CHANGELOG.md': notes.encode()}
        def read(name):
            return updates[name] if name in updates else package.read(name)
        with self.assertRaisesRegex(ValueError, 'current-state'):
            meta.check(read)
        updates[meta.STATE] = meta.render(read).encode()
        self.assertIn(('BF2OE_' + new + '_Full.zip').encode(), updates[meta.STATE])
        meta.check(read)
        self.assertIn(f'| Release 标题 | {new} |'.encode(), updates[meta.STATE])
        self.assertNotIn(b'_Standalone_Hotfix.zip', updates[meta.STATE])

    def test_feature_build_suffix(self):
        self.assertEqual(('R188', 'R188S4'), (meta.round_name(self.project), meta.build_label(self.project)))
        for bad in ('BF2OE_R188S0', 'BF2OE_R188S', 'BF2OE_R188S01', 'BF2OE_R188S2x', 'BF2OE_R188S3x', 'BF2OE_R188S4x',
                    'BF2OE_5.2.0_R201'):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                meta.round_name(dict(self.project, BuildOutputSubdirectory=bad))
        changelog = package.read('CHANGELOG.md').decode('utf-8-sig')
        notes = meta.player_notes(changelog, 'R188', 'R188S4')
        self.assertTrue(notes.startswith('# BF2OE R188S4\n'))
        self.assertIn('本包对应 BF2OE_R188S4。', notes)
        with self.assertRaises(ValueError):
            meta.player_notes(changelog, 'R188', 'R189S1')

    def test_internal_abi_drift(self):
        bad = dict(self.project, NativeConfigBytes=self.project['NativeConfigBytes'] + 4)
        with self.assertRaisesRegex(ValueError, 'ConfigBytes'):
            meta.render(lambda name: json.dumps(bad).encode() if name == meta.PROJECT else package.read(name))

    def test_standalone_inputs(self):
        manifest = json.loads(package.read('docs/github-development/recovery-inputs.json'))
        pinned = {r['path']: r['sha256'] for r in manifest['packagedInputs']}
        for name in verifier.OFFLINE:
            with self.subTest(name=name):
                verifier.check_name(name)
                self.assertIn(name, self.paths)
                self.assertEqual(hashlib.sha256(package.read(name)).hexdigest(), pinned[name])

    def test_forbidden_outputs(self):
        for name in ['dist/foo.txt', 'work/inputs/stock-bf2-150-backup.gz', 'other/stock-bf2-150.gz', 'work/ai-service/shared_access.lib']:
            with self.subTest(name=name), self.assertRaises(ValueError):
                verifier.check_name(name)


if __name__ == '__main__':
    unittest.main()
