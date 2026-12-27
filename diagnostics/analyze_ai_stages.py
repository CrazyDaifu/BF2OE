"""Classify main-thread AIDLL samples by the innermost recognized caller."""
from collections import Counter
import json
import argparse
from pathlib import Path
from analyze_ai_sight import read_stacks

# B420, AIDLL RVAs at the return instruction. A leaf PC is not a caller.
BOT_PHASES = {
    0xE9702: 'damage', 0xE9709: 'communication', 0xE972E: 'execution',
    0xE9735: 'navPoints', 0xE97A7: 'decision', 0xE97DB: 'pathfinding',
    0xE980F: 'hearing', 0xE9843: 'sensing',
}
MAIN_PHASES = {
    0x5FC78: 'strategy', 0x5FCB6: 'squads', 0x5FCC1: 'projectiles',
    0x5FCDD: 'botSchedulerOther', 0x5FCE8: 'mines', 0x5FCF6: 'vehicleDamage',
    0x108B: 'aiUpdateOther',
}


def phase(stack, base, size):
    for pc in stack[1:]:
        rva = pc - base
        name = BOT_PHASES.get(rva) or MAIN_PHASES.get(rva)
        if name:
            return name
    if any(base <= pc < base+size for pc in stack):
        return 'unattributed'
    return None


def stage_summary(stacks, base, size):
    phases, leaves, sensing = Counter(), Counter(), Counter()
    total = 0
    for stack in stacks:
        if not stack:
            continue
        total += 1
        name = phase(stack, base, size)
        if name is None:
            continue
        phases[name] += 1
        if base <= stack[0] < base+size:
            leaves[name] += 1
        if name == 'sensing':
            part = 'other'
            for pc in stack[1:]:
                if pc == base+0xE9843:
                    break
                if pc in (base+0xE8A92, base+0xE8AAC):
                    part = 'first' if pc == base+0xE8A92 else 'second'
                    break
            sensing[part] += 1
    return dict(usable=total, touched=sum(phases.values()), phases=phases,
                leafInModule=leaves, sensingCallbacks=sensing)


def analyze(lines, pid):
    exe, dll, tid, samples, stacks, _ = read_stacks(lines, pid)
    base, size, _ = dll
    report = stage_summary(stacks[tid], base, size)
    if not report['usable']:
        raise ValueError('No usable stacks on the most sampled thread')
    report.update(pid=pid, tid=tid, samples=samples, missing=samples-report['usable'],
                  identity='image-metadata-only', exe=list(map(hex,exe)), aidll=list(map(hex,dll)))
    return report


CHILDREN = {
    'tick': ('strategy', 'squads', 'projectiles', 'scheduler', 'mines', 'vehicles'),
    'scheduler': tuple(BOT_PHASES.values()),
    'sensing': ('see', 'updateSensing'),
}


def timing_summary(lines, first, last):
    """Cumulative owner-thread counters sampled at frame boundaries."""
    lines = iter(lines)
    tag, pid, tid, frequency, _, _ = next(lines).split()
    frequency = int(frequency)
    if tag != 'init' or frequency <= 0 or first >= last:
        raise ValueError('invalid capture header or interval')
    keys = {'tick', *(key for group in CHILDREN.values() for key in group)}
    windows = []
    for line in lines:
        tag, ms, sim, cycles, qpc, other, errors, *values = line.split()
        ms = int(ms)
        if not first <= ms <= last:
            continue
        if tag != 't' or int(other) or int(errors):
            raise ValueError('cross-thread or invalid timing')
        data = {}
        for pair in values:
            key, raw = pair.split('=')
            count, cpu, wall, peak = map(int, raw.split(','))
            if key in data or min(count, cpu, wall, peak) < 0:
                raise ValueError('invalid stage counters')
            data[key] = count, cpu, wall
        if data.keys() != keys:
            raise ValueError('incomplete stage set')
        current = ms, float(sim), int(cycles), int(qpc), data
        if windows:
            prev = windows[-1]
            if not all(a < b for a, b in zip(prev[:4], current[:4])):
                raise ValueError('clock reset or paused simulation')
            if any(a > b for k in keys for a, b in zip(prev[4][k], data[k])):
                raise ValueError('counter reset')
        windows.append(current)
    if len(windows) < 2 or windows[0][0] != first or windows[-1][0] != last:
        raise ValueError('missing interval boundaries')
    a, b = windows[0], windows[-1]
    owner = b[2]-a[2]
    delta = {key: tuple(y-x for x, y in zip(a[4][key], b[4][key])) for key in sorted(keys)}
    total = delta['tick'][1]
    if not 0 < total <= owner or not delta['tick'][0]:
        raise ValueError('invalid AI interval')
    for parent, children in CHILDREN.items():
        if sum(delta[k][1] for k in children) > delta[parent][1]:
            raise ValueError('overlapping child counters')
    return dict(pid=int(pid), tid=int(tid), seconds=(b[3]-a[3])/frequency, ownerCycles=owner,
                stages={key: dict(calls=n, cycles=c, ownerPct=100*c/owner, tickPct=100*c/total,
                                  wallMs=w*1000/frequency) for key, (n,c,w) in delta.items()})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--pid', type=int, help='read xperf dumper CSV with stack time shifting')
    mode.add_argument('--interval', type=int, nargs=2, help='read private timer log between two exact tick stamps')
    args = parser.parse_args()
    if args.interval:
        with args.trace.open(encoding='ascii') as stream:
            result = timing_summary(stream, *args.interval)
    else:
        with args.trace.open('rb') as stream:
            result = analyze(stream, args.pid)
    print(json.dumps(result, indent=2))
