#!/usr/bin/env python3
"""Focused integration regression. Executes only reviewed production Python and
self-authored host C++ fixture. Never opens game binaries or custom user rules.
Native progression/catalog/policy are real; CPython2.3 ABI, game engine, and UI
are NOT emulated. Traveler diagnostic probes deliberately use visible doubles.
"""
from pathlib import Path
import argparse
import ctypes as C
import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
import unittest

HERE=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--source', type=Path, default=HERE.parents[1], help='Source tree to test')
parser.add_argument('--output', type=Path, default=HERE/'results', help='Write reports outside the source tree if desired')
parser.add_argument('--baseline', action='store_true', help='Record expected R2 regressions; never use as candidate acceptance')
parser.add_argument('--strict', action='store_true', help='Explicit candidate mode (the default)')
options=parser.parse_args()
ROOT=options.source.resolve()
OUT=options.output.resolve()
STRICT=not options.baseline or options.strict
N=ROOT/'work/native/custom_kit_p349'
P=ROOT/'work/custom-kit/bf2oe_progression_runner.py'
sys.dont_write_bytecode=True
spec=importlib.util.spec_from_file_location('reviewed_runner',P)
module=importlib.util.module_from_spec(spec); spec.loader.exec_module(module)

class Named:
    def __init__(self,name):self.templateName=name
    def isValid(self):return True
class Player:
    def __init__(self,index=1,team=1,kit='US_Assault'):
        self.index,self.team,self.kit=index,team,kit
    def isValid(self):return True
    def isAIPlayer(self):return False
    def isRemote(self):return False
    def getTeam(self):return self.team
    def getKit(self):return Named(self.kit)
    def getPrimaryWeapon(self):raise AssertionError('held weapon is not event source')
class Timer:
    def __init__(self,callback,delay,repeat,data):
        self.callback,self.delay,self.repeat,self.data=callback,delay,repeat,data
        self.destroyed=False
    def destroy(self):self.destroyed=True
class States:Playing,Paused,EndGame=1,4,2
class BF2:GameStatus,Timer=States,Timer
class Host:
    def __init__(self):self.logs=[];self.registration=[];self.reject_diagnostics=False
    def log(self,value):
        if self.reject_diagnostics and ' native=' in value:raise RuntimeError('authored log fault')
        self.logs.append(value)
    def registerGameStatusHandler(self,*a):self.registration.append(('status',a))
    def registerHandler(self,*a):self.registration.append(a)

class RealProgressionBridge:
    """ctypes is a test transport, not the production CPython2.3 C ABI."""
    def __init__(self,native):self.native=native;self.failures=[]
    def snapshot(self):
        return dict(enabled=self.native.fixture_mode()!=0,epoch=self.native.fixture_epoch(),
                    progression_api=2,rule_kind=self.native.fixture_kind())
    def reset(self,reason):
        if not self.native.fixture_reset():raise RuntimeError('native reset rejected')
        return self.snapshot()
    def fail(self,epoch,code,kind=-1):
        self.failures.append((epoch,code,kind));return bool(self.native.fixture_fail(epoch,kind))
    def match(self,epoch,team,kit,weapon):
        cls,slot,count=C.c_uint(),C.c_uint(),C.c_uint();levels=(C.c_uint*65)()
        ok=self.native.fixture_match(epoch,team,kit.encode(),weapon.encode(),C.byref(cls),C.byref(slot),levels,C.byref(count))
        if not ok:return None
        return dict(epoch=epoch,class_index=cls.value,slot=slot.value,is_primary=slot.value==3,levels=list(levels[:count.value]))
    def publish(self,*args):return bool(self.native.fixture_publish(*args))

