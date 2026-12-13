"""Offline admission/fallback checks; this module never starts a product process."""
from pathlib import Path
import importlib.util
import sys
import unittest
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(1, str(HERE.parent/'ai-cluster-pending-20261023'))

import map_support
CLUSTER_RUNTIME_SPEC = importlib.util.spec_from_file_location('map_support_cluster_runtime',HERE/'cluster_runtime.py')
CLUSTER_RUNTIME = importlib.util.module_from_spec(CLUSTER_RUNTIME_SPEC)
CLUSTER_RUNTIME_SPEC.loader.exec_module(CLUSTER_RUNTIME)

LOCAL_CONTROLLER_PATH = HERE.parent/'ai-local-pending-host-20261024/controller.py'
LOCAL_CONTROLLER_SPEC = importlib.util.spec_from_file_location('map_support_local_controller',LOCAL_CONTROLLER_PATH)
LOCAL_CONTROLLER = importlib.util.module_from_spec(LOCAL_CONTROLLER_SPEC)
LOCAL_CONTROLLER_SPEC.loader.exec_module(LOCAL_CONTROLLER)


PAYLOAD = SimpleNamespace(OVERLAY_MAX=8192, MAX_CHECKS=67894, CHECK_BYTES=814728)


def cluster_entry(graph, selector, clusters=100, portals=20, weights=100):
    return dict(graph=graph, selector=selector, tree=graph+0x100,
        counts=dict(clusters=clusters, portals=portals, weights=weights),
        pointers=dict(clusters=graph+0x1000, portals=graph+0x2000, weights=graph+0x3000))


def event(kind, sequence, resource=0x30000, graph=0x50000, selector=1, owner=0x80000,
          async_held=False):
    row=dict(kind=kind, sequence_extended=sequence, w0=resource, tid=0x90000,
        w1=owner if kind == 1 or kind == 7 else graph,
        w2=0x70000, w3=graph, w4=3, w5=9, w10=graph if kind == 2 else owner,
        w11=0xA0000, w12=graph+0x100, w13=int(async_held), w14=selector)
    for index in range(6, 12):row['w'+str(index)]=index
    if kind == 2:row['w10']=selector
    elif kind in (1,7):row['w10']=owner
    return row


