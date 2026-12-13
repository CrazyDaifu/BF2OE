"""Static regression checks for product-only AIService import closure."""
from pathlib import Path
import ast
import hashlib
import json
import sys
import tempfile
import unittest

SERVICE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SERVICE))
import prepare_product_runtime as packager  # inert module; prepare() is never called


class RuntimeDependencyClosureTests(unittest.TestCase):
    def test_execution_observation_header_and_selected_workers_are_packaged(self):
        relative='source/candidates/ai-worker-transport-20261024/worker_execution_observation.hpp'
        self.assertTrue(packager.selected(SERVICE/relative,SERVICE))
        self.assertFalse(packager.selected(SERVICE/'source/candidates/other.hpp',SERVICE))
        for name in ('ai-worker-material-20261024/local_worker.exe',
                     'ai-worker-cluster-cut-20261024/cluster_worker.exe'):
            self.assertIn('source/candidates/'+name,packager.REBUILT)

    def test_current_ail2_headers_and_generated_binding_are_staged_together(self):
        names=('product_parent_adapter.hpp','live_binding_core.hpp','live_binding_windows.hpp',
               'ail2_owner_snapshot.hpp','ail2_owner_snapshot_windows.hpp','ail2_claimed_rpc.hpp',
               'test_live_file_hash.cpp')
        with tempfile.TemporaryDirectory(dir=SERVICE) as temporary:
            root=Path(temporary);source=root/'integration';destination=root/'owner'/'product-binding'
            source.mkdir()
            expected={}
            for index,name in enumerate(names):
                expected[name]=('current-source-'+str(index)+'\n').encode('utf-8')
                (source/name).write_bytes(expected[name])
            generated='// v3 binding from final native metadata\n'
            staged=packager.stage_owner_binding_sources(source,destination,generated)
            self.assertEqual({path.name for path in staged},set(names)|{'live_binding.generated.hpp'})
            for name,body in expected.items():
                self.assertEqual((destination/name).read_bytes(),body,name)
            self.assertEqual((destination/'live_binding.generated.hpp').read_text(encoding='utf-8'),generated)

    def test_only_the_two_runtime_test_modules_are_allowlisted(self):
        self.assertEqual(packager.RUNTIME_REQUIRED_SOURCES, frozenset((
            'source/candidates/ai-native-policy-20261023/test_worker.py',
            'source/candidates/ai-portal-shadow-20261023/test_worker.py')))
        for relative in packager.RUNTIME_REQUIRED_SOURCES:
            self.assertTrue(packager.selected(SERVICE / relative, SERVICE), relative)
        for relative in (
            'source/candidates/ai-aidll-bridge-20261024/build_bridge.py',
            'source/candidates/ai-native-policy-20261023/test_service_client.py',
            'source/candidates/ai-portal-shadow-20261023/test_pipeline.py',
            'source/candidates/ai-local-controller-20261023/test_integration.py',
            'source/candidates/ai-native-policy-20261023/qualification.py',
            'source/candidates/ai-local-controller-20261023/fixture_worker.py'):
            self.assertFalse(packager.selected(SERVICE / relative, SERVICE), relative)

    def test_exact_helper_bytes_are_authenticated_by_original_manifest(self):
        manifest_raw = (SERVICE / 'development/PACKAGE_MANIFEST.json').read_bytes()
        self.assertEqual(hashlib.sha256(manifest_raw).hexdigest(), packager.INPUT_MANIFEST_SHA256)
        rows = {row['path']: row for row in json.loads(manifest_raw)['files']}
        for relative in packager.RUNTIME_REQUIRED_SOURCES:
            body = (SERVICE / relative).read_bytes()
            row = rows['reference/' + relative]
            self.assertEqual(len(body), row['bytes'], relative)
            self.assertEqual(hashlib.sha256(body).hexdigest(), row['sha256'], relative)
        packager.verify_runtime_source_closure(SERVICE, rows)

    def test_local_and_cluster_entry_edges_are_static_and_complete(self):
        # The local lane first imports the legacy run module, then replaces its
        # runtime with local_runtime.py. Both import the native-policy helper.
        lane = (SERVICE / 'source/candidates/ai-joint-cancel-race-20261024/lane.py').read_text(encoding='utf-8-sig')
        local_run = (SERVICE / 'source/candidates/ai-local-controller-20261023/run.py').read_text(encoding='utf-8-sig')
        local_runtime = (SERVICE / 'source/candidates/ai-joint-cancel-race-20261024/local_runtime.py').read_text(encoding='utf-8-sig')
        policy = (SERVICE / 'source/candidates/ai-native-policy-20261023/test_worker.py').read_text(encoding='utf-8-sig')
        compact = lambda source: ''.join(source.split())
        self.assertIn("sys.path.insert(0,str(HERE.parent/'ai-local-controller-20261023'))", compact(lane))
        self.assertIn("run=load('bridge_local_runtime',HERE/'local_runtime.py')", compact(lane))
        self.assertIn("policy=load('native_policy_helpers',POLICY/'test_worker.py')", compact(local_run))
        self.assertIn("policy=load('native_policy_helpers',POLICY/'test_worker.py')", compact(local_runtime))
        self.assertIn("spec=importlib.util.spec_from_file_location('portal_test_helpers',PORTAL/'test_worker.py')", compact(policy))

        # The cluster path imports its own run/cluster runtime and does not
        # directly load either test_worker helper; fixture-only tests stay out.
        cluster_run = (SERVICE / 'source/candidates/ai-cluster-pending-20261023/run.py').read_text(encoding='utf-8-sig')
        cluster_runtime = (SERVICE / 'source/candidates/ai-joint-cancel-race-20261024/cluster_runtime.py').read_text(encoding='utf-8-sig')
        self.assertIn("run=load('joint_cluster_runtime',HERE/'cluster_runtime.py')", compact(lane))
        self.assertNotIn('test_worker.py', cluster_run)
        self.assertNotIn('test_worker.py', cluster_runtime)

    def test_helper_syntax_and_import_time_does_not_launch_worker(self):
        paths = [SERVICE / relative for relative in sorted(packager.RUNTIME_REQUIRED_SOURCES)]
        for path in paths:
            source = path.read_text(encoding='utf-8-sig')
            tree = ast.parse(source, filename=str(path))
            compile(tree, str(path), 'exec')
            # Walk only module-executed statements. Function bodies, class
            # bodies, and the normal __main__ guard are deferred.
            stack = []
            for node in tree.body:
                if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                    continue
                if isinstance(node, ast.If) and isinstance(node.test, ast.Compare):
                    if '__name__' in ast.dump(node.test) and '__main__' in ast.dump(node.test):
                        continue
                stack.append(node)
            while stack:
                node = stack.pop()
                if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef, ast.Lambda)):
                    continue
                if isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute):
                    receiver = node.func.value
                    if isinstance(receiver, ast.Name) and receiver.id == 'subprocess':
                        self.fail(f'import-time subprocess call in {path}: {node.func.attr}')
                stack.extend(ast.iter_child_nodes(node))


if __name__ == '__main__':
    unittest.main()
