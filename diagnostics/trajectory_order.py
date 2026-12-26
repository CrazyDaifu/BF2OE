"""Analyze order in an offline B420/AIDLL x86 TTD replay. Never attaches to a process."""
import argparse
from collections import Counter
import json
from pathlib import Path

# Check the active module and RVA windows before loading these commands.
# 104891 joins the same return point as the iterative solve but uses the static path.
PROBES = {
    0x104846: ('prepared', '@esi'),
    0x10488C: ('static', '@esi'),
    0x1048BE: ('solve', '@esi', 'poi(@esi+0x60)', 'poi(@esi+0x64)', 'by(@esp+0xc)'),
    0x11ED8C: ('integral', '@esi'),
    # Once per positive-duration integration, before the first time step.
    0x11E59A: ('path', '@edi', 'poi(@edi)', '@bl', 'poi(@ebp+0x10)'),
    0x1048C3: ('returned', '@esi', 'poi(@esi+0x60)', 'poi(@esi+0x64)', '@al'),
    0x1048F8: ('consume', '@esi'),
}


def commands():
    for rva, (name, *args) in PROBES.items():
        fmt = 'AIM1 ' + name + ' %x' * (len(args) + 1)
        params = ', '.join(['@$tid', *args])
        yield f'bp AIDLL+0x{rva:x} ".printf \\"{fmt}\\\\n\\", {params}; gc"'


def analyze(lines):
    active = {}
    counts = Counter()
    histogram = Counter()
    paths = Counter()
    arity = {name: len(args) for name, *args in PROBES.values()}
    for line in lines:
        if not line.strip().startswith('AIM1 '):
            continue
        _, name, *words = line.split()
        if name not in arity or len(words) != arity[name] + 1:
            raise ValueError('Bad AIM1 event')
        tid, address, *values = [int(w, 16) for w in words]
        counts[name] += 1
        if name == 'prepared':
            if tid in active:
                counts['interleavedOrTruncated'] += 1
            if any(s['address'] == address for s in active.values()):
                counts['overlappingState'] += 1
            active[tid] = dict(address=address, stage=name, loops=0, branches=Counter())
            continue
        state = active.get(tid)
        if state is None or state['address'] != address:
            counts['unpaired'] += 1
            continue
        stage = state['stage']
        if name in ('solve', 'static') and stage == 'prepared':
            state.update(stage=name, before=values[:2], route=name)
        elif name == 'integral' and stage == 'solve':
            state['loops'] += 1
            state['pending'] = True
        elif name == 'path' and stage == 'solve' and state.pop('pending', False):
            drag, fast, vz = values
            branches = state['branches']
            if vz != 0 or fast not in (0, 1) or drag >= 0x7f800000:
                branches['otherInput'] += 1
            elif drag == 0:
                branches['zeroDrag'] += 1
            elif fast:
                branches['quadratic'] += 1
            else:
                branches['linear'] += 1
        elif name == 'returned' and stage in ('solve', 'static'):
            state.update(stage=name, changed=state['before'] != values[:2], ok=bool(values[2]))
        elif name == 'consume' and stage == 'returned':
            if state['route'] == 'solve':
                counts['completeIterative'] += 1
                histogram[state['loops']] += 1
                paths.update(state['branches'])
                counts['integralsWithoutPath'] += state['loops'] - sum(state['branches'].values())
                if not state['ok']:
                    counts['failed'] += 1
                    if state['changed']:
                        counts['failedAngleOrStepChanged'] += 1
            else:
                counts['completeStatic'] += 1
            del active[tid]
        else:
            counts['outOfOrder'] += 1
            del active[tid]
    if not counts:
        raise ValueError('No AIM1 events')
    counts.update(paths)
    total = sum(paths.values())
    return dict(counts=dict(counts), openCalls=len(active), integrationsPerSolve=dict(histogram),
                completePathSamples=total,
                pathPercent={k: round(100 * paths[k] / total, 3)
                             for k in ('zeroDrag', 'linear', 'quadratic', 'otherInput')} if total else None)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--commands', action='store_true')
    group.add_argument('--log', type=Path)
    args = parser.parse_args()
    if args.commands:
        print(*commands(), sep='\n')
    else:
        with args.log.open(encoding='utf-8-sig', errors='replace') as stream:
            print(json.dumps(analyze(stream), indent=2))
