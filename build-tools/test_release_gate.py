"""Local publication fixtures. No product executable is compiled or launched."""
import hashlib
import json
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from zipfile import ZipFile

import public_check
import release_gate as gate
import source_package as repo


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(prefix='bf2oe-release-')
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.revision = 'R900'
        self.commit = 'a' * 40
        self.source = self.root/'BF2OE_R900_Source.zip'
        self.player = self.root/'BF2OE_R900_Full.zip'
        self.notes = 'Example\n'
        self.report = dict(buildRound=self.revision, outputSubdirectory='BF2OE_R900',
                           sourceCommit=self.commit, status='COMPILED_CORE_CHECKS_PASSED_GAMEPLAY_PENDING',
                           validationProfile='core', skippedChecks=['extended sample'],
                           passedChecks=['source-preflight-and-settings-projection', 'host-compile',
                                         'embedded-content-and-final-package'],
                           componentSources={}, profileCheckSha256=hashlib.sha256(b'fixture').hexdigest())
        for name, (field, steps) in gate.meta.COMPONENT_BUILD_STEPS.items():
            if steps[0] not in self.report['passedChecks']:
                self.report['passedChecks'].append(steps[0])
            self.report[field] = hashlib.sha256(b'fixture').hexdigest()
            self.report['componentSources'][name] = dict(source='built', producer=steps[0],
                                                          sha256=self.report[field])
        with ZipFile(self.source, 'w') as z:
            z.comment = self.commit.encode()
            for name in [*gate.MANUALS.values(), 'ProfileTemplates/README.md',
                         'ProfileTemplates/weapon-template.ini', 'ProfileTemplates/weapon-template.en.ini',
                         'ProfileTemplates/WeaponOverlay/sample.ini',
                         *('diagnostics/' + n for n in gate.DIAGNOSTICS + gate.U10),
                         *('docs/user/' + n for n in gate.GUIDES)]:
                z.writestr('BF2OE_R900/' + name, 'fixture')
        with ZipFile(self.source) as z:
            self.inputs = gate.player_inputs(z)
        self.data = dict(self.inputs)
        self.data.update({'BF2OE_R900.exe': b'fixture', 'BF2OE.ProfileCheck.exe': b'fixture',
                          '使用说明.txt': 'BF2OE R900', gate.LAYOUT: json.dumps(dict(nativeSHA256=self.report['nativeSha256']))})
        self.data['更新说明.md'] = self.notes
        self.data['BUILD-INFO.json'] = json.dumps(dict(round=self.revision, sourceCommit=self.commit))

    def package(self):
        with ZipFile(self.player, 'w') as z:
            for name, data in self.data.items():
                z.writestr('BF2OE_R900/' + name, data)
        self.report['zipSha256'] = gate.digest(self.player)

    def test_built_bridge_layout_keeps_source_commit(self):
        generated = 'work/ai-service/source/candidates/ai-aidll-bridge-20261024/bridge_layout.hpp'
        with patch.object(repo, 'git', return_value=self.commit.encode()), patch.object(repo, 'paths', return_value=set()), \
                patch.object(repo, 'changed', return_value={generated, 'work/runtime-abi-check.json'}) as changes:
            self.assertEqual(gate.build_finish(self.commit), self.commit)
            changes.return_value.add('work/native/runtime.cpp')
            self.assertIsNone(gate.build_finish(self.commit))

    def test_local_release_output(self):
        self.package()
        args = SimpleNamespace(source=self.source, player=self.player, report=self.root/'result.json',
                               out=self.root/'release')
        args.report.write_text(json.dumps(self.report))
        with patch.object(repo, 'tree', return_value={}), patch.object(repo, 'verify') as verify:
            gate.prepare(args, self.revision, self.commit, self.notes)
            verify.assert_called_once_with(self.source, self.commit)
        self.assertEqual({n.name for n in args.out.iterdir()},
                         {self.source.name, self.player.name, 'SHA256SUMS.txt', 'RELEASE.md'})
        self.assertIn('extended sample', (args.out/'RELEASE.md').read_text(encoding='utf8'))
        for line in (args.out/'SHA256SUMS.txt').read_text().splitlines():
            digest, name = line.split('  ')
            self.assertEqual(digest, gate.digest(args.out/name))

    def test_public_release(self):
        args = SimpleNamespace(source=self.source, player=None, report=None, source_check_only=True, out=self.root/'public')
        notes = '# BF2OE R900\n\n## 本版改动\n\nShort summary\n\n## 此前版本\n\nOlder release'
        with patch.object(repo, 'tree', return_value={'PUBLIC_BUILD.md': 'blob'}), patch.object(repo, 'verify') as verify:
            gate.prepare(args, self.revision, self.commit, notes)
            verify.assert_called_once_with(self.source, self.commit)
            self.assertEqual((args.out/'RELEASE.md').read_text(encoding='utf8'), 'Short summary\n')
            self.assertEqual((args.out/'SHA256SUMS.txt').read_text().strip(),
                             gate.digest(self.source) + '  ' + self.source.name)
            self.assertEqual(len(list(args.out.iterdir())), 3)
            args.source_check_only = False
            with self.assertRaisesRegex(ValueError, 'requires --exe'):
                gate.prepare(args, self.revision, self.commit, notes)
            args.exe = self.root/'BF2OE_R900.exe'
            args.exe.write_bytes(b'fixture')
            args.report = self.root/'result.json'
            args.report.write_text(json.dumps(dict(self.report, sourceCommit=None)))
            args.out = self.root/'with-exe'
            with patch.object(repo, 'git', return_value=json.dumps({'NativeSHA256': self.report['nativeSha256']})):
                gate.prepare(args, self.revision, self.commit, notes)
                self.assertEqual({p.name for p in args.out.iterdir()}, {'assets', 'RELEASE.md'})
                uploads = args.out/'assets'
                self.assertEqual({p.name for p in uploads.iterdir()}, {args.exe.name, self.source.name})
                body = (args.out/'RELEASE.md').read_text(encoding='utf8')
                for asset in (args.exe, self.source):
                    self.assertEqual((uploads/asset.name).read_bytes(), asset.read_bytes())
                    self.assertIn(f'/releases/download/{self.revision}/{asset.name})', body)
                    self.assertIn(gate.digest(asset) + '  ' + asset.name, body.splitlines())
                args.exe.write_bytes(b'changed')
                with self.assertRaisesRegex(ValueError, 'identity mismatch'):
                    gate.prepare(args, self.revision, self.commit, notes)
            args.player = self.player
            args.exe = None
            with self.assertRaisesRegex(ValueError, 'Unexpected'):
                gate.prepare(args, self.revision, self.commit, notes)

    def test_public_clean_build(self):
        self.notes = '# BF2OE R900\n\n## 本版改动\n\nSummary\n'
        self.data['更新说明.md'] = self.notes
        self.package()
        args = SimpleNamespace(source=self.source, player=self.player, report=self.root/'result.json',
                               exe=self.root/'BF2OE_R900.exe', out=self.root/'clean')
        args.exe.write_bytes(b'fixture')
        args.report.write_text(json.dumps(self.report))
        with patch.object(repo, 'tree', return_value={'PUBLIC_BUILD.md': 'blob'}), patch.object(repo, 'verify'), \
                patch.object(repo, 'git', return_value=json.dumps({'NativeSHA256': '0'*64})), \
                patch.object(gate, 'check_embedded_build') as check:
            gate.prepare(args, self.revision, self.commit, self.notes)
            check.assert_called_once()
            self.assertEqual({f.name for f in (args.out/'assets').iterdir()}, {args.exe.name, self.source.name})
            for commit in (None, 'b'*40):
                args.report.write_text(json.dumps(dict(self.report, sourceCommit=commit)))
                with self.assertRaisesRegex(ValueError, 'clean source commit'):
                    gate.prepare(args, self.revision, self.commit, self.notes)

    def test_missing_public_build_inputs(self):
        v = repo.verifier
        files = {'PUBLIC_BUILD.md', 'build-tools/ai-python.sha256'} | v.EXTERNAL | v.OFFLINE
        for name in v.EXTERNAL | v.OFFLINE:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'Missing build input'):
                v.check_contents(files - {name}, lambda _: b'fixture')
        with self.assertRaisesRegex(ValueError, 'AI Python runtime tree'):
            v.check_contents(files, lambda _: b'fixture')

    def test_mismatched_build(self):
        for changes in (dict(buildRound='R899'), dict(sourceCommit=None), dict(status='BUILD_FAILED'),
                        dict(passedChecks=[]), dict(sourceCommit='b'*40)):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                gate.check_report(dict(self.report, **changes), self.revision, self.commit)
        self.report['componentSources']['lens']['source'] = 'reused'
        with self.assertRaisesRegex(ValueError, 'Reused'):
            gate.check_report(self.report, self.revision, self.commit)

    def test_feature_build_report_label(self):
        report = dict(self.report, buildRound='R900S1', outputSubdirectory='BF2OE_R900S1')
        gate.check_report(report, self.revision, self.commit, 'R900S1')
        with self.assertRaisesRegex(ValueError, 'differs'):
            gate.check_report(report, self.revision, self.commit)

    def test_feature_build_identity_and_player(self):
        project = {'BuildOutputSubdirectory': 'BF2OE_R900S1'}
        changelog = '## R900\n\n- Example\n'
        with patch.object(repo, 'require_checkout'), patch.object(repo, 'git', side_effect=[
                self.commit.encode(), json.dumps(project).encode(), self.commit.encode(), changelog.encode()]):
            revision, label, commit, notes = gate.identity('R900')
        self.assertEqual(('R900', 'R900S1', self.commit), (revision, label, commit))
        self.assertTrue(notes.startswith('# BF2OE R900S1\n'))
        report = dict(self.report, buildRound='R900S1', outputSubdirectory='BF2OE_R900S1')
        data = {name: body for name, body in self.data.items() if name != 'BF2OE_R900.exe'}
        data['BF2OE_R900S1.exe'] = b'fixture'
        data['BUILD-INFO.json'] = json.dumps(dict(round='R900S1', sourceCommit=self.commit))
        data['使用说明.txt'] = 'BF2OE R900S1'
        path = self.root / 'BF2OE_R900S1_Full.zip'
        with ZipFile(path, 'w') as z:
            for name, body in data.items():
                z.writestr('BF2OE_R900S1/' + name, body)
        report['zipSha256'] = gate.digest(path)
        gate.check_player(path, report, self.revision, self.commit, self.notes, self.inputs, 'R900S1')
        with self.assertRaises(ValueError):
            gate.check_player(path, report, self.revision, self.commit, self.notes, self.inputs)

    def test_unexpected_player_files_and_identity(self):
        for name, body in [('build.log', 'local'), ('../escape', 'bad'), ('debug.exe', 'other'),
                           ('diagnostics/private-session.json', 'private'), ('diagnostics/helper.dll', 'old'),
                           ('diagnostics/Collect-AIPerformance.ps1', 'changed'),
                           ('ProfileTemplates/WeaponOverlay/sample.ini', 'old'),
                           ('ProfileTemplates/weapon-template.en.ini', 'stale'), ('guide.md', 'stale'),
                           ('使用说明.txt', 'BF2OE R899'), ('BF2OE.ProfileCheck.exe', 'old'),
                           (gate.LAYOUT, '{"nativeSHA256":"stale"}'),
                           ('BUILD-INFO.json', '{}'), ('更新说明.md', 'old'), ('BF2OE_R900.exe', 'changed')]:
            with self.subTest(name=name), patch.dict(self.data, {name:body}):
                self.package()
                with self.assertRaises(ValueError):
                    gate.check_player(self.player, self.report, self.revision, self.commit, self.notes, self.inputs)

    def test_missing_manual_or_template(self):
        for name in ('武器动作系统使用说明.html', 'ProfileTemplates/weapon-template.en.ini'):
            with self.subTest(name=name), patch.dict(self.data):
                del self.data[name]
                self.package()
                with self.assertRaisesRegex(ValueError, 'missing'):
                    gate.check_player(self.player, self.report, self.revision, self.commit, self.notes, self.inputs)

    def test_contradictory_report(self):
        for change in [dict(skippedChecks=['host-compile']), dict(hostSha256='0'*64),
                       dict(passedChecks=self.report['passedChecks'] + ['host-compile'])]:
            with self.subTest(change=change), self.assertRaises(ValueError):
                gate.check_report(dict(self.report, **change), self.revision, self.commit)

    def test_wrong_component_producer(self):
        self.report['componentSources']['lens']['producer'] = 'host-compile'
        with self.assertRaisesRegex(ValueError, 'producer'):
            gate.check_report(self.report, self.revision, self.commit)

    def test_reject_reuse_of_delivered_round(self):
        with patch.object(repo, 'require_checkout'), patch.object(repo, 'git', side_effect=[
            self.commit.encode(), b'{"BuildOutputSubdirectory":"BF2OE_R166"}']):
            with self.assertRaisesRegex(ValueError, 'already delivered'):
                gate.identity('R166')

    def test_identity_preserves_historical_round(self):
        with patch.object(repo, 'require_checkout'), patch.object(repo, 'git', side_effect=[
            self.commit.encode(), b'{"BuildOutputSubdirectory":"BF2OE_R900"}', b'b'*40]):
            with self.assertRaisesRegex(ValueError, 'Tag'):
                gate.identity(self.revision)

    def test_public_patterns(self):
        self.assertIn('user path', list(public_check.issues('file', b'C:' + b'/Users/' + b'example/test')))
        self.assertIn('credential pattern', list(public_check.issues('file', b'ghp_' + b'A'*36)))
        self.assertIn('private file', list(public_check.issues('debug.dmp', b'')))

    def test_offline_guides(self):
        for name in gate.GUIDES:
            text = gate.offline_guide((repo.ROOT/'docs/user'/name).read_text(encoding='utf8'))
            self.assertNotIn('](../', text)


if __name__ == '__main__':
    unittest.main()
