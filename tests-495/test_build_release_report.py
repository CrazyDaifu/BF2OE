"""Exercise full and host-only reporting without running build actions."""
from pathlib import Path
import contextlib
import importlib.util
import io
import json
import sys
import tempfile
import unittest
from unittest import mock


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build-tools'))
spec = importlib.util.spec_from_file_location('build_release_report_fixture', ROOT / 'build-tools/build.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class BuildReleaseReport(unittest.TestCase):
    def test_vc_environment_does_not_reapply_empty_git_config(self):
        raw = 'PATH=tools\r\nINCLUDE=headers\r\nGIT_CONFIG_COUNT=1\r\ngit_config_value_0=\r\n'
        result = mock.Mock(returncode=0, stdout=raw.encode('utf-16-le'))
        with mock.patch.object(build.subprocess, 'run', return_value=result):
            self.assertEqual(build.capture_vc_environment('vcvars.bat'), {'PATH': 'tools', 'INCLUDE': 'headers'})

    def test_target_matches_the_requested_identity(self):
        project = ROOT / 'work/bf2-native/project.json'
        name, label = build.read_build_target(project)
        self.assertEqual((name, label), build.read_build_target(project, name))
        self.assertEqual(f'BF2OE_{label}', build.PACKAGE_NAME)
        self.assertEqual(f'BF2OE_{label}.exe', build.PRODUCT_FILENAME)
        with self.assertRaisesRegex(RuntimeError, 'does not match'):
            build.read_build_target(project, f'{name}-other')

    def test_feature_build_suffix_identity(self):
        temporary = ROOT / 'temp'
        temporary.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='feature-target-', dir=temporary) as directory:
            project = Path(directory) / 'project.json'
            project.write_text(json.dumps(dict(BuildOutputSubdirectory='BF2OE_R180S1')), encoding='utf-8')
            self.assertEqual(('BF2OE_R180S1', 'R180S1'), build.read_build_target(project))
            self.assertEqual('R180', build.round_name(json.loads(project.read_text(encoding='utf-8'))))
            for bad in ('BF2OE_R180S0', 'BF2OE_R180S', 'BF2OE_R180S01', 'BF2OE_R180S1x',
                        'BF2OE_5.2.0_R201'):
                with self.subTest(bad=bad):
                    project.write_text(json.dumps(dict(BuildOutputSubdirectory=bad)), encoding='utf-8')
                    with self.assertRaisesRegex(RuntimeError, 'must be a round directory'):
                        build.read_build_target(project)

    def test_two_rounds_and_two_actual_report_paths(self):
        temporary = ROOT / 'temp'
        temporary.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='release-report-', dir=temporary) as directory:
            folder = Path(directory)
            project = folder / 'project.json'
            project.write_text(json.dumps(dict(BuildOutputSubdirectory='BF2OE_5.2.0_R201')), encoding='utf-8')
            with self.assertRaisesRegex(RuntimeError, 'must be a round directory'):
                build.read_build_target(project)
            actual_step = build.validation_step
            for label, host_only in (('R201', False), ('R202S1', True)):
                name = f'BF2OE_{label}'
                base = label.split('S', 1)[0]
                with self.subTest(label=label, host_only=host_only):
                    project.write_text(json.dumps(dict(BuildOutputSubdirectory=name)), encoding='utf-8')
                    output, build_label = build.read_build_target(project, name)
                    self.assertEqual((name, label), (output, build_label))
                    dist = folder / 'dist' / output
                    logs = folder / label
                    artifacts = dict(
                        host=str(dist / name / f'{name}.exe'), hostSha256='host-id',
                        zip=str(dist / f'{name}_Full.zip'), zipSha256='zip-id',
                        nativeSha256='native-id', lensSha256='lens-id',
                        hudDllSha256='hud-dll-id', hudLoaderSha256='hud-loader-id',
                        aiServiceArchiveSHA256='service-id')

                    def fixture_step(report, step, action, extended=False):
                        return actual_step(report, step, lambda: dict(artifacts) if
                                           step == 'embedded-content-and-final-package' else None, extended)

                    with mock.patch.multiple(build, DIST_NAME=output, BUILD_ROUND=base, BUILD_LABEL=build_label,
                                             DIST=dist, LOGDIR=logs, validation_step=fixture_step):
                        with contextlib.redirect_stdout(io.StringIO()):
                            if host_only:
                                build.host_update()
                            else:
                                build.worker()
                    result_name = 'host-update-result.json' if host_only else 'result.json'
                    result = build.read_json(logs / result_name)
                    report = build.read_json(result['validationReport'])
                    self.assertEqual((label, output), (result['buildRound'], result['outputSubdirectory']))
                    self.assertEqual((label, output, str(dist)), (report['buildRound'], report['outputSubdirectory'], report['output']))
                    self.assertEqual(base, result['baseRound'])
                    self.assertEqual(base, report['baseRound'])
                    self.assertEqual(result['host'], artifacts['host'])
                    self.assertEqual(report['artifacts']['host']['path'], artifacts['host'])
                    self.assertEqual(result['passedChecks'], [n for n, v in report['checks'].items() if v['status'] == 'PASS'])
                    self.assertEqual(result['skippedChecks'], [n for n, v in report['checks'].items() if v['status'] == 'NOT_RUN'])
                    self.assertTrue(result['skippedChecks'])
                    self.assertEqual(result['componentSources'], report['componentSources'])
                    self.assertEqual('built', result['componentSources']['host']['source'])
                    for key in ('nativeRuntime', 'lens', 'hudDll', 'hudLoader', 'aiRuntime'):
                        self.assertEqual('reused' if host_only else 'built', result['componentSources'][key]['source'], key)
                    self.assertNotRegex(result['verification'], r'R54|R41')


if __name__ == '__main__':
    unittest.main()
