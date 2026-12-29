#!/usr/bin/env python3
"""Black-box tests of the current runner/loader using ONLY authored rule text.
ZIPs below are authored loader contracts, not Host deployment evidence.
Runs in Python3: does NOT establish embedded Python2.3 ABI/runtime compatibility.
"""
from pathlib import Path
import argparse
import ast
import hashlib
import importlib.util
import json
import re
import sys
import tempfile
import types
import unittest
import zipfile

HERE=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--source', type=Path, default=HERE.parents[1], help='Source tree to test')
parser.add_argument('--output', type=Path, default=HERE/'results', help='Write reports outside the source tree if desired')
options=parser.parse_args()
ROOT=options.source.resolve()
OUT=options.output.resolve()
sys.dont_write_bytecode=True
spec=importlib.util.spec_from_file_location('review_test_boundaries',HERE/'test_runner_native_contract.py')
base=importlib.util.module_from_spec(spec);spec.loader.exec_module(base)
RUNNER=ROOT/'work/custom-kit/bf2oe_progression_runner.py'
LOADER=ROOT/'work/custom-kit/bf2oe_progression_loader.py'

class Bridge(base.CombinedBridge):
    def __init__(self):
        super().__init__();self.enabled=True;self.kind=2;self.api=2
        self.calls=[];self.published=[];self.observer=None
    def snapshot(self):
        self.calls.append(('snapshot',))
        return dict(enabled=self.enabled,epoch=self.epoch,progression_api=self.api,rule_kind=self.kind)
    def configure(self,enabled,kills,kind,traveler):
        self.calls.append(('configure',enabled,kills,kind,traveler))
        self.enabled,self.kind=enabled,kind;return True
    def reset(self,reason):
        self.calls.append(('reset',reason))
        if self.observer:self.observer()
        self.epoch+=1;return self.snapshot()
    def fail(self,*args):self.calls.append(('fail',)+args);self.failures.append(args);return True
    def publish(self,*args):self.published.append(args);return True
    def traveler_cancel(self,*args):self.calls.append(('cancel',)+args);return super().traveler_cancel(*args)

def fresh_runner():
    m=types.ModuleType('authored_loading_target')
    exec(compile(RUNNER.read_bytes(),str(RUNNER),'exec'),m.__dict__,m.__dict__)
    return m

