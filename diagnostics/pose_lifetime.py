"""B420 pose lifetime markers for offline x86 debugger replay. No process attachment."""
import argparse
from collections import Counter
import json
from pathlib import Path

# Addresses at the *next* instruction after a call are return addresses.
# Site 7FCE3C has passed the upper-bound and FFFF checks in 7FCD10.
PROBES = {
    0x7FD50A: ('snapshot', '@ebx', 'poi(@ebx+30)', 'poi(@ebx+40)', 'poi(@ebx+3c)'),
    0x7FD553: ('load', '@ebx', 'poi(@ebx+30)', 'poi(@ebx+40)', 'poi(@ebx+3c)'),
    0x7FCC70: ('release', '@ecx'),
    0x721F2C: ('collision', '@esi'),
    0x721F31: ('returned', '@esi'),
    0x5A608C: ('refresh', '@esi'),
    0x5A6091: ('refreshed', '@esi'),
    0x7F4E10: ('begin', '@ecx', 'poi(@ecx+14)'),
    0x7F4E2E: ('queued', '@esi', 'poi(@esi+3c)'),
    0x7F502E: ('selector', '@edi'),
    0x7FCD10: ('sample', '@ecx', 'poi(@esp+4)', 'poi(@esp)', 'by(@ecx)'),
    0x7FCE3C: ('track', '@esi', '@eax', '@edi', 'poi(@esi+18)', 'poi(@esi+20)',
               'poi(@esi+1c)', 'poi(@esi+30)', 'poi(@esi+40)', 'poi(@esi+3c)'),
    0x7F52A7: ('end',),
}


def commands():
    for address, (name, *args) in PROBES.items():
        fmt = 'POSE1 ' + name + ' %x' * (len(args)+1)
        params = ', '.join(['@$tid', *args]).replace('+', '+0x')
        yield f'bp 0x{address:x} ".printf \\"{fmt}\\\\n\\", {params}; gc"'


def analyze(lines):
    active, retired, refresh, mixers = {}, set(), {}, {}
    counts = Counter()
    snapshots = {}
    collision = {}
    generations = []
    last = {}
    sites = Counter()
    sequence = 0
    arity = {name: len(args) for name, *args in PROBES.values()}
    for line in lines:
        if not line.strip().startswith('POSE1 '):
            continue
        name, *values = line.strip().split()[1:]
        if name not in arity or len(values) != arity[name] + 1:
            raise ValueError('Invalid pose marker')
        tid, *args = (int(v, 16) for v in values)
        sequence += 1
        counts[name] += 1
        if name == 'snapshot':
            resource, *identity = args
            if resource in snapshots:
                counts['replacedSnapshot'] += 1
            snapshots[resource] = (tid, identity, sequence)
        elif name == 'load':
            resource, *identity = args
            if resource in active:
                counts['reloadWithoutRelease'] += 1
            if resource in retired:
                counts['addressReused'] += 1
                retired.remove(resource)
            candidate = snapshots.pop(resource, None)
            valid = candidate and candidate[:2] == (tid, identity)
            if candidate and not valid:
                counts['snapshotMismatch'] += 1
            generation = dict(address=hex(resource), load=sequence, owner=tid, snapshot=candidate[2] if valid else None,
                              first=None, last=None, release=None, tracks=0)
            generations.append(generation)
            active[resource] = (identity, generation)
        elif name == 'release':
            resource, = args
            if snapshots.pop(resource, None):
                counts['releaseBeforeLoad'] += 1
            record = active.pop(resource, None)
            if record:
                record[1]['release'] = sequence
                if tid != record[1]['owner']:
                    counts['crossThreadRelease'] += 1
            else:
                counts['unpairedRelease'] += 1
            retired.add(resource)
        elif name == 'collision':
            if tid in collision:
                counts['nestedCollision'] += 1
            collision[tid] = args[0]
        elif name == 'returned':
            if collision.pop(tid, None) != args[0]:
                counts['unpairedCollision'] += 1
        elif name == 'refresh':
            if tid in refresh:
                counts['nestedRefresh'] += 1
            refresh[tid] = args[0]
        elif name == 'refreshed':
            if refresh.pop(tid, None) != args[0]:
                counts['unpairedRefresh'] += 1
        elif name == 'begin':
            if mixers:
                counts['overlappingMixers'] += 1
            mixers[tid] = dict(owner=args[0], limit=args[1], queued=False, bone=-1, pending=None)
            if tid in refresh:
                counts['underRefresh'] += 1
                if collision.get(tid) == refresh[tid]:
                    counts['collisionRefreshMixers'] += 1
        elif name == 'end':
            mix = mixers.pop(tid, None)
            if not mix or not mix['queued']:
                counts['unpairedEnd'] += 1
            elif mix['pending']:
                counts['missingTrack'] += 1
        elif tid not in mixers:
            counts['outsideMixer'] += 1
        else:
            mix = mixers[tid]
            if name == 'queued':
                if args != [mix['owner'], 0] or mix['queued']:
                    counts['queueMismatch'] += 1
                mix['queued'] = True
            if name == 'sample':
                resource, bone, caller, loaded = args
                sites[hex(caller)] += 1
                if mix['pending']:
                    counts['missingTrack'] += 1
                mix['pending'] = (resource, bone, active.get(resource))
                if caller not in (0x7F4F93, 0x7F4FAB, 0x7F5048):
                    counts['otherCaller'] += 1
                if not mix['queued'] or bone < mix['bone'] or bone >= mix['limit']:
                    counts['orderMismatch'] += 1
                if not loaded:
                    counts['unloaded'] += 1
                mix['bone'] = bone
            if name == 'track':
                resource, bone, ordinal, lo, hi, weight, *identity = args
                pending = mix['pending']
                paired = pending and pending[:2] == (resource, bone)
                if paired and pending[2] is not active.get(resource):
                    counts['changedDuringSample'] += 1
                    paired = False
                if not paired:
                    counts['unpairedTrack'] += 1
                mix['pending'] = None
                frames = identity[2] & 65535
                if max(lo, hi) >= frames or ordinal >= ((identity[2] >> 16) & 255):
                    counts['rangeMismatch'] += 1
                elif resource not in active:
                    counts['afterRelease' if resource in retired else 'unknownResource'] += 1
                elif active[resource][0] != identity:
                    counts['identityChanged'] += 1
                elif paired:
                    counts['pairedTrack'] += 1
                    gen = active[resource][1]
                    if tid != gen['owner']:
                        counts['crossThreadTrack'] += 1
                    gen['first'] = gen['first'] or sequence
                    gen['last'] = sequence
                    gen['tracks'] += 1
                    if tid in refresh and collision.get(tid) == refresh[tid]:
                        counts['collisionRefreshTracks'] += 1
                    slot = (tid, gen['load'], ordinal)
                    key = (lo, hi, weight)
                    if last.get(slot) == key:
                        counts['sameFrameWeight'] += 1
                    last[slot] = key
    if not sequence:
        raise ValueError('No pose events found')
    return dict(events=sequence, counts=dict(counts), openResources=len(active), openSnapshots=len(snapshots),
                openMixers=len(mixers), openRefresh=len(refresh), openCollision=len(collision),
                generations=generations, sites=dict(sites))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--commands', action='store_true')
    group.add_argument('--log', type=Path)
    options = parser.parse_args()
    if options.commands:
        print(*commands(), sep='\n')
    else:
        with options.log.open(encoding='utf-8-sig', errors='replace') as stream:
            print(json.dumps(analyze(stream), indent=2))
