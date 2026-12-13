"""Fix6 native-scope STOP regression; owned state only, no game access."""
from collections import deque
from copy import deepcopy
import importlib.util
import unittest
import runtime_components
import test_session_guard as helpers

class NativeScopeGuardTests(unittest.TestCase):
    def setUp(self):
        self.fixture=helpers.SessionGuardTests(methodName='runTest')
        self.fixture.setUp();self.addCleanup(self.fixture.doCleanups)

    def request(self):
        return dict(request_id=91,generation=91,resource=66940960,owner=137,
            tree=883778348,cost_object=84185108,start=13993,goal=6618,
            input_event=dict(w1=137,w2=706187876),
            ready_event=dict(sequence=93,sequence_extended=93,tid=7600),
            async_held=False,pending_registration=dict(held=False,status='native_scope',ready_sequence=93,index=5),
            native_fallback_reason='native_scope',native_fallback_counted=True,
            not_dispatched='unprepared_map_or_cost')

    def test_real_match_state_native_scope_continues_in_rolling_and_ordinary_guard(self):
        path=runtime_components.path('local','hold')
        spec=importlib.util.spec_from_file_location('_scope_hold_fixture',path)
        hold=importlib.util.module_from_spec(spec);spec.loader.exec_module(hold)
        for rolling in (False,True):
            with self.subTest(rolling=rolling):
                guard=self.fixture.guard();tracker=self.fixture.tracker();r=self.request()
                state=dict(rows=[dict(index=5,generation=dict(resource=r['resource'],tid=7600,
                    ready_sequence=93,owner=137,manager=706187876),held=dict(ready_sequence=0))])
                r['pending_registration']=hold.match_state(state,r)
                self.assertEqual(r['pending_registration']['status'],'native_scope')
                tracker.requests[91]=r
                if rolling:
                    tracker.rolling_history=True;tracker.new_request_ids=deque([91]);tracker.pending_reply_count=lambda:0
                self.assertIsNone(guard.check(tracker))
                self.assertIsNone(guard.check(tracker))
                self.assertEqual(guard.summary()['unownedNativeFallbackRequests'],1)
                self.assertFalse((guard.session/'STOP').exists())
                # A selected held context can continue in this same session.
                tracker.requests[92]=dict(request_id=92,resource=4096,tree=10,async_held=True,ready_event={})
                if rolling:tracker.new_request_ids.append(92)
                self.assertIsNone(guard.check(tracker))

    def test_retired_slot_excluded_by_actual_native_map_table(self):
        from collections import Counter
        import runpy
        hold=runpy.run_path(str(runtime_components.path('local','hold')))
        policy=runpy.run_path(str(runtime_components.path('local','hold').parent.parent/'ai-local-pending-host-20261024/pending_policy.py'))
        r=self.request();r['ready_event'].update(w0=r['resource'],w1=r['tree'],w13=r['cost_object'])
        state=dict(header=dict(protocol=hold['MAGIC'],active=1,fault=0,stopping=False,maps=1,
            owned_maps=[dict(tree=0x10000)]),rows=[dict(index=5,generation=dict(resource=r['resource'],
            ready_sequence=0),held=dict(ready_sequence=0))])
        registration=hold['match_state'](state,r)
        self.assertEqual(registration['basis'],'immutable_native_map_exclusion')
        r['pending_registration']=registration
        policy['record_native_scope']('local',r,'native_scope',Counter())
        guard=self.fixture.guard();tracker=self.fixture.tracker();tracker.requests[91]=r
        self.assertIsNone(guard.check(tracker));self.assertFalse((guard.session/'STOP').exists())
        for label,mutate in [
            ('admitted-tree',lambda x:x['header']['owned_maps'][0].update(tree=r['tree'])),
            ('no-header',lambda x:x.pop('header')),
            ('stopping',lambda x:x['header'].update(stopping=True)),
            ('fault',lambda x:x['header'].update(fault=1)),
            ('inactive',lambda x:x['header'].update(active=0)),
            ('bad-count',lambda x:x['header'].update(maps=2)),
            ('bad-tree',lambda x:x['header']['owned_maps'][0].update(tree=3))]:
            with self.subTest(label=label):
                changed=deepcopy(state);mutate(changed)
                self.assertEqual(hold['match_state'](changed,r)['status'],'retired_or_reused')
        for field in ('w0','w1','w13'):
            changed=deepcopy(r);changed['ready_event'][field]+=4
            self.assertEqual(hold['match_state'](state,changed)['status'],'retired_or_reused')

    def test_native_scope_ready_after_input_is_resolved_once(self):
        guard=self.fixture.guard();tracker=self.fixture.tracker();r=self.request()
        ready=r.pop('ready_event');r.pop('pending_registration');r.pop('async_held')
        tracker.requests[91]=r
        self.assertIsNone(guard.check(tracker))
        self.assertEqual(guard.summary()['unresolvedUnownedContexts'],1)
        full=self.request();r.update(full);r['ready_event']=ready
        self.assertIsNone(guard.check(tracker))
        self.assertEqual(guard.summary()['unresolvedUnownedContexts'],0)
        self.assertEqual(guard.summary()['unownedNativeFallbackRequests'],1)

    def test_uncertain_or_held_or_dispatched_scope_still_stops_with_evidence(self):
        for change in (dict(async_held=True),dict(batch_id=1),dict(native_fallback_reason='unregistered'),
                       dict(native_fallback_counted=False),dict(pending_registration=dict(held=True,status='native_scope')),
                       dict(pending_registration=dict(held=False,status='retired_or_reused'),native_fallback_reason='retired_or_reused'),
                       dict(pending_registration=dict(held=False,status='snapshot_unavailable'),native_fallback_reason='snapshot_unavailable')):
            with self.subTest(change=change):
                guard=self.fixture.guard();tracker=self.fixture.tracker();r=self.request();r.update(deepcopy(change));tracker.requests[91]=r
                result=guard.check(tracker)
                self.assertEqual(result['reason'],'unowned_tree')
                self.assertEqual(result['request']['pending_registration'],r['pending_registration'])
                self.assertEqual(result['request']['async_held'],r['async_held'])
                self.assertTrue((guard.session/'STOP').exists())

    def test_existing_unregistered_nonheld_scope_remains_supported(self):
        guard=self.fixture.guard();tracker=self.fixture.tracker();r=self.request()
        r.update(pending_registration=dict(held=False,status='unregistered'),native_fallback_reason='unregistered')
        tracker.requests[91]=r
        self.assertIsNone(guard.check(tracker));self.assertFalse(guard.triggered)