class Installation(unittest.TestCase):
    def setUp(self):
        self.m=fresh_runner();self.h=base.Host();self.b=Bridge()
        self.probe=types.ModuleType('authored_rule_probe');self.probe.executions=[]
        self.previous_probe=sys.modules.get('authored_rule_probe')
        sys.modules['authored_rule_probe']=self.probe
    def tearDown(self):
        if self.previous_probe is None:sys.modules.pop('authored_rule_probe',None)
        else:sys.modules['authored_rule_probe']=self.previous_probe
    def config(self,unlock=None,traveler=None):
        return dict(enabled=True,kills_per_level=1,traveler_kills_per_level=1,rule_mode='combined',
                    effective_rules=[dict(id='unlock',kind='unlock',kills_per_level=1),dict(id='traveler',kind='traveler',kills_per_level=1)],
                    rule_sources=dict(unlock=self.m.DEFAULT_SCRIPT if unlock is None else unlock,
                                      traveler=self.m.DEFAULT_TRAVELER_SCRIPT if traveler is None else traveler))
    def install(self,config=None):
        manager=self.m.install(config or self.config(),self.b,self.h,base.BF2)
        manager.onGameStatusChanged(base.States.Playing);return manager
    def kill(self,manager):manager.onPlayerSpawn(base.Player(2,2),None);manager.onPlayerKilled(base.Player(2,2),base.Player(),base.Named('rifle'),None,None)
    def with_pending_old(self):
        old=self.install();self.kill(old)
        timer,data=next(iter(old.runners[1].traveler_timers.values()))
        return old,timer,data
    def assert_preserved(self,old,timer,count):
        self.assertIs(self.m._runner,old);self.assertTrue(old.enabled);self.assertFalse(timer.destroyed)
        self.assertEqual(sum(x[0]=='reset' for x in self.b.calls),count)
        self.assertEqual(len(self.h.registration),8)
    def test_preparation_never_evaluates_or_mutates_bridge(self):
        text="import authored_rule_probe\nauthored_rule_probe.executions.append('traveler')\n"+self.m.DEFAULT_TRAVELER_SCRIPT
        before=self.b.calls[:];prepared=self.m.prepare(self.config(traveler=text),self.b)
        self.assertIsNotNone(prepared)
        self.assertEqual(self.probe.executions,[])
        self.assertFalse(any(c[0] in ('configure','reset','fail','cancel') for c in self.b.calls[len(before):]))
        self.assertEqual(self.h.registration,[])
    def test_preparation_does_not_treat_disabled_native_as_invalid_contract(self):
        self.b.enabled=False
        self.assertIsNotNone(self.m.prepare(self.config(),self.b))
        self.assertFalse(any(c[0]=='reset' for c in self.b.calls))
    def test_bad_config_preserves_old_until_preparation_succeeds(self):
        for change in ('threshold','enabled_type','unknown_kind','missing_source'):
            with self.subTest(change=change):
                self.m=fresh_runner();self.h=base.Host();self.b=Bridge()
                old,timer,data=self.with_pending_old();cfg=self.config()
                count=sum(x[0]=='reset' for x in self.b.calls)
                if change=='threshold':cfg['effective_rules'][0]['kills_per_level']=0
                elif change=='enabled_type':cfg['enabled']='yes'
                elif change=='unknown_kind':cfg['effective_rules'][0]['kind']='not_a_rule'
                else:del cfg['rule_sources']['traveler']
                with self.assertRaises((ValueError,TypeError)):self.m.install(cfg,self.b,self.h,base.BF2)
                self.assert_preserved(old,timer,count)
    def test_missing_bridge_method_preserves_old(self):
        old,timer,data=self.with_pending_old();count=sum(x[0]=='reset' for x in self.b.calls)
        self.b.traveler_commit=None
        with self.assertRaises((ValueError,TypeError)):self.m.install(self.config(),self.b,self.h,base.BF2)
        self.assert_preserved(old,timer,count)
    def test_old_api_preserves_old(self):
        old,timer,data=self.with_pending_old();count=sum(x[0]=='reset' for x in self.b.calls);self.b.api=1
        with self.assertRaises((ValueError,TypeError)):self.m.install(self.config(),self.b,self.h,base.BF2)
        self.assert_preserved(old,timer,count)
    def test_optional_traveler_status_absence_is_not_action_failure(self):
        self.b.traveler_status=None;manager=self.install();self.kill(manager)
        traveler=manager.runners[1];self.assertFalse(traveler.failed)
        timer,data=next(iter(traveler.traveler_timers.values()))
        self.assertTrue(timer.callback(data));self.assertEqual(self.b.failures,[])
    def test_syntax_error_is_per_class_with_original_source_line(self):
        bad="def accept_kill(event):\n return True\n\ndef traveler_trigger(progress)\n return False\n"
        manager=self.install(self.config(traveler=bad));self.kill(manager)
        self.assertFalse(manager.runners[0].failed)
        self.assertTrue(manager.runners[1].failed)
        self.assertEqual(len(self.b.published),1)
        self.assertTrue(any(len(a)>2 and a[2]==1 for a in self.b.failures))
        self.assertTrue(any('source_line=4' in log and 'SyntaxError' in log for log in self.h.logs),self.h.logs)
    def test_unlock_compile_error_does_not_disable_traveler(self):
        manager=self.install(self.config(unlock='def malformed(\n'));self.kill(manager)
        self.assertTrue(manager.runners[0].failed)
        self.assertFalse(manager.runners[1].failed)
        self.assertEqual(manager.runners[1].traveler_kills,1)
        self.assertEqual(len(manager.runners[1].traveler_timers),1)
        self.assertTrue(any(len(a)>2 and a[2]==0 for a in self.b.failures))
    def test_top_level_eval_error_is_per_class(self):
        manager=self.install(self.config(traveler="raise RuntimeError('authored activation fault')\n"))
        self.kill(manager)
        self.assertFalse(manager.runners[0].failed);self.assertTrue(manager.runners[1].failed)
        self.assertEqual(len(self.b.published),1)
    def test_selected_source_evaluated_once_and_only_during_activation(self):
        text="import authored_rule_probe\nauthored_rule_probe.executions.append('traveler')\n"+self.m.DEFAULT_TRAVELER_SCRIPT
        cfg=self.config(traveler=text)
        self.m.prepare(cfg,self.b)
        self.assertEqual(self.probe.executions,[])
        self.install(cfg)
        self.assertEqual(self.probe.executions,['traveler'])
    def test_reinstall_stops_old_before_new_native_reset_and_registers_once(self):
        old,timer,data=self.with_pending_old()
        def check_old():
            self.assertFalse(old.enabled)
            self.assertTrue(timer.destroyed)
            self.assertFalse(old.runners[1].traveler_timers)
        self.b.observer=check_old
        new=self.install();self.assertIsNot(old,new)
        self.assertEqual(len(self.h.registration),8)
        self.assertFalse(timer.callback(data))
        self.assertEqual(self.b.commits,[])
        self.kill(new);self.assertEqual(new.runners[1].traveler_kills,1)
    def test_unlock_team_change_does_not_reset_combined_traveler(self):
        manager=self.install();self.kill(manager)
        actor=base.Player();actor.team=2
        epoch=self.b.epoch;resets=sum(c[0]=='reset' for c in self.b.calls)
        traveler=manager.runners[1];kills=traveler.traveler_kills;sequence=traveler.seq
        manager.onPlayerChangeTeams(actor,True)
        self.assertEqual(manager.runners[0].progress,{})
        self.assertEqual(manager.runners[0].seq,0)
        self.assertEqual((traveler.traveler_kills,traveler.seq),(kills,sequence))
        self.assertEqual(self.b.epoch,epoch)
        self.assertEqual(sum(c[0]=='reset' for c in self.b.calls),resets)
    def test_loadout_access_without_weapon_progression(self):
        now=[0]
        states=[]
        class Timer(base.Timer):
            def setRecurring(self, interval):self.interval=interval
        class Game(base.BF2):pass
        Game.Timer=Timer
        self.h.timer_getWallTime=lambda:now[0]
        self.b.loadout_access=states.append
        feedback=[]
        self.b.rule_feedback=lambda *args:feedback.append(args)
        host=(ROOT/'work/bf2-native/Host/Resources/CustomKitUnlockDocument.cs').read_text(encoding='utf-8-sig')
        script=json.loads(re.search(r'internal const string AccessScript=(".*?");',host).group(1))
        config=dict(enabled=False,effective_rules=[],access_minutes=3,access_kills=50,access_display=3,script=script)
        manager=self.m.install(config,self.b,self.h,Game)
        self.assertFalse(manager.enabled)
        self.m._status(base.States.Playing)
        old=manager.access.timer
        now[0]=90
        self.m._status(base.States.Paused)
        now[0]=300
        self.m._status(base.States.Playing)
        old.callback(old.data)
        now[0]=389
        current=manager.access.timer
        current.callback(current.data)
        self.assertEqual(states,[0])
        self.assertEqual(feedback[-1],(0,-1,179,180,0,50,3))
        now[0]=390
        current.callback(current.data)
        self.assertEqual(states,[0,2])
        now[0]=394
        current.callback(current.data)
        self.assertEqual(states,[0,2,1])
        self.m._reset(None)
        self.m._status(base.States.Playing)
        actor,victim=base.Player(),base.Player(2,2)
        for _ in range(49):
            self.m._spawn(victim,None)
            self.m._killed(victim,actor,None,None,None)
            self.m._killed(victim,actor,None,None,None)
        self.m._killed(actor,actor,None,None,None)
        self.m._killed(base.Player(3,1),actor,None,None,None)
        self.assertEqual(manager.access.kills,49)
        self.assertEqual(states[-1],0)
        self.m._revive(victim,None)
        self.m._killed(victim,actor,None,None,None)
        self.assertEqual(states[-1],2)
        self.assertFalse(self.b.published)
        self.m._status(base.States.EndGame)
        self.assertEqual(states[-1],0)
        self.assertEqual(manager.access.kills,0)

    def test_access_silent_unlock_has_no_notice(self):
        states=[]
        class Timer(base.Timer):
            def setRecurring(self, interval):self.interval=interval
        class Game(base.BF2):pass
        Game.Timer=Timer
        self.h.timer_getWallTime=lambda:0
        self.b.loadout_access=states.append
        script="# bf2oe:notice=off\ndef allow_loadout(p):\n    return p['kills'] >= 1\n"
        manager=self.m.install(dict(enabled=False,effective_rules=[],access_minutes=3,
                                   access_kills=1,script=script),self.b,self.h,Game)
        self.m._status(base.States.Playing)
        self.m._killed(base.Player(2,2),base.Player(),None,None,None)
        self.assertEqual(states,[0,1])
        self.assertIsNone(manager.access.timer)

    def test_round_scope_grant_and_death_reset(self):
        grants=[]
        self.b.loadout_grant=lambda *args:grants.append(args) or True
        script=("# bf2oe:scope=round\ndef accept_kill(event):\n    return event['is_enemy']\n"
                "def unlock_level(p):\n    return {'all': p['streak']>=2,'reset_on_death':True}\n")
        manager=self.install(self.config(unlock=script))
        player,victim=base.Player(),base.Player(2,2)
        for i in range(2):
            manager.onPlayerSpawn(victim,None)
            for _ in range(2):manager.onPlayerKilled(victim,player,None,None,None)
        runner=manager.runners[0]
        self.assertFalse(runner.failed,self.h.logs)
        self.assertEqual(runner.total_kills,2)
        self.assertEqual([g[2] for g in grants],[0,255])
        manager.onPlayerKilled(player,victim,None,None,None)
        self.assertEqual(grants[-1][2:],(0,0,''))
        self.assertEqual((runner.total_kills,runner.streak),(2,0))

    def test_round_grant_survives_team_switch_until_reset(self):
        grants,signals=[],[]
        self.b.loadout_grant=lambda *args:grants.append(args) or True
        self.b.grant_time=lambda epoch,seconds:signals.append(seconds) or True
        script=("\ufeff# bf2oe:scope=round\r\ndef accept_kill(event):\n    return True\ndef unlock_level(p):\n"
                "    return {'all': p['total_kills']>=2}\n")
        manager=self.install(self.config(unlock=script))
        player=base.Player()
        for _ in range(3):self.kill(manager)
        runner=manager.runners[0]
        self.assertEqual([g[2] for g in grants],[0,255])
        for new_team in (2,1):
            player.team=new_team
            manager.onPlayerChangeTeams(player,True)
            self.assertEqual(grants[-1][1:3],(new_team,255))
            self.assertEqual(signals[-1],-1)
        self.assertEqual(runner.total_kills,3)
        self.assertEqual(runner.streak,0)
        manager.onReset(None)
        self.assertFalse(runner.round_unlocked)
        self.assertEqual(runner.total_kills,0)
        self.kill(manager)
        self.assertEqual(grants[-1][2],0)

    def test_timed_grant_pause_and_stale_life_callbacks(self):
        grants,signals=[],[]
        now=[0]
        self.h.timer_getWallTime=lambda:now[0]
        self.b.loadout_grant=lambda *args:grants.append(args) or True
        self.b.grant_time=lambda epoch,seconds:signals.append(seconds) or True
        script=("def accept_kill(event):\n    return True\ndef unlock_level(p):\n"
                "    return {'slots':[2,3], 'seconds':30, 'reset_on_death':True}\n")
        manager=self.install(self.config(unlock=script))
        runner=manager.runners[0]
        self.kill(manager)
        old=runner.bonus_timer
        now[0]=12.5
        manager.onGameStatusChanged(base.States.Paused)
        manager.onGameStatusChanged(base.States.Paused)
        self.assertTrue(old.destroyed)
        now[0]=1000
        manager.onGameStatusChanged(base.States.Playing)
        current=runner.bonus_timer
        self.assertEqual(current.delay,17.5)
        self.assertEqual(signals,[30,18,18])
        old.callback(old.data)
        self.assertEqual(len(grants),1)
        manager.onPlayerKilled(base.Player(),None,None,None,None)
        self.assertEqual(grants[-1][2:],(0,0,''))
        self.assertTrue(current.destroyed)
        self.kill(manager)
        stale=runner.bonus_timer
        manager.onPlayerDisconnect(base.Player())
        manager.onPlayerConnect(base.Player())
        self.assertTrue(stale.destroyed)
        self.kill(manager)
        self.assertEqual(runner.total_kills,1)
        count=len(grants)
        stale.callback(stale.data)
        current.callback(current.data)
        self.assertEqual(len(grants),count)
        stale=runner.bonus_timer
        manager.onReset(None)
        stale.callback(stale.data)
        self.assertTrue(stale.destroyed)
        self.assertEqual(len(grants),count)
        self.assertFalse(runner.failed,self.h.logs)

    def test_access_pause_crossing_banner_deadline_and_reconnect(self):
        now,states=[0],[]
        class Timer(base.Timer):
            def setRecurring(self, interval):self.interval=interval
        class Game(base.BF2):pass
        Game.Timer=Timer
        self.h.timer_getWallTime=lambda:now[0]
        self.b.loadout_access=states.append
        cfg=dict(enabled=False,effective_rules=[],access_minutes=1,access_kills=1,
                 access_duration_ms=3500,script="def allow_loadout(p):\n    return p['kills']>=1\n")
        manager=self.m.install(cfg,self.b,self.h,Game)
        self.m._status(base.States.Playing)
        self.m._killed(base.Player(2,2),base.Player(),None,None,None)
        old=manager.access.timer
        now[0]=3.6
        self.m._status(base.States.Paused)
        now[0]=200
        self.m._status(base.States.Playing)
        self.assertEqual(states,[0,2,1])
        self.assertIsNone(manager.access.timer)
        self.m._disconnect(base.Player())
        self.m._connect(base.Player())
        self.assertIsNotNone(manager.access.timer)
        old.callback(old.data)
        self.assertEqual(states[-1],0)
        self.assertEqual(manager.access.kills,0)

    def test_failed_grant_reporting_does_not_break_traveler(self):
        feedback=[]
        self.b.rule_feedback=lambda *args:feedback.append(args)
        def broken(*args):raise RuntimeError('error transport failed')
        self.b.fail=broken
        manager=self.install(self.config(unlock="def accept_kill(e):\n    return True\ndef unlock_level(p):\n    return -1\n"))
        self.kill(manager)
        self.assertTrue(manager.runners[0].failed)
        self.assertEqual(manager.runners[1].traveler_kills,1)
        manager.onPlayerChangeTeams(base.Player(team=2),True)
        self.assertFalse(manager.runners[0].failed)
        self.assertEqual(feedback[-1][:2],(1,-1))

    def test_timed_grant_replacement_keeps_new_ticket(self):
        self.h.timer_getWallTime=lambda:0
        grants=[]
        self.b.loadout_grant=lambda *args:grants.append(args) or True
        script=("def accept_kill(event):\n    return True\ndef unlock_level(p):\n"
                "    return {'slots':[2,3], 'class_all':True, 'equipment':['kit_a'], 'seconds':30}\n")
        manager=self.install(self.config(unlock=script))
        self.kill(manager)
        runner=manager.runners[0]
        old=runner.bonus_timer
        self.kill(manager)
        timer=runner.bonus_timer
        self.assertEqual((runner.by_class[(1,2)],runner.by_weapon['rifle'],runner.team_kills[1]),(2,2,2))
        old.callback(old.data)
        self.assertEqual(grants[-1][2:],(6,4,'kit_a'))
        timer.callback(timer.data)
        self.assertEqual(grants[-1][2:],(0,0,''))
        self.assertFalse(runner.failed,self.h.logs)

    def test_grant_error_reports_rule_and_preserves_traveler(self):
        lines=[]
        self.b.rule_feedback=lambda *args:lines.append(args)
        manager=self.install(self.config(unlock="def accept_kill(e):\n    return True\ndef unlock_level(p):\n    return {'slots':[9]}\n"))
        self.kill(manager)
        self.assertTrue(manager.runners[0].failed)
        self.assertTrue(any(row[0]==1 and row[1]>=0 for row in lines))
        self.assertFalse(manager.runners[1].failed)

    def test_retail_tuple_without_index_keeps_sparse_progress(self):
        # Simulate the missing tuple API even on a modern test interpreter.
        class RetailTuple(tuple):
            @property
            def index(self):
                raise AttributeError("retail Python 2.3 has no tuple.index")
        self.m.tuple=RetailTuple
        self.b.match=lambda epoch,*args:dict(epoch=epoch,class_index=2,slot=3,
                                             is_primary=True,levels=[0,2,5])
        custom=("def accept_kill(event):\n    return True\n"
                "def unlock_level(progress):\n"
                "    levels = progress['levels']\n"
                "    return levels[min(progress['kills'] // 2, 2)]\n")
        manager=self.install(self.config(unlock=custom))
        for kills,level in enumerate((0,2,2,5,5),1):
            self.kill(manager)
            self.assertFalse(manager.runners[0].failed,self.h.logs)
            self.assertEqual(self.b.published[-1][-2:],(kills,level))
            self.assertEqual(manager.runners[0].progress[(1,3)],(kills,min(kills//2,2)))
        self.assertEqual(len(self.b.published),5)

    def test_disabled_sources_are_never_evaluated(self):
        cfg=self.config(unlock="raise RuntimeError('must not evaluate')",traveler="raise RuntimeError('must not evaluate')")
        cfg['enabled']=False;cfg['effective_rules']=[]
        self.m.install(cfg,self.b,self.h,base.BF2)
        self.assertEqual(self.b.failures,[]);self.assertEqual(self.h.registration,[])

class EventBoundaries(Installation):
    def test_entry_getters_are_sampled_once_for_both_rules(self):
        manager=self.install();calls=dict(actor_team=0,victim_team=0,kit=0,weapon=0,weapon_valid=0)
        class Actor(base.Player):
            def getTeam(self):calls['actor_team']+=1;return self.team
            def getKit(self):calls['kit']+=1;return base.Named(self.kit)
        class Victim(base.Player):
            def getTeam(self):calls['victim_team']+=1;return self.team
        class Weapon:
            def isValid(self):calls['weapon_valid']+=1;return True
            @property
            def templateName(self):calls['weapon']+=1;return 'rifle'
        manager.onPlayerKilled(Victim(2,2),Actor(),Weapon(),None,None)
        self.assertEqual(calls,dict(actor_team=1,victim_team=1,kit=1,weapon=1,weapon_valid=1))
        self.assertEqual(len(self.b.published),1);self.assertEqual(manager.runners[1].traveler_kills,1)
    def test_missing_weapon_keeps_traveler_but_rejects_unlock(self):
        manager=self.install();manager.onPlayerKilled(base.Player(2,2),base.Player(),None,None,None)
        self.assertFalse(manager.runners[0].progress);self.assertEqual(manager.runners[1].traveler_kills,1)
        self.assertTrue(all(not r.failed for r in manager.runners))
    def test_invalid_weapon_object_keeps_existing_traveler_contract(self):
        manager=self.install();weapon=base.Named('rifle');weapon.isValid=lambda:False
        manager.onPlayerKilled(base.Player(2,2),base.Player(),weapon,None,None)
        self.assertFalse(manager.runners[0].progress);self.assertEqual(manager.runners[1].traveler_kills,1)
        self.assertTrue(all(not r.failed for r in manager.runners))
    def test_missing_kit_unknown_class_does_not_invent_unlock_context(self):
        manager=self.install();actor=base.Player();actor.getKit=lambda:None
        self.b.traveler_context=lambda *a:None
        seen=[];manager.runners[1].accept=lambda event:(seen.append(event.copy()) or True)
        manager.onPlayerKilled(base.Player(2,2),actor,base.Named('rifle'),None,None)
        self.assertFalse(manager.runners[0].progress);self.assertEqual(manager.runners[1].traveler_kills,1)
        self.assertEqual(seen[0]['kit'],'');self.assertIsNone(seen[0]['class_index'])
    def test_same_event_reentry_from_first_rule_never_double_counts(self):
        manager=self.install();victim,actor,weapon=base.Player(2,2),base.Player(),base.Named('rifle')
        manager.runners[0].accept=lambda event:(manager.onPlayerKilled(victim,actor,weapon,None,None) or True)
        manager.onPlayerKilled(victim,actor,weapon,None,None)
        self.assertEqual(len(self.b.published),1);self.assertEqual(manager.runners[1].traveler_kills,1)
        self.assertEqual(len(self.b.events),1);self.assertEqual(len(manager.runners[1].traveler_timers),1)
    def test_capture_getter_reentry_does_not_duplicate_capture_or_events(self):
        manager=self.install();victim,actor,weapon=base.Player(2,2),base.Player(),base.Named('rifle');calls=[]
        def team():
            calls.append('team');manager.onPlayerKilled(victim,actor,weapon,None,None);return 1
        actor.getTeam=team;manager.onPlayerKilled(victim,actor,weapon,None,None)
        self.assertEqual(calls,['team']);self.assertEqual(len(self.b.published),1)
        self.assertEqual(manager.runners[1].traveler_kills,1)
    def test_death_cancels_old_ticket_before_missing_attacker_even_paused(self):
        manager,timer,data=self.with_pending_old();manager.onGameStatusChanged(base.States.Paused)
        manager.onPlayerKilled(base.Player(),None,None,None,None)
        self.assertTrue(timer.destroyed);self.assertFalse(timer.callback(data))
        self.assertFalse(manager.runners[1].traveler_timers);self.assertEqual(self.b.commits,[])
    def test_ack_reject_no_ticket_and_commit_false_remain_distinct(self):
        for result in (dict(accepted=False,ticket=0),dict(accepted=True,ticket=0)):
            with self.subTest(result=result):
                self.m=fresh_runner();self.h=base.Host();self.b=Bridge()
                self.b.traveler_event=lambda *a:result;manager=self.install();self.kill(manager)
                traveler=manager.runners[1]
                self.assertEqual(traveler.traveler_kills,int(result['accepted']))
                self.assertEqual(traveler.seq,int(result['accepted']))
                self.assertFalse(traveler.traveler_timers);self.assertFalse(traveler.failed)
        self.m=fresh_runner();self.h=base.Host();self.b=Bridge();manager,timer,data=self.with_pending_old()
        self.b.traveler_commit=lambda *a:False
        self.assertFalse(timer.callback(data));self.assertFalse(timer.callback(data))
        self.assertEqual(manager.runners[1].traveler_kills,1);self.assertFalse(manager.runners[1].failed)

class StaticParity(unittest.TestCase):
    def test_builtin_templates_and_generated_loader_match_exactly(self):
        m=fresh_runner();host=(ROOT/'work/bf2-native/Host/Resources/CustomKitUnlockDocument.cs').read_text()
        constants={k:json.loads(v) for k,v in re.findall(r'internal const string (\w+)=("(?:[^"\\]|\\.)*");',host)}
        self.assertEqual(constants['DefaultScript'],m.DEFAULT_SCRIPT)
        self.assertEqual(constants['TravelerScript'],m.DEFAULT_TRAVELER_SCRIPT)
        source=LOADER.read_text(encoding='ascii')
        # The native loader escapes each UTF-16 code unit as six ASCII bytes.
        bootstrap=(ROOT/'work/native/custom_kit_p349/python_bootstrap.hpp').read_text()
        self.assertIn('ProgressionBootstrapSource[sizeof(ProgressionPythonLoaderSource)+6*OwnedResourcePath::WideCapacity+32]',bootstrap)
        prefix=re.search(r'const char\* prefix="([^"]*)"',bootstrap).group(1)
        self.assertLessEqual(len(prefix.encode('ascii'))+2,32)  # closing quote and newline
        expected='// Generated from custom-kit/bf2oe_progression_loader.py.\nstatic const char ProgressionPythonLoaderSource[]='+json.dumps(source)+';\n'
        self.assertEqual((ROOT/'work/native/custom_kit_p349/python_loader_source.h').read_text(encoding='ascii'),expected)
    def test_embedded_api_help_matches_markdown(self):
        source=(ROOT/'work/bf2-native/CustomKitPythonApiDialog.cs').read_text()
        match=re.search(r'internal const string SourceMarkdown = @"((?:""|[^"])*)";',source,re.S)
        self.assertIsNotNone(match)
        self.assertEqual(match.group(1).replace('""','"'),(ROOT/'work/custom-kit/PYTHON_RULES_API.md').read_text())
    def test_finite_python23_incompatible_syntax_scan_not_runtime_proof(self):
        forbidden=(ast.IfExp,ast.With,ast.AsyncWith,ast.GeneratorExp,ast.Set,ast.SetComp,
                   ast.DictComp,ast.JoinedStr,ast.AnnAssign,ast.NamedExpr,ast.AsyncFunctionDef,
                   ast.YieldFrom,ast.Nonlocal,ast.Match)
        for path in (RUNNER,LOADER):
            tree=ast.parse(path.read_text())
            for node in ast.walk(tree):
                self.assertFalse(isinstance(node,forbidden),(path.name,type(node).__name__,getattr(node,'lineno',0)))
                if isinstance(node,ast.Try):self.assertFalse(node.handlers and node.finalbody,(path.name,node.lineno,'unified try-except-finally'))
                if isinstance(node,(ast.FunctionDef,ast.ClassDef)):self.assertFalse(node.decorator_list,(path.name,node.lineno,'decorator'))
                if isinstance(node,ast.ExceptHandler):self.assertIsNone(node.name,(path.name,node.lineno,'except as binding'))

class LoaderOrdering(Installation):
    """Use only the distinct loader tests, without repeating Installation cases."""
    def setUp(self):
        super().setUp();OUT.mkdir(parents=True,exist_ok=True);self.temp=tempfile.TemporaryDirectory(prefix='authored-bf2oe-pack-',dir=OUT)
        self.saved={name:sys.modules.get(name) for name in ('bf2oe_native','host','bf2','imp','bf2oe_progression_runtime')}
        sys.modules['bf2oe_native']=self.b;sys.modules['host']=self.h;sys.modules['bf2']=base.BF2
        imp=types.ModuleType('imp');imp.new_module=types.ModuleType;sys.modules['imp']=imp
        sys.modules.pop('bf2oe_progression_runtime',None)
    def tearDown(self):
        for name,value in self.saved.items():
            if value is None:sys.modules.pop(name,None)
            else:sys.modules[name]=value
        self.temp.cleanup();super().tearDown()
    def pack(self,enabled=True,traveler=None,runner=None):
        path=Path(self.temp.name)/'owned.zip'
        config="enabled = %r\nkills_per_level = 1\ntraveler_kills_per_level = 1\nrule_mode = 'combined'\neffective_rules = %r\n"%(enabled,[dict(id='unlock',kind='unlock',kills_per_level=1),dict(id='traveler',kind='traveler',kills_per_level=1)] if enabled else [])
        if not enabled:config=config.replace("rule_mode = 'combined'","rule_mode = 'unlock'")
        with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
            for name,data in [('config',config.encode()),('runner',runner or RUNNER.read_bytes()),('custom',self.m.DEFAULT_SCRIPT.encode()),('unlock',self.m.DEFAULT_SCRIPT.encode()),('traveler',(traveler or self.m.DEFAULT_TRAVELER_SCRIPT).encode())]:
                z.writestr('BF2OECKXP/rules/progression_'+name+'.py',data)
            z.comment=b'A'*64
        return path
    def load(self,path):
        ns={'_bf2oe_path':str(path)};exec(compile(LOADER.read_bytes(),str(LOADER),'exec'),ns,ns);return ns
    def test_runner_size_exception_does_not_expand_rule_limit(self):
        self.assertLessEqual(len(RUNNER.read_bytes()),131072)
        with self.assertRaisesRegex(ValueError, 'invalid owned rule entry'):
            self.load(self.pack(runner=b' '*131073))
        with self.assertRaisesRegex(ValueError, 'invalid owned rule entry'):
            self.load(self.pack(traveler=' '*65537))
        self.assertFalse(any(call[0]=='configure' for call in self.b.calls))
    def test_loader_source_mismatch_rejects_before_configure(self):
        stale=types.ModuleType('bf2oe_progression_runtime');stale._bf2oe_source=b'authored stale source'
        sys.modules['bf2oe_progression_runtime']=stale
        with self.assertRaises(ValueError):self.load(self.pack())
        self.assertFalse(any(c[0]=='configure' for c in self.b.calls))
    def test_loader_activates_when_previous_native_snapshot_is_disabled(self):
        self.b.enabled=False;self.b.kind=0
        self.load(self.pack())
        runtime=sys.modules['bf2oe_progression_runtime']
        self.assertTrue(runtime._runner.enabled)
        self.assertTrue(all(r.enabled and not r.failed for r in runtime._runner.runners))
        self.assertEqual(sum(c[0]=='configure' for c in self.b.calls),1)
        self.assertEqual(len(self.h.registration),8)
    def test_loader_one_syntax_error_does_not_suppress_healthy_rule(self):
        self.load(self.pack(traveler='def malformed(\n'))
        runtime=sys.modules['bf2oe_progression_runtime'];manager=runtime._runner
        self.assertFalse(manager.runners[0].failed);self.assertTrue(manager.runners[1].failed)
        self.assertEqual(sum(c[0]=='configure' for c in self.b.calls),1)

if __name__=='__main__':
    OUT.mkdir(parents=True,exist_ok=True)
    tests=unittest.defaultTestLoader.loadTestsFromTestCase(Installation)
    for name in ('test_entry_getters_are_sampled_once_for_both_rules','test_missing_weapon_keeps_traveler_but_rejects_unlock',
                 'test_invalid_weapon_object_keeps_existing_traveler_contract','test_missing_kit_unknown_class_does_not_invent_unlock_context',
                 'test_same_event_reentry_from_first_rule_never_double_counts','test_capture_getter_reentry_does_not_duplicate_capture_or_events',
                 'test_death_cancels_old_ticket_before_missing_attacker_even_paused','test_ack_reject_no_ticket_and_commit_false_remain_distinct'):
        tests.addTest(EventBoundaries(name))
    tests.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(StaticParity))
    for name in ('test_runner_size_exception_does_not_expand_rule_limit','test_loader_source_mismatch_rejects_before_configure','test_loader_activates_when_previous_native_snapshot_is_disabled','test_loader_one_syntax_error_does_not_suppress_healthy_rule'):
        tests.addTest(LoaderOrdering(name))
    result=unittest.TextTestRunner(verbosity=2).run(tests)
    report=dict(tests=result.testsRun,failures=len(result.failures),errors=len(result.errors),source_sha256={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in (RUNNER,LOADER)},
                scope='Current production runner/loader; authored sources and authored owned ZIP contracts; explicit native/BF2 doubles; no Host generation, CPython2.3 ABI or game evidence.')
    (OUT/'runner_loading_contract_result.json').write_text(json.dumps(report,indent=2)+'\n')
    raise SystemExit(not result.wasSuccessful())