class NativeIntegration(unittest.TestCase):
    def setUp(self):
        native.fixture_init();self.host=Host();self.bridge=RealProgressionBridge(native)
        self.actor,self.victim=Player(),Player(2,2)
        self.r=module.Runner(self.host,BF2,self.bridge,True,2)
        self.r.onGameStatusChanged(States.Playing)
    def kill(self,weapon='pistol'):
        self.r.onPlayerSpawn(self.victim,None)
        self.r.onPlayerKilled(self.victim,self.actor,Named(weapon),None,None)
    def test_rule_event_reaches_real_gate_and_no_other_slot(self):
        self.assertFalse(native.fixture_allows(1,2,2,2))
        self.kill();self.kill()
        self.assertFalse(self.r.failed,self.host.logs)
        self.assertEqual(self.r.progress[(1,2)],(2,1))
        self.assertEqual(native.fixture_kills(1,2,2),2)
        self.assertEqual(native.fixture_level(1,2,2),2)
        self.assertTrue(native.fixture_allows(1,2,2,2))
        self.assertFalse(native.fixture_allows(1,2,3,2))
        self.assertTrue(native.fixture_allows(1,5,2,2))
    def test_actual_catalog_ambiguity_rejects_without_fake_success(self):
        native.fixture_ambiguous();self.kill()
        self.assertEqual(self.r.progress,{})
        self.assertEqual(native.fixture_seq(),0)
        self.assertFalse(self.r.failed)
    def test_delayed_event_source_slot_not_current_hand(self):
        self.kill('grenade');self.kill('grenade')
        self.assertTrue(native.fixture_allows(1,2,4,3))
        self.assertFalse(native.fixture_allows(1,2,3,1))
    def test_birth_death_class_and_duplicate_event_contract(self):
        self.kill();self.kill()
        self.r.onPlayerKilled(self.victim,self.actor,Named('rifle'),None,None)
        self.r.onPlayerKilled(self.actor,self.victim,Named('rifle'),None,None)
        self.r.onPlayerSpawn(self.actor,None)
        self.assertEqual(native.fixture_kills(1,2,2),2)
        self.assertEqual(native.fixture_kills(1,2,3),0)
        self.actor.kit='US_Medic';self.kill()
        self.assertEqual(native.fixture_kills(1,5,2),3)
        self.assertEqual(native.fixture_kills(1,2,2),3)
    def test_real_publish_sequence_rejection_never_advances_python(self):
        self.kill()
        native.fixture_publish(self.r.epoch,2,1,2,2,2,2)
        self.kill()  # Python still proposes seq=2/kills=2, now rejected by native.
        self.assertTrue(self.r.failed)
        self.assertEqual(self.r.progress,{})
        self.assertFalse(native.fixture_allows(1,2,2,2))
        self.assertEqual(native.fixture_mode(),3)
    def test_reentrant_reset_retires_stale_callback(self):
        self.r.accept=lambda event:(self.r.onReset(None) or True)
        before=self.r.epoch;self.kill()
        self.assertGreater(self.r.epoch,before)
        self.assertFalse(self.r.failed)
        self.assertEqual(native.fixture_seq(),0)
        self.assertEqual(self.r.progress,{})
    def kit_fault_preserves_unlock(self,property_fault):
        native.fixture_configure(2)
        self.bridge.traveler_context=lambda epoch,team,kit:dict(epoch=epoch,class_index=2)
        self.bridge.traveler_event=lambda *args:dict(accepted=True,ticket=0)
        self.bridge.traveler_commit=lambda *args:True
        self.bridge.traveler_cancel=lambda *args:True
        self.bridge.traveler_status=lambda:dict(reason='explicit traveler double')
        config=dict(enabled=True,effective_rules=[dict(kind='unlock',kills_per_level=1),dict(kind='traveler',kills_per_level=1)],
                    rule_sources=dict(unlock=module.DEFAULT_SCRIPT,traveler=module.DEFAULT_TRAVELER_SCRIPT))
        self.r=module.Manager(self.host,BF2,self.bridge,config)
        self.r.onGameStatusChanged(States.Playing);self.kill()
        self.assertTrue(native.fixture_allows(1,2,2,2))
        if property_fault:
            class BadKit:
                @property
                def templateName(self):raise RuntimeError('authored kit-name fault')
            self.actor.getKit=lambda:BadKit()
        else:
            def bad_kit():raise RuntimeError('authored getKit fault')
            self.actor.getKit=bad_kit
        self.r.onPlayerSpawn(self.victim,None)
        self.r.onPlayerKilled(self.victim,self.actor,None,None,None)
        self.assertFalse(self.r.runners[0].failed,self.host.logs)
        self.assertTrue(self.r.runners[1].failed)
        self.assertTrue(native.fixture_allows(1,2,2,2),'unrelated Traveler source error closed earned native unlock gate')
        self.assertEqual(native.fixture_kills(1,2,2),1)
    def test_missing_weapon_kit_getter_fault_keeps_earned_native_unlock(self):
        self.kit_fault_preserves_unlock(False)
    def test_missing_weapon_kit_name_fault_keeps_earned_native_unlock(self):
        self.kit_fault_preserves_unlock(True)

