"""Join xperf samples/stacks for the captured PID; preserve raw RVA evidence."""
import argparse
from collections import Counter
import csv
import json
from pathlib import Path


def rows(path):
    with path.open(encoding='utf-8-sig', errors='replace', newline='') as file:
        for row in csv.reader(file):
            yield [v.strip() for v in row]


def analyze(run, capture, preflight, identity, source):
    pid = identity['pid']
    process = next(p for p in preflight['processes'] if p['pid'] == pid)
    ai = next(m for m in process['modules'] if m['name'].lower() == 'aidll.dll')
    ai_base, ai_size = int(ai['base'], 16), ai['size']
    exe = next(m for m in process['modules'] if m['name'].lower() == 'bf2.exe')
    exe_base, exe_size = int(exe['base'], 16), exe['size']
    if capture['pid'] != pid or ai_base != identity['aidll_base'] or ai['on_disk_identity']['sha256'] != identity['aidll_sha256']:
        raise ValueError('CPU/live identity mismatch')
    samples = {}
    modules, threads, ai_pcs, exe_pcs = Counter(), Counter(), Counter(), Counter()
    event_counts, weights = Counter(), Counter()
    for row in rows(source):
        if not row:
            continue
        if len(row) > 1 and row[1].isdigit():
            event_counts[row[0]] += 1
        if row[0] != 'SampledProfile' or len(row) < 9 or row[2] != f'BF2.exe ({pid})':
            continue
        key = (int(row[1]), int(row[3]))
        if key in samples:
            raise ValueError(f'duplicate sample key {key}')
        pc = int(row[4], 16)
        module = row[7].split('!')[0]
        if exe_base <= pc < exe_base+exe_size:
            if module.lower() != 'bf2.exe':
                raise ValueError('EXE leaf module/range mismatch')
            exe_pcs[pc-exe_base] += 1
        if ai_base <= pc < ai_base+ai_size:
            if module.lower() != 'aidll.dll':
                raise ValueError('AIDLL leaf module/range mismatch')
            ai_pcs[pc-ai_base] += 1
        samples[key] = {'pc': pc, 'module': module, 'cpu': int(row[5]), 'weight': int(row[8]), 'frames': []}
        modules[module] += 1
        threads[key[1]] += 1
        weights[module] += int(row[8])
    for row in rows(source):
        if len(row) < 6 or row[0] != 'Stack' or not row[1].isdigit():
            continue
        key = (int(row[1]), int(row[2]))
        if key in samples:
            samples[key]['frames'].append((int(row[3]), int(row[4], 16), row[5].split('!')[0]))
    if not samples:
        raise ValueError('No target PID CPU samples; no hotspot conclusion')
    frames, outermost, ai_threads, ai_leaf, ai_stacks = Counter(), Counter(), Counter(), Counter(), []
    ai_exe_pcs, ai_exe_blocks, ai_weights = Counter(), Counter(), Counter()
    missing = direct_without_ai_stack = ambiguous_frame_order = 0
    for (stamp, tid), sample in samples.items():
        ordered = sorted(set(sample['frames']))
        missing += not bool(ordered)
        selected = [(n, addr-ai_base) for n, addr, module in ordered if ai_base <= addr < ai_base+ai_size]
        if not selected:
            direct_without_ai_stack += ai_base <= sample['pc'] < ai_base+ai_size
            continue
        frames.update(set(rva for _, rva in selected))
        ambiguous = len(ordered) != len(set(n for n, _, _ in ordered))
        ambiguous_frame_order += ambiguous
        if not ambiguous:
            outermost[selected[-1][1]] += 1
        ai_threads[tid] += 1
        ai_leaf[sample['module']] += 1
        ai_weights[sample['module']] += sample['weight']
        if exe_base <= sample['pc'] < exe_base+exe_size:
            rva = sample['pc']-exe_base
            ai_exe_pcs[rva] += 1
            ai_exe_blocks[rva & ~0xFF] += sample['weight']
        ai_stacks.append({'time_us': stamp, 'tid': tid, 'pc': hex(sample['pc']),
                          'sample_weight': sample['weight'],
                          'stack': [{'no': n, 'address': hex(addr), 'module': module} for n, addr, module in ordered]})
    report = dict(scope='BF2_PID_SAMPLED_CPU_AND_STACKS', pid=pid, identity=identity,
                  trace=capture['trace_path'], total_target_samples=len(samples),
                  samples_without_stack=missing, sample_weight_sum=sum(weights.values()),
                  exclusive_modules=modules.most_common(), weighted_modules=weights.most_common(),
                  threads=threads.most_common(), ai_exclusive_samples=sum(ai_pcs.values()),
                  ai_inclusive_stack_samples=len(ai_stacks), ai_direct_without_ai_stack=direct_without_ai_stack,
                  ai_stacks_with_ambiguous_frame_order=ambiguous_frame_order,
                  ai_threads=ai_threads.most_common(), ai_inclusive_leaf_modules=ai_leaf.most_common(),
                  ai_inclusive_weighted_leaf_modules=ai_weights.most_common(),
                  exe_direct_pc_rvas=[(hex(r), n) for r, n in exe_pcs.most_common(100)],
                  ai_visible_exe_leaf_pc_rvas=[(hex(r), n) for r, n in ai_exe_pcs.most_common(100)],
                  ai_visible_exe_leaf_256byte_blocks_weighted=[(hex(r), n) for r, n in ai_exe_blocks.most_common(60)],
                  ai_frame_rvas=[(hex(r), n) for r, n in frames.most_common(50)],
                  outermost_ai_frame_rvas=[(hex(r), n) for r, n in outermost.most_common(30)],
                  ai_direct_pc_rvas=[(hex(r), n) for r, n in ai_pcs.most_common(50)],
                  first_sample_us=min(k[0] for k in samples), last_sample_us=max(k[0] for k in samples),
                  invalid_classic_dump_rows=event_counts['InvalidEvent/Classic'],
                  limits='Statistical on-CPU samples, not call counts/function timing or FPS. Incomplete x86 stacks can undercount inclusive AI. No native function names inferred from raw RVAs; trace includes focus/stop overhead. Direct AIDLL excludes callees in other modules.')
    (run/'analysis/CPU_ANALYSIS.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    (run/'analysis/AI_STACKS.json').write_text(json.dumps(ai_stacks, indent=2)+'\n', encoding='utf-8')
    print(json.dumps({k: report[k] for k in ('pid', 'total_target_samples', 'samples_without_stack',
          'ai_exclusive_samples', 'ai_inclusive_stack_samples', 'ai_frame_rvas', 'ai_direct_pc_rvas')}, indent=2))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path)
    parser.add_argument('--collection', type=Path, help='Independent ETW collection.json; no shadow/P1 run required')
    parser.add_argument('--events', type=Path, help='Explicit xperf dumper CSV from the same trace')
    args = parser.parse_args()
    run = args.run.resolve()
    if args.collection:
        capture = json.loads(args.collection.read_text(encoding='utf-8-sig'))
        preflight = json.loads((args.collection.parent/'preflight.json').read_text(encoding='utf-8-sig'))
        process = next(p for p in preflight['processes'] if p['pid'] == capture['pid'])
        if process['module_error']:
            raise ValueError(process['module_error'])
        def one_module(name):
            matches = {(m['base'],m['size'],m['path']):m for m in process['modules'] if m['name'].lower()==name}
            if len(matches) != 1:
                raise ValueError(f'Expected one mapped {name}, got {len(matches)}')
            return next(iter(matches.values()))
        ai, exe = one_module('aidll.dll'), one_module('bf2.exe')
        identity = {'pid':capture['pid'],'process_started_utc':process['started_utc'],
            'exe_path':exe['path'],'exe_base':int(exe['base'],16),'exe_sha256':exe['on_disk_identity']['sha256'],
            'aidll_path':ai['path'],'aidll_base':int(ai['base'],16),'aidll_sha256':ai['on_disk_identity']['sha256'],
            'scope':'INDEPENDENT_ETW_PREFLIGHT_DISK_IDENTITY_NOT_LIVE_ABI_OR_NATIVE_REPLACEMENT'}
    else:
        game = json.loads((run/'GAME_TEST_RESULT.json').read_text(encoding='utf-8-sig'))
        capture, identity = game['cpu']['collection'], game['live']['identity']
        preflight = json.loads((Path(capture['trace_path']).parent/'preflight.json').read_text(encoding='utf-8-sig'))
    (run/'analysis').mkdir(parents=True, exist_ok=True)
    analyze(run, capture, preflight, identity, args.events or run/'analysis/events.csv')


if __name__ == '__main__':
    main()
