# Authored Python 2.7 rule semantics fixture; no game/mod scripts.
import sys
import os
import types
import json
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = open(os.path.join(HERE, 'source-root.txt'), 'rb').read().decode('utf-8')
sys.path.insert(0, HERE)
import bf2oe_rule_chain_probe as probe
import bf2oe_native as bridge
probe.setup_shared()
module = types.ModuleType('authored_shared_unlock_runner')
source = open(os.path.join(ROOT, 'work/custom-kit/bf2oe_progression_runner.py'), 'rb').read()
eval(compile(source, 'authored-shared-unlock-runner', 'exec'), module.__dict__, module.__dict__)
checks = []
def check(value, label):
    if not value: raise AssertionError(label)
    checks.append(label)
    print('PASS ' + label)
class Named:
    def __init__(self, name): self.templateName = name
    def isValid(self): return True
class Player:
    def __init__(self, index, team, kit, remote=False, bot=False):
        self.index, self.team, self.kit, self.remote, self.bot = index, team, kit, remote, bot
    def isValid(self): return True
    def isAIPlayer(self): return self.bot
    def isRemote(self): return self.remote
    def getTeam(self): return self.team
    def getKit(self): return Named(self.kit)
class States:
    Playing, Paused, EndGame = 1, 4, 2
class BF2:
    GameStatus = States
class Host:
    def __init__(self): self.handlers, self.status, self.logs = {}, [], []
    def registerGameStatusHandler(self, callback): self.status.append(callback)
    def registerHandler(self, event, callback, *args): self.handlers[event] = callback
    def log(self, text): self.logs.append(text)
host = Host()
bridge.configure(True, 2, 0, 2)
manager = module.install(dict(enabled=True, kills_per_level=2, rule_mode='unlock',
    effective_rules=[dict(kind='unlock', kills_per_level=2)],
    rule_sources=dict(unlock=module.DEFAULT_SCRIPT)), bridge, host, BF2)
host.status[0](States.Playing)
actor = Player(1, 1, 'US_Assault')
victim = Player(2, 2, 'CH_Assault', remote=True)
def kill(name='pistol', attacker=None, rearm=True):
    if rearm: host.handlers['PlayerSpawn'](victim, None)
    host.handlers['PlayerKilled'](victim, actor if attacker is None else attacker, Named(name), None, None)
    check(not manager.runners[0].failed, 'callback-remains-valid-%d' % len(checks))
def gate(team, cls, slot, level): return probe.context_gate(team, cls, slot, level)
def state(team=1, cls=2, slot=2): return probe.context_state(team, cls, slot)
def change(team, kit):
    actor.team, actor.kit = team, kit
    host.handlers['PlayerChangeTeams'](actor, True)

check(not gate(1,2,2,2) and not gate(1,5,3,7), 'all-positive-weapon-levels-start-closed')
check(all(not gate(1,5,slot,7) for slot in (1,4,5,6,7,8)), 'other-equipment-starts-closed')
kill()
check(state()['kills']==1 and not gate(1,2,2,2), 'threshold-frequency-unchanged-first-kill-does-not-unlock')
check(all(not gate(1,5,slot,7) for slot in (1,4,5,6,7,8)), 'counting-alone-does-not-open-other-slots')
kill()
check(gate(1,2,2,2) and not gate(1,2,2,5), 'secondary-first-actual-level-only')
check(gate(1,5,2,3) and not gate(1,5,2,9), 'shared-step-projects-into-other-class-sparse-levels')
check(probe.borrowed_gate(1,5,2,3), 'class-projection-works-inside-the-existing-editor-directory-borrow')
check(not gate(1,2,3,1) and not gate(1,5,3,7), 'primary-keeps-its-own-count-and-gradual-unlock')
check(all(gate(1,cls,slot,64) for cls in (2,5) for slot in (1,4,5,6,7,8)), 'first-actual-unlock-opens-all-other-slots-across-classes-once')
notices=state()['notices']
actor.kit='US_Medic'
host.handlers['PlayerSpawn'](actor,None)
check(state(cls=5)['kills']==2 and gate(1,5,2,3), 'same-team-class-change-keeps-progress-before-another-kill')
check(state()['notices']==notices, 'class-change-does-not-repeat-unlock-notice')
kill('medic_pistol')
check(state(cls=5)['kills']==3 and not gate(1,5,2,9), 'new-class-continues-shared-counter-at-three')
kill('medic_pistol')
check(gate(1,5,2,9) and gate(1,2,2,5), 'fourth-shared-kill-unlocks-second-step-for-both-classes')
actor.kit='US_Assault'
host.handlers['PlayerSpawn'](actor,None)
check(state()['kills']==4 and gate(1,2,2,5), 'switching-back-does-not-revive-an-older-private-counter')
notices=state()['notices']
kill()
check(state()['kills']==5 and state()['notices']==notices, 'same-unlocked-level-produces-no-repeat-unlock-notice')
before=state()['kills']
kill(rearm=False)
check(state()['kills']==before, 'duplicate-kill-event-is-not-counted-or-published')