class TravelerBridge:
    """Explicit traveler-only double for diagnostic fault isolation, not native proof."""
    def __init__(self):
        self.epoch,self.ticket=1,0;self.failures=[];self.events=[];self.commits=[];self.cancels=[]
        self.status_fault=False
    def snapshot(self):return dict(enabled=True,epoch=self.epoch,progression_api=2,rule_kind=1)
    def reset(self,reason):self.epoch+=1;return self.snapshot()
    def fail(self,*a):self.failures.append(a);return True
    def traveler_context(self,*a):return dict(epoch=self.epoch,class_index=2)
    def traveler_event(self,*a):
        self.events.append(a);self.ticket+=1;return dict(accepted=True,ticket=self.ticket)
    def traveler_cancel(self,*a):self.cancels.append(a);return True
    def traveler_commit(self,*a):self.commits.append(a);return True
    def traveler_status(self):
        if self.status_fault:raise RuntimeError('authored status fault')
        return dict(reason='explicit test double')

observations=[]
class DiagnosticRegression(unittest.TestCase):
    def probe(self,stage,target):
        h,b=Host(),TravelerBridge();r=module.Runner(h,BF2,b,True,1,rule_mode='traveler')
        r.onGameStatusChanged(States.Playing)
        def fault():
            if target=='status':b.status_fault=True
            else:h.reject_diagnostics=True
        if stage=='accepted':fault()
        r.onPlayerKilled(Player(2,2),Player(),Named('rifle'),None,None)
        result=None
        if stage=='committed':
            timer,data=next(iter(r.traveler_timers.values()));fault();result=timer.callback(data)
        observed=dict(stage=stage,target=target,event_accepted=len(b.events),native_commit_calls=len(b.commits),
                      runner_failed=r.failed,kills=r.traveler_kills,sequence=r.seq,
                      pending_timers=len(r.traveler_timers),failure_calls=len(b.failures),callback_result=result)
        observations.append(observed)
        # Desired invariant: observability failures cannot undo accepted work.
        self.assertFalse(r.failed,observed)
        self.assertEqual(r.traveler_kills,1,observed)
        if stage=='committed':self.assertTrue(result,observed)
        else:self.assertEqual(len(r.traveler_timers),1,observed)
    @unittest.expectedFailure
    def test_accepted_event_survives_status_fault(self):self.probe('accepted','status')
    @unittest.expectedFailure
    def test_accepted_event_survives_log_fault(self):self.probe('accepted','log')
    @unittest.expectedFailure
    def test_committed_swap_survives_status_fault(self):self.probe('committed','status')
    @unittest.expectedFailure
    def test_committed_swap_survives_log_fault(self):self.probe('committed','log')

class CombinedBridge(TravelerBridge):
    def snapshot(self):
        result=super().snapshot();result['rule_kind']=2;return result
    def match(self,epoch,team,kit,weapon):
        return dict(epoch=epoch,class_index=2,slot=3,is_primary=True,levels=[0,1])
    def publish(self,*args):return True

