"""手动模拟自己编写的配装规则。显式运行脚本，使用本机 Python 权限，不能隔离不可信代码。"""
import argparse
import sys
from pathlib import Path
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'work/custom-kit'))
import bf2oe_progression_runner as runtime


class Timer:
    def __init__(self, callback, delay, repeat, data):
        self.callback, self.data = callback, data
        self.due, self.interval = clock[0] + delay, 0
        timers.append(self)

    def setRecurring(self, interval):
        self.interval = interval

    def destroy(self):
        if self in timers:
            timers.remove(self)


class Probe:
    def snapshot(self):
        return dict(epoch=1, enabled=True, progression_api=2, rule_kind=int(args.kind == 'traveler'))

    def reset(self, reason):
        return self.snapshot()

    def fail(self, *detail):
        print('规则停用', detail)
        return True

    def match(self, epoch, team, kit, weapon):
        if weapon:
            return dict(epoch=epoch, class_index=2, slot=args.slot, is_primary=args.slot == 3,
                        levels=args.levels)

    def publish(self, epoch, seq, team, cls, slot, kills, level):
        print(clock[0], '秒，栏位', slot, '击杀', kills, '等级', level)
        return True

    def loadout_grant(self, epoch, team, slots, classes, codes):
        print(clock[0], '秒，额外授权', [i+1 for i in range(8) if slots & (1 << i)], '兵种掩码', classes, '装备', codes)
        return True

    def loadout_access(self, state):
        print(clock[0], '秒，界面', ['锁定','可用','解锁并提醒'][state])

    def traveler_context(self, epoch, team, kit):
        return dict(epoch=epoch, class_index=2)

    def traveler_event(self, epoch, seq, team, kills, trigger):
        return dict(accepted=True, ticket=seq if trigger else 0)

    def traveler_commit(self, epoch, ticket):
        print(clock[0], '秒，模拟换装', ticket)
        return True

    def traveler_cancel(self, epoch, ticket):
        return True


def player(index):
    return SimpleNamespace(index=index, isValid=lambda: True, isAIPlayer=lambda: False,
                           isRemote=lambda: False, getTeam=lambda: index,
                           getKit=lambda: SimpleNamespace(templateName='US_Assault'))


def advance():
    clock[0] += 1
    for timer in timers[:]:
        if timer in timers and timer.due <= clock[0]:
            timer.callback(timer.data)
            if timer.interval:
                timer.due += timer.interval
            else:
                timer.destroy()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-trusted', type=Path, required=True, help='只运行已审阅的本地 .py')
    parser.add_argument('--kind', choices=['unlock','access','traveler'], default='unlock')
    parser.add_argument('--kills', type=int, default=10)
    parser.add_argument('--threshold', type=int, default=5)
    parser.add_argument('--minutes', type=int, default=3)
    parser.add_argument('--wait', type=int, default=1, help='击杀结束后模拟等待秒数')
    parser.add_argument('--death-at', type=int, default=0)
    parser.add_argument('--weapon', default='pistol')
    parser.add_argument('--slot', type=int, choices=range(1,9), default=2)
    parser.add_argument('--levels', nargs='+', type=int, default=[0,2,5])
    args = parser.parse_args()
    clock, timers = [0], []
    game = SimpleNamespace(Timer=Timer, GameStatus=SimpleNamespace(Playing=1, Paused=4))
    host = SimpleNamespace(log=print, timer_getWallTime=lambda: clock[0])
    script = args.run_trusted.read_bytes()
    probe = Probe()
    if args.kind == 'access':
        rule = runtime.LoadoutAccess(host, game, probe, dict(script=script, access_minutes=args.minutes,
                                                           access_kills=args.threshold))
        rule.event('onGameStatusChanged', (1,))
    else:
        rule = runtime.Runner(host, game, probe, True, args.threshold, script, args.kind)
        rule.onGameStatusChanged(1)
    actor, victim = player(1), player(2)
    weapon = SimpleNamespace(templateName=args.weapon, isValid=lambda: True)
    for n in range(1, args.kills+1):
        advance()
        if args.kind == 'access':
            rule.event('onPlayerSpawn', (victim,None))
            rule.event('kill', ({'victim_index':2},))
        else:
            rule.onPlayerSpawn(victim,None)
            rule.onPlayerKilled(victim,actor,weapon,None,None)
            if n == args.death_at:
                rule.onPlayerKilled(actor,victim,weapon,None,None)
                rule.onPlayerSpawn(actor,None)
        if rule.failed:
            break
    for _ in range(args.wait):
        advance()
    sys.exit(int(rule.failed))
