"""One game test: P1 shadow, summary, then separate native CPU sampling."""
import argparse
from collections import Counter
import json
from pathlib import Path
import statistics
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent/'ai-shadow-host-20261020'))
import testkit


def distribution(values):
    return {'count': len(values), 'median': statistics.median(values), 'max': max(values)} if values else {'count': 0}


def summarize(out, live):
    decisions, measurements = Counter(), {}
    checked = accepted = 0
    path = out/'host-ticks.jsonl'
    if path.exists():
        for line in path.read_text(encoding='utf-8-sig').splitlines():
            row = json.loads(line)
            decisions[row['decision']] += 1
            both = row.get('same_batch_oracle') is True and row.get('current_observed_oracle') is True
            checked += both
            if row['decision'] == 'RefinedDiagnostic':
                age = row.get('capture_age_ms')
                if not both or age is None or not 0 <= age <= testkit.CAPTURE_MAX_AGE_NS/1e6:
                    raise ValueError('P1 accepted result lacks geometry/age validation')
                accepted += 1
            for key in ('capture_age_ms',):
                if key in row:
                    measurements.setdefault(key, []).append(row[key])
            if both:
                for key in ('refine_wall_us', 'current_oracle_wall_us', 'worker_build_wall_us'):
                    measurements.setdefault(key, []).append(row[key])
            for key, value in row.get('stage_wall_ms', {}).items():
                measurements.setdefault(key+'_ms', []).append(value)
    complete = live.get('status') == 'window_completed' and live.get('host_exit_code') == 0
    return {'scope': 'P1_GAME_OBSERVATION_SUMMARY',
            'status': 'observation_test_passed' if complete and accepted else 'needs_review',
            'runtime_collection_performed': live.get('runtime_collection_performed', False),
            'current_geometry_checks': checked, 'current_geometry_accepted_with_capture_age': accepted,
            'decisions': dict(decisions), 'measurements': {k: distribution(v) for k, v in measurements.items()},
            'engine_apply_allowed': False, 'native_ai_work_replaced': False,
            'boundary': 'Observed geometry and capture-age checks only; no native AI/FPS acceptance.'}


def collect_cpu(out, pid, seconds):
    shell = Path(sys.executable).parent.parent/'native/powershell/pwsh.exe'
    if not shell.is_file():
        return {'status': 'unavailable', 'reason': 'Bundled PowerShell 7 missing'}
    command = [str(shell), '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
               str(HERE.parent/'ai-cpu-capture-20261020/capture_etw.ps1'),
               '-TargetProcessId', str(pid), '-Seconds', str(seconds), '-OutputRoot', str(out/'cpu')]
    with (out/'cpu-console.log').open('w', encoding='utf-8') as log:
        # No shadow worker remains during this phase. WPR owns only its unique instance.
        process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT,
                                   creationflags=subprocess.CREATE_NEW_PROCESS_GROUP)
        try:
            returncode = process.wait()
        except KeyboardInterrupt:
            print('Finishing the bounded CPU trace so its own WPR session can close...', flush=True)
            process.wait()
            raise
    records = list((out/'cpu').glob('*/collection.json'))
    collection = json.loads(records[0].read_text(encoding='utf-8-sig')) if len(records) == 1 else None
    return {'status': 'collected_not_analyzed' if returncode == 0 and collection and
            collection['status'] == 'window_completed' else 'needs_review',
            'exit_code': returncode, 'collection': collection, 'log': str(out/'cpu-console.log')}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--trace-seconds', type=int, default=30)
    parser.add_argument('--skip-trace', action='store_true')
    parser.add_argument('--capture-backend', choices=('narrow', 'bulk', 'native'), default='native')
    parser.add_argument('--out-dir', type=Path)
    args = parser.parse_args()
    if not 5 <= args.seconds <= 120 or not 5 <= args.trace_seconds <= 120:
        parser.error('duration must be 5..120 seconds')
    out = (args.out_dir or ROOT/'temp/runs/ai-game-test-p1-20261020'/str(time.time_ns())).resolve()
    out.mkdir(parents=True, exist_ok=False)
    result = {'output_directory': str(out), 'engine_apply_allowed': False, 'native_ai_work_replaced': False}
    code = 0
    try:
        print(f'Results: {out}', flush=True)
        print(f'Phase 1/2: P1 observation test, {args.seconds}s. Keep BF2 in a BOT map.', flush=True)
        live = testkit.live(out, pid=args.pid, seconds=args.seconds, hz=20, mode='process', variant='p1',
                           capture_backend=args.capture_backend)
        result['live'] = live
        result['summary'] = summarize(out, live)
        print(json.dumps(result['summary'], ensure_ascii=False, indent=2), flush=True)
        if result['summary']['status'] != 'observation_test_passed':
            code = 2
            print(f"Live status: {live.get('status')}; reason: {live.get('reason', 'see counters and decisions')}", flush=True)
            print('Observation test incomplete. See GAME_TEST_RESULT.json; CPU trace skipped.', flush=True)
        elif not args.skip_trace:
            sys.path.insert(0, str(HERE.parent/'ai-minimal-producer-20261020'))
            from windows_reader import discover
            original = json.loads((out/'discovery.json').read_text(encoding='utf-8'))
            current = discover(original['pid'])
            if current['status'] != 'ready' or any(current.get(k) != original.get(k) for k in
                    ('process_started_utc', 'exe_path', 'exe_base', 'aidll_path', 'aidll_base')):
                raise ValueError('BF2 identity changed between phases; CPU trace skipped')
            print(f'Phase 2/2: native CPU trace, {args.trace_seconds}s. Shadow worker has stopped.', flush=True)
            result['cpu'] = collect_cpu(out, original['pid'], args.trace_seconds)
            if result['cpu']['status'] != 'collected_not_analyzed':
                code = 3
                print('CPU trace incomplete. See cpu-console.log; WPR may require administrator rights.', flush=True)
        else:
            result['cpu'] = {'status': 'skipped_by_option'}
    except KeyboardInterrupt:
        result['error'] = 'Interrupted by user'
        code = 130
    except Exception as error:
        result['error'] = f'{type(error).__name__}: {error}'
        print(result['error'], flush=True)
        code = 1
    finally:
        result['exit_code'] = code
        (out/'GAME_TEST_RESULT.json').write_text(json.dumps(result, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        print(f'Results: {out}', flush=True)
    return code


if __name__ == '__main__':
    raise SystemExit(main())