class MapSupportTests(unittest.TestCase):
    def test_local_lane_keeps_four_native_contexts_under_the_same_worker_cap(self):
        maps={(i,i*11):dict(entry=dict(tree=i,cost_object=i*11)) for i in range(1,6)}
        selected,fallbacks=map_support.select_mapping_prefix(maps)
        self.assertEqual(list(selected),[(i,i*11) for i in range(1,5)])
        self.assertEqual(fallbacks,{(5,55):'worker_map_limit'})

    def test_unregistered_local_map_is_counted_as_native_fallback(self):
        tracker=LOCAL_CONTROLLER.Tracker({},0x10000,object()).bind(0x10000)
        tracker._pending_snapshot={'rows':[]}
        request=dict(resource=0x50000,owner=0x60000,manager=0x70000,
            ready_event=dict(sequence_extended=1,tid=0x80000))
        reason=tracker._compatible(request,request['ready_event'],None)
        self.assertEqual(reason,'unprepared_map_or_cost')
        self.assertFalse(request['async_held'])
        self.assertEqual(tracker._pending_counts['native_fallback_requests'],1)
        self.assertEqual(tracker._pending_counts['native_fallback_unregistered'],1)

    def test_nine_maps_keeps_eight_native_contexts_and_marks_ninth_for_fallback(self):
        entries=[cluster_entry(0x50000+i*0x10000,i+1) for i in range(9)]
        selected,fallbacks=map_support.select_cluster_snapshot_maps(entries,PAYLOAD)
        self.assertEqual(len(selected),8)
        self.assertEqual(list(fallbacks),[(entries[8]['graph'],entries[8]['selector'])])
        self.assertEqual(fallbacks[(entries[8]['graph'],entries[8]['selector'])]['reason'],
            'worker_map_limit')

    def test_validation_capacity_and_overlay_capacity_prefer_native_path(self):
        oversized=cluster_entry(0x70000,1,clusters=4000,portals=0,weights=60000)
        overlay=cluster_entry(0x90000,2,clusters=8193,portals=0,weights=0)
        normal=cluster_entry(0xB0000,3)
        selected,fallbacks=map_support.select_cluster_snapshot_maps([oversized,overlay,normal],PAYLOAD)
        self.assertEqual(selected,[normal])
        self.assertEqual(fallbacks[(oversized['graph'],oversized['selector'])]['reason'],
            'validation_word_upper_bound')
        self.assertEqual(fallbacks[(overlay['graph'],overlay['selector'])]['reason'],
            'cluster_overlay_capacity')
        only_oversized,only_fallback=map_support.select_cluster_snapshot_maps([oversized],PAYLOAD)
        self.assertEqual(only_oversized,[])
        self.assertEqual(only_fallback[(oversized['graph'],oversized['selector'])]['reason'],
            'validation_word_upper_bound')

    def test_measured_42752_maps_fit_the_bounded_cluster_layout(self):
        counts=[dict(clusters=2074,portals=8854,weights=17383),
                dict(clusters=1088,portals=7444,weights=11610),
                dict(clusters=1088,portals=7444,weights=11610)]
        entries=[cluster_entry(0xC0000+i*0x10000,i,**c) for i,c in enumerate(counts)]
        selected,fallbacks=map_support.select_cluster_snapshot_maps(entries,PAYLOAD)
        self.assertEqual([e['graph'] for e in selected],[entry['graph'] for entry in entries])
        self.assertFalse(fallbacks)
        self.assertEqual(map_support.cluster_required_word_upper_bound(counts[0]),67894)
        self.assertEqual(67894*12,814728)

    def test_unheld_third_map_is_counted_and_retires_without_lane_stop(self):
        selected_entry=cluster_entry(0x50000,1)
        excluded_entry=cluster_entry(0x60000,2)
        excluded={(excluded_entry['graph'],excluded_entry['selector']):
            dict(reason='worker_map_limit',snapshot_index=1)}
        tracker=CLUSTER_RUNTIME.Tracker(object(),
            {(selected_entry['graph'],selected_entry['selector']):selected_entry}, {}, 0, excluded)
        first=event(1,1,graph=excluded_entry['graph'],selector=excluded_entry['selector'],owner=0x80000)
        ready=event(2,2,graph=excluded_entry['graph'],selector=excluded_entry['selector'],owner=0x80000)
        tracker.process([first,ready])
        request=tracker.requests[1]
        self.assertFalse(request['async_held'])
        self.assertEqual(request['native_fallback_reason'],'worker_map_limit')
        self.assertEqual(tracker.counts['native_fallback_requests'],1)
        self.assertEqual(tracker.counts['native_fallback_worker_map_limit'],1)
        stop_candidate=next((r for r in tracker.requests.values()
            if r.get('async_held') and r.get('not_dispatched') and not r.get('retired')),None)
        self.assertIsNone(stop_candidate)
        tracker.process([event(7,3,resource=request['resource'],owner=request['owner'])])
        next_request=event(1,4,resource=request['resource'],graph=excluded_entry['graph'],
            selector=excluded_entry['selector'],owner=request['owner'])
        next_ready=event(2,5,resource=request['resource'],graph=excluded_entry['graph'],
            selector=excluded_entry['selector'],owner=request['owner'])
        tracker.process([next_request,next_ready])
        self.assertEqual(tracker.counts['native_fallback_requests'],2)
        self.assertTrue(request['retired'])
        self.assertIs(tracker.active[request['resource']],tracker.requests[4])
        self.assertFalse(tracker.requests[4]['async_held'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
