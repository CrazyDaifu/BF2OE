"""Five-second, exact-profile temporary D9370 observation. No disk game writes."""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE.parent/'ai-minimal-producer-20261020'),
                str(HERE.parent/'ai-shadow-host-20261020')]
from windows_reader import discover, ProcessReader
import runtime_gate
import payload

NATIVE = HERE.parent/'ai-hotspot-runtime-20261020'/'observer.exe'


def save(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')


def analyze(folder):
    data = (folder/'events.bin').read_bytes()
    if len(data) % 64:
        raise ValueError('truncated record file')
    pending, signatures, callers, returns, exit_sites = {}, Counter(), Counter(), Counter(), Counter()
    paired_results = {}
    entries = exits = pairs = invalid = orphan_exit = replaced_entry = 0
    for index, record in enumerate(struct.iter_unpack('<16I', data)):
        if record[0] != index+1 or (record[1], record[14]) not in (
                [(1, payload.ENTRY_RVA)]+[(2,rva) for rva in payload.EXIT_RVAS]):
            invalid += 1
            continue
        key = record[4:7]  # thread ID, original ESP, caller return address
        if record[1] == 1:
            entries += 1
            replaced_entry += key in pending
            pending[key] = record
            signatures[(record[6], *record[7:11])] += 1
            callers[record[6]] += 1
        else:
            exits += 1
            exit_sites[record[14]] += 1
            returns[record[11]] += 1
            entry = pending.pop(key, None)
            if entry is None:
                orphan_exit += 1
            else:
                pairs += 1
                signature = (entry[6], *entry[7:11])
                paired_results.setdefault(signature, []).append((record[11], record[14]))
    cap = json.loads((folder/'CAPTURE.json').read_text())
    repeated = {key: values for key, values in paired_results.items() if len(values)>1}
    changed = {key: values for key, values in repeated.items()
               if len({eax for eax, _ in values})>1}
    result = {
        'scope': 'OBSERVED_RAW_CALL_ARGUMENTS_NOT_CACHE_SAFETY_OR_PERFORMANCE',
        'entry_events': entries, 'exit_events': exits, 'paired_calls': pairs,
        'exit_site_counts': {hex(rva): count for rva,count in exit_sites.items()},
        'invalid_or_uncommitted_records': invalid, 'unpaired_entries': len(pending),
        'replaced_unpaired_entries': replaced_entry, 'unpaired_exits': orphan_exit,
        'capacity_reached': cap['counter'] >= payload.CAPACITY,
        'unique_raw_signatures': len(signatures),
        'null_eax_returns': returns[0],
        'nonnull_eax_returns': exits-returns[0],
        'top_return_eax': [{'raw_eax': hex(k), 'returns': n} for k,n in returns.most_common(30)],
        'repeated_raw_signature_entries': sum(n-1 for n in signatures.values()),
        'paired_repeated_signature_groups': len(repeated),
        'same_raw_signature_different_eax_groups': len(changed),
        'different_eax_examples': [
            {'caller_ecx_arg0_arg1_arg2': [hex(v) for v in key],
             'results': [{'eax': hex(eax), 'exit_rva': hex(site)} for eax,site in values]}
            for key,values in list(changed.items())[:10]],
        'top_callers': [{'return_address': hex(k), 'entries': n} for k,n in callers.most_common(30)],
        'top_raw_signatures': [{'caller_ecx_arg0_arg1_arg2': [hex(v) for v in k],
                                'entries': n} for k,n in signatures.most_common(40)],
        'interpretation': 'Raw pointer/stack repetition does not prove equal effective keys, unchanged state, cache safety, or offload feasibility. TSC fields are raw; no CPU-cost conclusion. Incomplete pairs at capture boundaries are expected.',
    }
    save(folder/'ANALYSIS.json', result)
    return result


def invoke(*args):
    result = subprocess.run([str(NATIVE), *map(str, args)], capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(result.stderr.strip() or result.stdout.strip() or f'native exit {result.returncode}')
    return json.loads(result.stdout)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=float, default=5)
    parser.add_argument('--analyze', type=Path)
    args = parser.parse_args()
    if args.analyze:
        print(json.dumps(analyze(args.analyze), indent=2)); return
    if not 0 < args.seconds <= 30:
        raise ValueError('seconds must be in (0,30]')
    out = ROOT/'temp'/'runs'/'ai-hotspot-observer-20261021'/str(time.time_ns())
    out.mkdir(parents=True)
    print(f'Results: {out}', flush=True)
    allocation = None
    capture_started = False
    cap = {}
    try:
        metadata = discover(args.pid)
        save(out/'DISCOVERY.json', metadata)
        with ProcessReader(metadata['pid'], metadata['process_started_utc']) as reader:
            identity, _ = runtime_gate.attach(metadata, reader)
            if identity['profile_id'] != 'BF2-2907+V022-E896':
                raise ValueError('this observer requires the loaded V022 E896 profile')
            windows = [(metadata['aidll_base']+payload.ENTRY_RVA, payload.ENTRY_ORIGINAL)]+[
                (metadata['aidll_base']+rva, payload.EXIT_ORIGINAL) for rva in payload.EXIT_RVAS]
            runtime_gate.recheck(reader, windows)
            save(out/'EXPECTATION.json', {'identity': identity,
                'scope': 'Temporary entry and seven-exit runtime hooks; raw D9370 entry/return only',
                'expected': 'Original function executes once; original bytes restored; raw records may show repetition but do not justify caching',
                'seconds': args.seconds, 'capacity': payload.CAPACITY})
            pid, ticks = metadata['pid'], reader.creation_ticks
            allocation = invoke('--allocate', pid, ticks, payload.SIZE)
            save(out/'ALLOCATED.json', allocation)
            base = allocation['allocation_base']
            binary = out/'payload.bin'
            binary.write_bytes(payload.build(base, metadata['aidll_base']))
            command = [str(NATIVE), '--capture', str(pid), str(ticks),
                str(metadata['aidll_base']), str(base), str(payload.ENTRY_RVA),
                payload.EXIT_RVA_ARGUMENT, payload.ENTRY_ORIGINAL.hex(),
                payload.EXIT_HEX_ARGUMENT, str(binary), str(out), str(args.seconds)]
            print(f'正在临时安装观测点，最长 {args.seconds:g} 秒；4096 条缓冲满即提前结束，随后自动恢复。', flush=True)
            process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                       text=True, creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
            capture_started = True
            try:
                stdout, stderr = process.communicate(timeout=args.seconds+15)
            except KeyboardInterrupt:
                print('等待观测器完成恢复，请勿关闭窗口。', flush=True)
                stdout, stderr = process.communicate(timeout=args.seconds+15)
            (out/'native.stdout.txt').write_text(stdout, encoding='utf-8')
            (out/'native.stderr.txt').write_text(stderr, encoding='utf-8')
            capfile = out/'CAPTURE.json'
            cap = json.loads(capfile.read_text()) if capfile.exists() else {}
            if cap.get('restored'):
                if reader.alive():
                    runtime_gate.recheck(reader, windows)
                    save(out/'RESTORE_READBACK.json', {'original_windows_match': True})
                if (out/'events.bin').exists():
                    result = analyze(out)
                    print(f"调用入口 {result['entry_events']}，完整配对 {result['paired_calls']}。", flush=True)
                    if result['entry_events'] and not result['exit_events']:
                        raise RuntimeError('entry events exist but no return events; observer coverage failed')
            if process.returncode or not cap.get('restored') or not cap.get('freed'):
                raise RuntimeError(f'capture requires review: {cap}; {stderr}')
            print('采集完成，全部八个观测点已恢复，临时内存已释放。', flush=True)
    except BaseException as error:
        save(out/'ERROR.json', {'type': type(error).__name__, 'error': str(error)})
        if allocation and not capture_started:
            invoke('--free', allocation['pid'], allocation['creation_ticks'], allocation['allocation_base'])
        if capture_started and not cap.get('restored'):
            print('如果未确认恢复成功，请退出 BF2；退出会清除本次临时内存修改，磁盘 DLL 未改。', flush=True)
        raise
    finally:
        print(f'Results: {out}', flush=True)


if __name__ == '__main__':
    main()
