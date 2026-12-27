"""Read-only, post-capture B420 sight CPU attribution from xperf stack dumps."""
import argparse
import json
import subprocess
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

# AIDLL RVAs; all EXE addresses below are VAs for B420 at 0x400000.
SITES = (0x108AC6, 0x1094AD, 0x1096BE)
LINE = {
    0x726FE9: 'collectFirst', 0x726FFD: 'collectSecond',
    0x72707A: 'prepare', 0x7270A9: 'append', 0x7270C6: 'expand',
    0x7271CA: 'objectTest', 0x727287: 'postTest',
    0x726FDB: 'reset', 0x727332: 'reset',
}
OBJECT = {
    0x721DBE: 'predicate', 0x721E2D: 'test7210E0',
    0x721F31: 'collisionSkeleton', 0x721F7E: 'test7F4030',
    0x721FB6: 'callback0C', 0x722017: 'callback58',
}


# X528: the temporary mode update can change the animation lists. It must
# not be folded into the pose refresh or treated as a cacheable getter.
BLEND = {
    0x7F4E2E: 'queues', 0x7F4F93: 'sample', 0x7F4FAB: 'sample',
    0x7F5048: 'sample', 0x7F4FCA: 'sampleSlerp', 0x7F509E: 'layerSlerp',
    0x7F5164: 'matrixToQuat', 0x7F51EA: 'finalSlerp', 0x7F5268: 'quatToMatrix',
}


def skeleton_phase(stack, site_index, sampling):
    # Follow the collision caller in this hit. An inner query can have the
    # same skeleton frames leading back to a different AIDLL call.
    i = site_index - 4
    if i < 2:
        return 'other'
    if stack[i-1] == 0x5A604C:
        return 'temporaryMode'
    if stack[i-1] != 0x5A6091:
        return 'other'
    if i < 3 or stack[i-2] != 0x61F7F9:
        return 'refreshOther'
    if i < 4 or stack[i-3] != 0x61F61D:
        return 'modeOneOther'
    for j in range(i-4, 0, -1):
        if stack[j] == 0x721F31 and stack[j+1:j+4] == [0x7271CA, 0x818B1F, 0x818893]:
            break  # Do not borrow a mixer frame from a deeper sight query.
        phase = BLEND.get(stack[j])
        if phase is None:
            continue
        if phase == 'sample':
            # Separate 7FCD10 frame reads from interpolation.
            child = stack[j-1] if j > 1 else None
            stage = {0x7FCE87: 'readRotation', 0x7FCE97: 'readRotation',
                     0x7FCEE5: 'readPosition', 0x7FCEF5: 'readPosition',
                     0x7FCEAB: 'slerp', 0x7FCF4A: 'lerp'}.get(child, 'other')
            sampling[stage] += 1
        return phase
    return 'poseOther'


def classify(stack, base):
    # Leaf first. Require adjacent callers, never join unrelated stack branches.
    for i in range(1, len(stack)):
        site = stack[i] - base
        if site not in SITES:
            continue
        prefix = stack[:i]
        if len(prefix) < 2:
            return site, 'unresolved', None, i
        if prefix[-1] == 0x818864:
            return site, 'precheck', None, i
        if prefix[-1] != 0x818893:
            return site, 'unresolved', None, i
        if len(prefix) < 3 or prefix[-2] not in (0x818B1F, 0x818B76):
            return site, 'dispatch', None, i
        if prefix[-2] == 0x818B76:
            return site, 'sphere', None, i
        # A leaf PC at the return instruction is not a caller frame.
        phase = LINE.get(prefix[-3], 'other') if len(prefix) >= 4 else 'other'
        detail = None
        if phase == 'objectTest':
            detail = OBJECT.get(prefix[-4], 'other') if len(prefix) >= 5 else 'other'
        return site, 'line.' + phase, detail, i


