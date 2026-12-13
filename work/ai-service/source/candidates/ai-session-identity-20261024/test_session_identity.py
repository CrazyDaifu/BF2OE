"""Identity/rate tests with synthetic small snapshots; no game or worker."""
from copy import deepcopy
import unittest
from unittest.mock import patch

from session_identity import (RateConsumer, create_session_identity, new_run_id,
                              session_nonce)


class Clock:
    def __init__(self): self.value = 100_000_000_000
    def __call__(self): return self.value
    def step(self, seconds=1): self.value += int(seconds*1e9)


class SessionIdentityTests(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        self.pid = 49872
        self.ticks = 134372723459501163
        self.identity = create_session_identity(self.pid, self.ticks)
        self.consumer = RateConsumer(clock_ns=self.clock)

    def snapshot(self, count=10, seq=1, *, identity=None, pid=None, ticks=None, complete=True):
        pid = self.pid if pid is None else pid
        ticks = self.ticks if ticks is None else ticks
        identity = identity or self.identity
        return dict(schemaVersion=2, sourceKind='reference-live',
            sessionId=identity['session_id'], process=dict(pid=pid,creationTicks=str(ticks)),
            sequence=seq, monotonicNs=str(self.clock()), state='running',
            snapshotComplete=complete,
            lanes={lane:dict(counters=dict(dispatched=count,successAdopted=count,
                successfulNodes=count*2,publishedAwaitingProof=5,workerPendingBatches=3))
                for lane in ('local','cluster')},
            transport={lane:dict(engineRemoteReadCalls=count*4) for lane in ('local','cluster')})

    def test_independent_run_same_round_and_restart_have_unique_identity(self):
        run = new_run_id()
        within = [create_session_identity(self.pid,self.ticks,run_id=run) for _ in range(40)]
        separate = [create_session_identity(self.pid,self.ticks) for _ in range(40)]
        all_values = within + separate
        self.assertEqual(len({x['session_id'] for x in all_values}),80)
        self.assertEqual(len({x['run_id'] for x in within}),1)
        self.assertEqual(len({x['run_id'] for x in separate}),40)
        for value in all_values:
            config=dict(pid=self.pid,creation_ticks=self.ticks,round_name='round-1',**value)
            self.assertEqual(session_nonce(config),value['session_nonce'])

    def test_lane_consumes_same_identity_without_uuid_generation(self):
        config=dict(pid=self.pid,creation_ticks=self.ticks,**self.identity)
        with patch('session_identity.uuid.uuid4',side_effect=AssertionError('lane created identity')):
            self.assertEqual(session_nonce(config),self.identity['session_nonce'])
            self.assertEqual(session_nonce(dict(config)),self.identity['session_nonce'])

    def test_identity_tampering_and_old_round_nonce_are_rejected(self):
        config=dict(pid=self.pid,creation_ticks=self.ticks,**self.identity)
        changes=({'pid':self.pid+1},{'creation_ticks':self.ticks+1},
                 {'run_id':new_run_id()},{'session_nonce':'round-1'},
                 {'session_id':'other-session'})
        for change in changes:
            with self.subTest(change=change), self.assertRaises(ValueError):
                session_nonce(dict(config,**change))

    def test_rates_use_accepted_sample_interval_and_exclude_gauges(self):
        before=self.snapshot(10)
        frozen=deepcopy(before)
        first=self.consumer.accept(before)
        self.assertTrue(first['accepted']);self.assertTrue(first['baselineReset'])
        self.assertIsNone(first['ratesPerSecond']['local']['dispatched'])
        self.clock.step()
        second=self.consumer.accept(self.snapshot(14,2))
        self.assertEqual(second['intervalSeconds'],1)
        self.assertEqual(second['ratesPerSecond']['local']['dispatched'],4)
        self.assertEqual(second['ratesPerSecond']['local']['successfulNodes'],8)
        self.assertEqual(second['transportRatesPerSecond']['cluster']['engineRemoteReadCalls'],16)
        self.assertNotIn('workerPendingBatches',second['ratesPerSecond']['local'])
        self.assertNotIn('publishedAwaitingProof',second['ratesPerSecond']['local'])
        self.assertEqual(before,frozen)

    def test_independent_run_same_round_resets_instead_of_negative_rate(self):
        self.consumer.accept(self.snapshot(100))
        self.clock.step()
        other=create_session_identity(self.pid,self.ticks)
        reset=self.consumer.accept(self.snapshot(1,identity=other))
        self.assertTrue(reset['accepted']);self.assertEqual(reset['resetReason'],'identity_changed')
        self.assertIsNone(reset['ratesPerSecond']['local']['dispatched'])
        self.clock.step()
        value=self.consumer.accept(self.snapshot(3,2,identity=other))
        self.assertEqual(value['ratesPerSecond']['local']['dispatched'],2)

    def test_pid_reuse_and_different_pid_reset(self):
        self.consumer.accept(self.snapshot())
        for pid,ticks in ((self.pid,self.ticks+1),(self.pid+1,self.ticks+1)):
            self.clock.step()
            identity=create_session_identity(pid,ticks)
            value=self.consumer.accept(self.snapshot(0,identity=identity,pid=pid,ticks=ticks))
            self.assertTrue(value['accepted'])
            self.assertEqual(value['resetReason'],'identity_changed')
            self.assertIsNone(value['ratesPerSecond']['local']['dispatched'])

    def test_retired_session_cannot_take_over_with_late_fresh_sample(self):
        self.consumer.accept(self.snapshot())
        self.clock.step()
        other=create_session_identity(self.pid,self.ticks)
        self.consumer.accept(self.snapshot(1,identity=other))
        self.clock.step()
        late=self.consumer.accept(self.snapshot(12,2))
        self.assertEqual(late['reason'],'retired_session')
        accepted=self.consumer.accept(self.snapshot(5,2,identity=other))
        self.assertEqual(accepted['ratesPerSecond']['local']['dispatched'],4)

    def test_stale_future_and_duplicate_samples_do_not_advance_baseline(self):
        self.consumer.accept(self.snapshot())
        stale=self.snapshot(11,2)
        self.clock.step(4)
        self.assertEqual(self.consumer.accept(stale)['reason'],'stale')
        future=self.snapshot(11,2);future['monotonicNs']=str(self.clock()+10_000_000)
        self.assertEqual(self.consumer.accept(future)['reason'],'future_sample')
        self.assertEqual(self.consumer.accept(self.snapshot(11,1))['reason'],'out_of_order_sequence')
        good=self.consumer.accept(self.snapshot(14,2))
        self.assertTrue(good['accepted'])
        self.assertEqual(good['intervalSeconds'],4)
        self.assertEqual(good['ratesPerSecond']['local']['dispatched'],1)

    def test_sample_time_order_applies_within_and_between_sessions(self):
        self.consumer.accept(self.snapshot())
        backward=self.snapshot(11,2);backward['monotonicNs']=str(self.clock()-100_000)
        self.assertEqual(self.consumer.accept(backward)['reason'],'nonmonotonic_sample_time')
        self.clock.step()
        other=create_session_identity(self.pid,self.ticks)
        older=self.snapshot(0,identity=other);older['monotonicNs']=str(99_900_000_000)
        self.assertEqual(self.consumer.accept(older)['reason'],'nonmonotonic_sample_time')
        self.assertTrue(self.consumer.accept(self.snapshot(12,2))['accepted'])

    def test_same_tick_forced_final_state_updates_and_freshness(self):
        self.consumer.accept(self.snapshot(10))
        for seq,state in ((2,'stopping'),(3,'stopped')):
            snapshot=self.snapshot(10,seq);snapshot['state']=state
            accepted=self.consumer.accept(snapshot)
            self.assertTrue(accepted['accepted'])
            self.assertEqual(accepted['resetReason'],'same_timestamp')
            self.assertIsNone(accepted['intervalSeconds'])
            self.assertIsNone(accepted['ratesPerSecond']['local']['dispatched'])
        self.assertEqual(self.consumer.accept(snapshot)['reason'],'out_of_order_sequence')
        self.clock.step(3)
        self.assertEqual(self.consumer.accept(snapshot)['reason'],'stale')

    def test_unknown_and_incomplete_snapshots_never_turn_into_zero_rates(self):
        self.consumer.accept(self.snapshot())
        self.clock.step()
        incomplete=self.snapshot(11,2,complete=False)
        incomplete['lanes']['local']['counters']={}
        value=self.consumer.accept(incomplete)
        self.assertTrue(value['accepted']);self.assertEqual(value['resetReason'],'incomplete_snapshot')
        self.assertIsNone(value['ratesPerSecond']['local']['dispatched'])
        self.clock.step()
        value=self.consumer.accept(self.snapshot(20,3))
        self.assertEqual(value['resetReason'],'after_incomplete_snapshot')
        self.assertIsNone(value['ratesPerSecond']['local']['dispatched'])
        self.clock.step()
        value=self.consumer.accept(self.snapshot(22,4))
        self.assertEqual(value['ratesPerSecond']['local']['dispatched'],2)
        self.assertIsNone(value['ratesPerSecond']['cluster']['terminalReleased'])

    def test_same_session_counter_regression_is_visible_and_keeps_baseline(self):
        self.consumer.accept(self.snapshot())
        self.clock.step()
        self.assertEqual(self.consumer.accept(self.snapshot(1,2))['reason'],'counter_regression')
        good=self.consumer.accept(self.snapshot(14,2))
        self.assertTrue(good['accepted'])
        self.assertEqual(good['ratesPerSecond']['local']['dispatched'],4)

    def test_uint64_decimal_strings_preserve_small_deltas(self):
        value=2**53+1
        before=self.snapshot();before['lanes']['local']['counters']['dispatched']=str(value)
        self.consumer.accept(before)
        self.clock.step()
        after=self.snapshot(11,2);after['lanes']['local']['counters']['dispatched']=str(value+3)
        result=self.consumer.accept(after)
        self.assertEqual(result['ratesPerSecond']['local']['dispatched'],3)

    def test_postrun_malformed_and_noninteger_snapshots_are_rejected(self):
        postrun=self.snapshot();postrun['sourceKind']='reference-postrun'
        self.assertEqual(self.consumer.accept(postrun)['reason'],'not_live_source')
        cases=[]
        bad=self.snapshot();bad['process']['creationTicks']=str(self.ticks+1);cases.append(bad)
        bad=self.snapshot();bad['sequence']=1.5;cases.append(bad)
        bad=self.snapshot();bad['lanes']['local']['counters']['dispatched']=True;cases.append(bad)
        bad=self.snapshot();bad['lanes']['local']['counters']['dispatched']=str(2**64);cases.append(bad)
        bad=self.snapshot();del bad['lanes'];cases.append(bad)
        for value in cases:
            self.assertEqual(self.consumer.accept(value)['reason'],'invalid_snapshot')
        self.assertEqual(self.consumer.accept(self.snapshot())['resetReason'],'first_sample')

    def test_retired_memory_is_bounded_and_old_timestamp_still_rejected(self):
        consumer=RateConsumer(clock_ns=self.clock,retired_capacity=2)
        old=self.snapshot()
        consumer.accept(old)
        for _ in range(5):
            self.clock.step(.1)
            consumer.accept(self.snapshot(identity=create_session_identity(self.pid,self.ticks)))
        self.assertEqual(consumer.retired_session_count,2)
        self.assertEqual(consumer.accept(old)['reason'],'nonmonotonic_sample_time')


if __name__ == '__main__':
    unittest.main(verbosity=2)