class NativeScopeFamilyTests(unittest.TestCase):
    setUp=NativeScopeGuardTests.setUp
    def test_local_producer_status_table_and_guard_share_selected_reader(self):
        import pathlib
        path=runtime_components.ROOT/'ai-local-pending-host-20261024/test_policy.py'
        spec=importlib.util.spec_from_file_location('_scope_producer_fixture',path)
        fixture=importlib.util.module_from_spec(spec);spec.loader.exec_module(fixture)
        self.assertEqual(pathlib.Path(fixture.controller.hold_state.__file__),runtime_components.path('local','hold'))
        cases=('held','native_scope','unregistered','retired_or_reused','invalid_registration','snapshot_unavailable','stopping')
        for status in cases:
            with self.subTest(status=status):
                reader=fixture.OwnedReader(held=status!='native_scope')
                if status=='unregistered':reader.body[:]=bytes(len(reader.body))
                elif status=='retired_or_reused':reader.set_row(gen=dict(tid=8))
                elif status=='invalid_registration':reader.set_row(registration=dict(tid=8))
                elif status=='snapshot_unavailable':reader.fail_body=True
                tracker,_,sent,submit=fixture.PolicyTests().tracker(reader,maps={})
                if status=='stopping':tracker.stop_pending()
                tracker.process(fixture.events(),submit,fixture.PolicyTests.now)
                request=tracker.requests[1]
                self.assertEqual(request['pending_registration']['status'],status)
                self.assertFalse(sent)
                policy=fixture.controller.policy
                expected=status in ('unregistered','native_scope')
                self.assertEqual(policy.native_scope_reason('local',request) is not None,expected)
                guard=self.fixture.guard();result=guard.check(tracker)
                self.assertEqual(result is None,expected)
                self.assertEqual(request.get('native_fallback_counted') is True,expected)
                if expected:self.assertEqual(guard.summary()['unownedNativeFallbackRequests'],1)

    def test_cluster_actual_producer_reason_table_and_guard_use_same_format(self):
        import ast
        import struct
        from collections import Counter
        import retention
        from pathlib import Path
        here=Path(__file__).resolve().parent
        spec=importlib.util.spec_from_file_location('_scope_policy_fixture',runtime_components.ROOT/'ai-local-pending-host-20261024/pending_policy.py')
        policy=importlib.util.module_from_spec(spec);spec.loader.exec_module(policy)
        tree=ast.parse((here/'cluster_runtime.py').read_text(encoding='utf-8-sig'))
        node=next(n for n in tree.body if isinstance(n,ast.ClassDef) and n.name=='Tracker')
        namespace=dict(deque=deque,Counter=Counter,retention=retention,scope_policy=policy,struct=struct)
        exec(compile(ast.Module(body=[node],type_ignores=[]),'cluster_actual_tracker_fixture','exec'),namespace)
        def event(kind,sequence):
            e=dict(kind=kind,sequence=sequence,sequence_extended=sequence,tid=7,aux=0,tsc=sequence)
            e.update({f'w{i}':0 for i in range(16)});e['w0']=4096
            return e
        first=event(1,1);first.update(w1=13,w2=100,w3=99,w4=0,w5=1,w12=999,w14=0)
        ready=event(2,3);ready.update(w1=99,w2=1,w3=200,w4=1,w5=300,w8=1,w9=400,w10=0,w13=0)
        keys=('unprepared_graph','worker_map_limit','cluster_overlay_capacity','validation_word_upper_bound','validation_byte_upper_bound','native_scope')
        for reason in keys:
            with self.subTest(reason=reason):
                maps={(99,0):dict(entry=dict(counts=dict(clusters=1,portals=1,weights=1),pointers=dict(clusters=200,portals=300,weights=400)))} if reason=='native_scope' else {}
                tracker=namespace['Tracker'](None,maps,{},0,{(99,0):dict(reason=reason)})
                tracker.process([first,ready]);request=tracker.requests[1]
                self.assertNotIn('batch',request)
                self.assertEqual(policy.native_scope_reason('cluster',request),reason)
                guard=self.fixture.guard('cluster');self.assertIsNone(guard.check(tracker))
                self.assertEqual(guard.summary()['unownedNativeFallbackRequests'],1)
                # A dispatch marker invalidates that same native classification.
                request['batch']=1;guard=self.fixture.guard('cluster')
                # New rolling identity is needed for the fresh guard's queue.
                tracker.new_request_ids.append(1)
                self.assertEqual(guard.check(tracker)['reason'],'unowned_graph')

    def test_known_map_shadow_dispatch_is_not_counted_as_native_fallback(self):
        path=runtime_components.ROOT/'ai-local-pending-host-20261024/test_policy.py'
        spec=importlib.util.spec_from_file_location('_scope_shadow_fixture',path)
        fixture=importlib.util.module_from_spec(spec);spec.loader.exec_module(fixture)
        tracker,_,sent,submit=fixture.PolicyTests().tracker(fixture.OwnedReader(held=False))
        tracker.process(fixture.events(),submit,fixture.PolicyTests.now)
        self.assertEqual(len(sent),1)
        self.assertIn('batch_id',tracker.requests[1])
        self.assertNotIn('native_fallback_counted',tracker.requests[1])
        self.assertIsNone(fixture.controller.policy.native_scope_reason('local',tracker.requests[1]))

if __name__=='__main__':unittest.main()