def read_stacks(lines, pid):
    tag = ('BF2.exe (%d)' % pid).encode()
    images = defaultdict(set)
    samples = Counter()
    pending = {}
    stacks = defaultdict(list)
    for line in lines:
        if b'Stack,' not in line and tag not in line:
            continue
        r = line.strip().split(b',', 7)
        if len(r) < 5:
            continue
        if r[0] == b'ImageId' and len(r) >= 7 and r[2].strip() == tag:
            name = r[6].strip(b' "').lower()
            if name in (b'bf2.exe', b'aidll.dll', b'renddx9.dll'):
                images[name].add(tuple(int(x, 16) for x in r[3:6]))
        elif r[0] == b'SampledProfile' and r[2].strip() == tag:
            tid = int(r[3])
            samples[tid] += 1
            stack = []
            stacks[tid].append(stack)
            pending[tid] = (r[1].strip(), stack)
        elif r[0] == b'Stack' and r[2].strip().isdigit():
            tid = int(r[2])
            if tid not in pending:
                continue
            stamp, stack = pending[tid]
            if stamp == r[1].strip():
                if not r[3].strip().isdigit() or int(r[3]) != len(stack) + 1:
                    stack.clear()
                    del pending[tid]
                else:
                    stack.append(int(r[4], 16))
    if not samples or any(len(images[k]) != 1 for k in (b'bf2.exe', b'aidll.dll')):
        raise ValueError('Missing samples or missing/ambiguous image identity')
    exe, = images[b'bf2.exe']
    dll, = images[b'aidll.dll']
    base, size, stamp = dll
    # Additional B420 pair checked against 38 EXE and 3 AIDLL call windows.
    known_pair = (exe[1], size) == (0x1322000, 0x405000)
    if (exe[0] != 0x400000 or exe[2] != 0x4A8D6629 or stamp != 0x4A1BF599
            or (not known_pair and size not in (0x18C000, 0x1A8000))
            or not exe[0]+exe[1] <= base <= 2**32-size):
        raise ValueError('Unsupported BF2/AIDLL image layout')
    tid, count = samples.most_common(1)[0]
    return exe, dll, tid, count, stacks, images


def analyze(lines, pid):
    exe, dll, tid, count, stacks, images = read_stacks(lines, pid)
    base, size, _ = dll
    render = images[b'renddx9.dll']
    renderer = range(0)
    if len(render) == 1:
        start, length, _ = next(iter(render))
        if (0 < start < start + length <= 2**32 and
                (start >= exe[0]+exe[1] or start+length <= exe[0]) and
                (start >= base+size or start+length <= base)):
            renderer = range(start, start+length)
    callers = defaultdict(Counter)
    sampling = Counter()
    skeleton = Counter()
    valid = 0
    phases, sites, objects = Counter(), Counter(), Counter()
    for stack in stacks[tid]:
        if not stack:
            continue
        valid += 1
        # Independently count the innermost recognized line phase. Only the
        # immediate caller identifies the module. This overlaps the sight breakdown.
        for i in range(1, len(stack)):
            if stack[i] not in LINE:
                continue
            caller = stack[i+1] if i+1 < len(stack) else None
            group = 'other'
            if caller is not None and caller in renderer:
                group = 'renddx9'
            elif (caller == 0x818B1F and i+3 < len(stack) and stack[i+2] == 0x818893
                  and stack[i+3]-base in SITES):
                group = 'botSight'
            callers[group][LINE[stack[i]]] += 1
            break
        hit = classify(stack, base)
        if hit:
            site, phase, detail, site_index = hit
            sites[hex(site)] += 1
            phases[phase] += 1
            if detail:
                objects[detail] += 1
                if detail == "collisionSkeleton":
                    skeleton[skeleton_phase(stack, site_index, sampling)] += 1
    if not valid:
        raise ValueError('No usable stacks on the most sampled thread')
    return dict(schema='BF2OE_SIGHT_STACKS_V1', pid=pid, tid=tid, samples=count,
        stacks=valid, missingStacks=count-valid, identity='image-metadata-only', images=dict(
        bf2=list(map(hex, exe)), aidll=list(map(hex, dll))), sites=sites,
        phases=phases, objectTestBreakdown=objects,
        skeletonBreakdown=skeleton, sampleBreakdown=sampling,
        linePhasesByCaller=dict(callers),
        lineSamples=sum(v for k, v in phases.items() if k.startswith('line.')))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=Path, help='ETL or xperf dumper CSV')
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--scratch', type=Path)
    args = parser.parse_args()
    if args.trace.suffix.lower() != '.etl':
        with args.trace.open('rb') as stream:
            print(json.dumps(analyze(stream, args.pid), indent=2))
        return
    with tempfile.TemporaryDirectory(dir=args.scratch) as folder:
        path = Path(folder) / 'stacks.csv'
        subprocess.run(['xperf', '-i', str(args.trace.resolve()), '-o', str(path),
                        '-a', 'dumper', '-stacktimeshifting'], check=True)
        with path.open('rb') as stream:
            result = analyze(stream, args.pid)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