actor.kit='US_Medic'
kill('medic_rifle')
check(not gate(1,5,3,7) and state(slot=3)['kills']==1, 'primary-starts-its-independent-threshold')
kill('medic_rifle')
check(gate(1,5,3,7) and gate(1,2,3,1) and not gate(1,5,3,12), 'primary-shares-first-step-across-classes-without-skipping-grades')
check(state()['kills']==5, 'primary-kills-do-not-increment-secondary-counter')

before=state()['kills']
for other in (Player(7,1,'US_Assault',remote=True),Player(8,1,'US_Assault',bot=True),Player(9,1,'US_Assault')):
    kill(attacker=other)
    host.handlers['PlayerChangeTeams'](other,True)
check(state()['kills']==before and state()['team']==1, 'other-player-bot-and-remote-events-do-not-share-or-reset-local-progress')
host.handlers['PlayerKilled'](actor,victim,Named('pistol'),None,None)
host.handlers['PlayerSpawn'](actor,None)
host.handlers['PlayerRevived'](actor,None)
check(state()['kills']==before and gate(1,5,2,9), 'death-respawn-and-revive-preserve-same-team-progress')

change(2,'CH_Assault')
check(not gate(2,2,2,2) and not gate(1,2,2,2) and not gate(2,5,4,7), 'team-change-immediately-clears-weapons-and-first-unlock-for-both-team-views')
change(1,'US_Assault')
check(state()['kills']==0 and not gate(1,2,2,2), 'switch-back-without-a-kill-cannot-restore-the-old-team-progress')
change(2,'CH_Assault')
victim.team=1
kill();kill()
check(gate(2,2,2,2) and not gate(1,2,2,2), 'new-team-earns-only-its-new-progress')
change(1,'US_Assault')
victim.team=2
check(state()['kills']==0 and not gate(1,2,2,2) and not gate(2,2,2,2), 'second-switch-back-again-starts-zero-with-no-saved-team-cache')
kill();kill()
epoch=bridge.snapshot()['epoch']
host.handlers['Reset'](None)
check(bridge.snapshot()['epoch']>epoch and state()['kills']==0, 'new-round-clears-shared-counts')
check(not gate(1,2,2,2) and not gate(1,5,4,7), 'new-round-clears-weapon-grades-and-other-equipment-first-unlock')
check('PlayerChangeTeams' in host.handlers and len(host.status)==1, 'team-change-is-bound-through-the-shared-event-entry')
report=dict(status='PASS',assertions=len(checks),checks=checks,
    scope='Real private 2.7, frozen bridge, actual Runner/default rule/catalog/progression/admission; authored host/players/directory. No game or user rules.')
with open(os.path.join(HERE,'shared_unlock_result.json'),'wb') as stream:stream.write(json.dumps(report,indent=2).encode('utf-8'))
print('RESULT_SHARED_UNLOCK=PASS assertions='+str(len(checks)))