class CombinedSnapshot(unittest.TestCase):
    def setUp(self):
        self.h,self.b=Host(),CombinedBridge()
        config=dict(enabled=True,effective_rules=[dict(kind='unlock',kills_per_level=1),dict(kind='traveler',kills_per_level=1)],
                    rule_sources=dict(unlock=module.DEFAULT_SCRIPT,traveler=module.DEFAULT_TRAVELER_SCRIPT))
        self.m=module.Manager(self.h,BF2,self.b,config)
        self.m.onGameStatusChanged(States.Playing)
        self.a,self.v,self.w=Player(),Player(2,2),Named('rifle')
        self.seen=[]
        self.m.runners[1].accept=lambda event:(self.seen.append(event.copy()) or True)
    def send(self):self.m.onPlayerKilled(self.v,self.a,self.w,None,None)
    @unittest.expectedFailure
    def test_both_rules_see_entry_facts_even_after_first_callback(self):
        def accept(event):
            self.a.kit='US_Medic';self.w.templateName='changed_rifle'
            return True
        self.m.runners[0].accept=accept;self.send()
        observation=dict(stage='combined_snapshot',traveler_seen=self.seen)
        observations.append(observation)
        self.assertEqual(self.seen[0]['kit'],'US_Assault',observation)
        self.assertEqual(self.seen[0]['weapon'],'rifle',observation)
    def test_callback_dictionary_mutation_is_already_isolated(self):
        def accept(event):event['weapon']='changed_dictionary';event['team']=2;return True
        self.m.runners[0].accept=accept;self.send()
        self.assertEqual(self.seen[0]['weapon'],'rifle')
        self.assertEqual(self.seen[0]['team'],1)
    def test_epoch_reset_in_first_rule_stops_second_rule(self):
        self.m.runners[0].accept=lambda event:(self.m.onReset(None) or True)
        self.send()
        self.assertEqual(self.seen,[])
        self.assertEqual(self.b.events,[])
        self.assertTrue(all(not r.progress and not r.traveler_timers for r in self.m.runners))

if __name__=='__main__':
    OUT.mkdir(parents=True,exist_ok=True)
    source=(HERE/'runner_native_contract_fixture.cpp.in').read_text()
    catalog=(N/'progression_catalog.hpp').read_text()
    assert catalog.count('*(U*)0x91c250')==1
    with tempfile.TemporaryDirectory(prefix='bf2oe-review-authored-') as temp:
        temp=Path(temp);(temp/'catalog_host.hpp').write_text(catalog.replace('*(U*)0x91c250','WeaponType'))
        (temp/'fixture.cpp').write_text(source)
        command=['g++','-shared','-fPIC','-std=c++17','-Wno-unknown-pragmas','-I'+str(N),str(temp/'fixture.cpp'),'-o',str(temp/'fixture.so')]
        subprocess.run(command,check=True)
        native=C.CDLL(str(temp/'fixture.so'))
        native.fixture_match.argtypes=[C.c_uint,C.c_uint,C.c_char_p,C.c_char_p]+[C.POINTER(C.c_uint)]*4
        classes=(NativeIntegration,DiagnosticRegression,CombinedSnapshot)
        if STRICT:
            for test_class in classes:
                for name in dir(test_class):
                    method=getattr(test_class,name)
                    if callable(method) and getattr(method,'__unittest_expecting_failure__',False):
                        method.__unittest_expecting_failure__=False
        suite=unittest.TestSuite(unittest.defaultTestLoader.loadTestsFromTestCase(t) for t in classes)
        result=unittest.TextTestRunner(verbosity=2).run(suite)
    hashes={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [P,N/'unlock_policy.hpp',N/'progression.hpp',N/'progression_catalog.hpp']}
    report=dict(tests=result.testsRun,failures=len(result.failures),errors=len(result.errors),known_regressions=len(result.expectedFailures),strict=STRICT,
                unexpected_successes=len(result.unexpectedSuccesses),native_integration_cases=8,observations=observations,source_sha256=hashes,
                scope='Actual Runner -> authored ctypes transport -> actual native catalog/policy/progression -> actual admission gate; diagnostic probes separately use explicit traveler doubles. No production CPython2.3 ABI, BF2 binaries, or game execution.')
    (OUT/'runner_native_contract_result.json').write_text(json.dumps(report,indent=2)+'\n')
    raise SystemExit(not result.wasSuccessful())
