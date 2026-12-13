"""Build orchestration only: mocked compiler/actions, no PE build or execution."""
from pathlib import Path
import contextlib
import importlib.util
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'build-tools'))
spec = importlib.util.spec_from_file_location('build_validation_under_test', ROOT / 'build-tools/build.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)
import feature_relations


class BuildValidationTiers(unittest.TestCase):
    def setUp(self):
        (ROOT / "temp").mkdir(exist_ok=True)
        self.temporary = tempfile.TemporaryDirectory(prefix='bf2oe-build-tiers-',dir=ROOT/'temp')
        self.addCleanup(self.temporary.cleanup)
        self.log = Path(self.temporary.name)
        patcher = mock.patch.object(build, 'LOGDIR', self.log)
        patcher.start()
        self.addCleanup(patcher.stop)

    def invoke_worker(self, full=False, hud_error=None):
        actions = ('verify_sources', 'find_tools', 'check_dependencies', 'recover_baseline',
                   'build_profile_tools', 'build_lens', 'build_native', 'build_ai_cluster_fixture',
                   'bind_native', 'build_host', 'verify_current_settings',
                   'verify_ai_capacity_retention', 'verify_ai_runtime_failures', 'verify_hud_source_fixtures',
                   'verify_hud_corrective', 'build_ai_service', 'verify_ai_preparation_mapping',
                   'verify_ai_preparation_cleanup', 'verify_ai_product_seam', 'verify_hud_backend_apply',
                   'verify_strong_compatibility', 'verify_default_side_crosshair', 'verify_staged_write',
                   'verify_host_content', 'verify_weapon_action_dialog', 'verify_file_publish_times', 'verify_audio_resources')
        with contextlib.ExitStack() as stack:
            mocks = {name: stack.enter_context(mock.patch.object(build, name)) for name in actions}
            mocks['verify_host_content'].side_effect = hud_error
            run = stack.enter_context(mock.patch.object(build, 'run'))
            package = stack.enter_context(mock.patch.object(build, 'package_and_verify', return_value={'fixtureOnly': True}))
            stack.enter_context(mock.patch.object(feature_relations, 'check', return_value={'fixtureOnly': True}))
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                if hud_error:
                    with self.assertRaisesRegex(type(hud_error), str(hud_error)):
                        build.worker(full)
                    self.assertFalse(package.called)
                    self.assertFalse((self.log / 'result.json').exists())
                else:
                    build.worker(full)
            return mocks, run, output.getvalue()

    def test_launcher_worker_and_supervisor_agree_on_explicit_opt_in(self):
        for args, wanted in (([], ('build', False)), (['--full-validation'], ('build', True)),
                             (['--worker'], ('worker', False)),
                             (['--worker', '--full-validation'], ('worker', True))):
            self.assertEqual(build.build_arguments(args), wanted)
        for full in (False, True):
            command = build.worker_command(full)
            self.assertEqual(build.build_arguments(command[4:]), ('worker', full))
        for bad in (['--skip-checks'], ['--full-validation', '--worker'], ['--worker', '--unknown']):
            with self.assertRaises(RuntimeError):
                build.build_arguments(bad)
        launcher = (ROOT / 'BUILD.cmd').read_text()
        dispatch = [line for line in launcher.splitlines() if 'build-tools\\build.py"' in line]
        self.assertEqual(len(dispatch), 1)
        self.assertTrue(all(line.endswith('%*') for line in dispatch))

    def test_default_keeps_real_product_gates_and_reports_every_omission(self):
        mocks, run, output = self.invoke_worker()
        for name, action in mocks.items():
            self.assertEqual(action.call_count, int(name not in ('verify_weapon_action_dialog', 'verify_file_publish_times', 'verify_audio_resources')), name)
        commands = [' '.join(str(arg) for arg in call.args[0]).replace('\\','/') for call in run.call_args_list]
        for expected in ('test_build_release_report.py','test_audio_enhancement.py','test_hud_monitor_v3.py',
                         'test_495_hook_abi.py','test_built_wrapper_abi.py'):
            self.assertTrue(any(expected in line for line in commands),expected)
        for omitted in build.EXTENDED_SOURCE_TESTS:
            self.assertFalse(any(omitted in line for line in commands),omitted)
        report = json.loads((self.log / 'validation.json').read_text())
        result = json.loads((self.log / 'result.json').read_text())
        self.assertEqual(report['profile'], 'core')
        self.assertEqual(set(result['extendedValidationNotRun']), set(build.EXTENDED_CHECKS))
        for name, row in report['checks'].items():
            self.assertEqual(row['status'], 'NOT_RUN' if name in build.EXTENDED_CHECKS else 'PASS', name)
        self.assertEqual(output.count('WARNING: NOT_RUN:'), len(build.EXTENDED_CHECKS))
        self.assertEqual(result['status'], 'COMPILED_CORE_CHECKS_PASSED_GAMEPLAY_PENDING')
        self.assertNotIn('OFFLINE_VERIFIED', output)

    def test_full_runs_all_extended_checks_without_changing_core(self):
        mocks, run, output = self.invoke_worker(True)
        self.assertTrue(all(action.call_count == 1 for action in mocks.values()))
        commands = [' '.join(str(arg) for arg in call.args[0]).replace('\\','/') for call in run.call_args_list]
        for path in build.EXTENDED_SOURCE_TESTS + ('build-tools/test_495_sprint.py',):
            self.assertTrue(any(path in line for line in commands), path)
        report = json.loads((self.log / 'validation.json').read_text())
        result = json.loads((self.log / 'result.json').read_text())
        self.assertTrue(all(row['status'] == 'PASS' for row in report['checks'].values()))
        self.assertEqual(result['extendedValidationNotRun'], [])
        self.assertEqual(result['status'], 'COMPILED_FULL_CHECKS_PASSED_GAMEPLAY_PENDING')
        self.assertNotIn('WARNING: NOT_RUN:', output)

    def test_real_hud_transaction_failure_is_not_reclassified_or_packaged(self):
        for full in (False, True):
            self.invoke_worker(full, RuntimeError('actual HUD transaction failed'))
            report = json.loads((self.log / 'validation.json').read_text())
            self.assertEqual(report['checks']['actual-pe-patches-and-hud-transactions']['status'], 'FAILED')

    def test_managed_product_gate_checks_both_real_process_exit_codes(self):
        # Exercise the actual orchestration helper, not either C# product fixture.
        for failed_index in (0, 1):
            results = [subprocess.CompletedProcess(['fixture'], 1 if i == failed_index else 0,
                       stdout='product fixture failure' if i == failed_index else 'fixture completed')
                       for i in range(failed_index + 1)]
            report = {'profile': 'core', 'checks': {}}
            with mock.patch.object(build, 'tool', return_value='compiler'), \
                 mock.patch.object(build, 'run') as compile_, \
                 mock.patch.object(build, 'read_json', return_value={'OutputFileName': 'host.exe'}), \
                 mock.patch.object(build.subprocess, 'run', side_effect=results), \
                 contextlib.redirect_stdout(io.StringIO()), \
                 self.assertRaises(subprocess.CalledProcessError):
                build.validation_step(report, 'host-products', build.verify_host_content)
            self.assertEqual(compile_.call_count, failed_index + 1)
            self.assertEqual(report['checks']['host-products']['status'], 'FAILED')
            name = 'verify494.txt' if failed_index == 0 else 'verify-hud-resources.txt'
            self.assertEqual((self.log / name).read_text(), 'product fixture failure')

    def test_no_runtime_failure_is_changed_to_warning_or_permission_retry(self):
        original_environment = dict(os.environ)
        for extended in (False, True):
            for failure in (AssertionError('product assertion'), subprocess.CalledProcessError(1, ['fixture']),
                            PermissionError('denied temporary path')):
                action = mock.Mock(side_effect=failure)
                report = {'profile': 'full', 'checks': {}}
                with self.assertRaises(type(failure)):
                    build.validation_step(report, 'fixture', action, extended)
                action.assert_called_once_with()
                self.assertEqual(report['checks']['fixture']['status'], 'FAILED')
        self.assertEqual(dict(os.environ), original_environment)

    def test_extended_managed_fixtures_use_host_only_and_propagate_failure(self):
        for action in (build.verify_file_publish_times, build.verify_audio_resources):
            with mock.patch.object(build, 'tool', return_value='compiler'), \
                 mock.patch.object(build, 'run') as compile_, \
                 mock.patch.object(build, 'read_json', return_value={'OutputFileName': 'host.exe'}), \
                 mock.patch.object(build.subprocess, 'run', return_value=subprocess.CompletedProcess(['fixture'], 1, stdout='failed')) as execute, \
                 contextlib.redirect_stdout(io.StringIO()), \
                 self.assertRaises(subprocess.CalledProcessError):
                action()
            self.assertIn('/r:System.Core.dll', compile_.call_args.args[0])
            command = execute.call_args.args[0]
            self.assertEqual(len(command), 3 if action is build.verify_audio_resources else 2)
            self.assertEqual(Path(command[1]).name, 'host.exe')
            if action is build.verify_audio_resources:
                self.assertTrue(Path(command[2]).is_relative_to(ROOT/'temp'))
            self.assertNotIn('env', execute.call_args.kwargs)

    def test_omitted_check_is_not_invoked_and_never_marked_pass(self):
        action = mock.Mock(side_effect=AssertionError('must not run'))
        report = {'profile': 'core', 'checks': {}}
        with contextlib.redirect_stdout(io.StringIO()):
            build.validation_step(report, 'developer-fixture', action, extended=True)
        action.assert_not_called()
        self.assertEqual(report['checks']['developer-fixture']['status'], 'NOT_RUN')

    def test_guard_regression_skips_receipt_writer(self):
        success = subprocess.CompletedProcess([], 0, stdout='OK')
        with mock.patch.object(build, 'tool', return_value='unused'), \
             mock.patch.object(build, 'run'), \
             mock.patch.object(build.subprocess, 'run', return_value=success) as invoke, \
             contextlib.redirect_stdout(io.StringIO()):
            build.verify_ai_runtime_failures()
        guard = [call.args[0] for call in invoke.call_args_list if 'test_session_guard' in str(call.args[0])]
        self.assertEqual(guard, [[sys.executable, '-B', '-m', 'unittest', '-v', 'test_session_guard']])

    def test_supervisor_resets_old_report_and_forwards_profile_without_temp_override(self):
        for full in (False, True):
            (self.log / 'validation.json').write_text('{"status":"OLD_SUCCESS"}')
            process = mock.Mock(stdout=iter([]))
            process.wait.return_value = 1
            with mock.patch.object(build, 'DIST', self.log / 'dist'), \
                 mock.patch.object(build, 'BUILD_LOG', self.log / 'build.log'), \
                 mock.patch.object(build.subprocess, 'Popen', return_value=process) as launch, \
                 contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(build.supervisor(full), 1)
            self.assertEqual(launch.call_args.args[0], build.worker_command(full))
            environment = launch.call_args.kwargs['env']
            self.assertEqual(environment.get('TEMP'), os.environ.get('TEMP'))
            self.assertEqual(environment.get('TMP'), os.environ.get('TMP'))
            report = json.loads((self.log / 'validation.json').read_text())
            self.assertEqual(report['status'], 'NOT_RUN')
            self.assertEqual(report['checks'], {})


if __name__ == '__main__':
    unittest.main()
