"""AI separation shadow test controller. Never writes to BF2 or applies actions."""
from __future__ import annotations

import argparse
from collections import Counter
from contextlib import ExitStack
import importlib.util
import json
from pathlib import Path
import queue
import shutil
import struct
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / 'ai-observation-stream-20261020'))
from observation_stream import ObservationStream
from pack_stream import BATCH, ROW

CAPTURE_MAX_AGE_NS = 100_000_000  # Diagnostic policy: includes the whole read interval.


class CountingReader:
    """Count only the bounded capture's actual process read calls, including failures."""
    def __init__(self, reader):
        self.reader = reader
        self.metrics = {'calls': 0, 'requested_bytes': 0, 'failed_calls': 0}

    def read(self, address, size):
        self.metrics['calls'] += 1
        self.metrics['requested_bytes'] += size
        value = self.reader.read(address, size)
        self.metrics['failed_calls'] += not isinstance(value, bytes) or len(value) != size
        return value


class CaptureAge:
    """Single-flight source age in the Python producer's chosen monotonic clock."""
    def __init__(self):
        self.pending = None

    def observe(self, batch, tick, at_ns):
        if 'diagnostic_accepted_total' in tick:
            tick['transport_accepted_total'] = tick.pop('diagnostic_accepted_total')
        if tick['result_sequence'] is not None:
            if self.pending is None or self.pending[:2] != (batch['capture_epoch'], tick['result_sequence']):
                raise ValueError('completed result has no matching capture provenance')
            age = at_ns-self.pending[2]
            tick['capture_age_ms'] = age/1_000_000
            tick['transport_decision'] = tick['decision']
            if age < 0:
                tick['decision'] = 'CaptureFuture'
            elif age > CAPTURE_MAX_AGE_NS:
                tick['decision'] = 'CaptureExpired'
            self.pending = None
        elif tick['decision'] == 'stale_epoch_or_session':
            self.pending = None
        if tick['submitted']:
            self.pending = (batch['capture_epoch'], batch['sequence'], batch['capture_start_ns'])
        return tick


class Host:
    def __init__(self, mode, max_age_ms=100, variant='p0'):
        if variant not in ('p0', 'p1'):
            raise ValueError('unsupported host variant')
        executable = HERE/'ai_shadow_host.exe' if variant == 'p0' else HERE.parent/'ai-shadow-p1-20261020/ai_shadow_host_p1.exe'
        self.scope = 'EXTERNAL_AI_SHADOW_HOST' if variant == 'p0' else 'EXTERNAL_AI_CANDIDATE_SHADOW_HOST'
        self.process = subprocess.Popen([str(executable), mode, str(max_age_ms)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
        self.lines = queue.Queue()
        self.errors = []
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()
        self.error_reader = threading.Thread(target=self._errors, daemon=True)
        self.error_reader.start()
        try:
            self.process.stdin.write(struct.pack('<8sI', b'B2LIVE01', 1))
            self.process.stdin.flush()
            ready = self.receive()
            if ready.get('record') != 'ready' or ready.get('engine_apply_allowed') is not False:
                raise ValueError('invalid host handshake')
        except Exception:
            self.close()
            raise

    def _read(self):
        try:
            for line in self.process.stdout:
                self.lines.put(json.loads(line))
        except Exception as error:
            self.lines.put(error)
        finally:
            self.lines.put(None)

    def _errors(self):
        for line in self.process.stderr:
            self.errors.append(line.decode('utf-8', errors='replace').rstrip())

    def receive(self):
        try:
            value = self.lines.get(timeout=5)
        except queue.Empty as error:
            raise TimeoutError('shadow host did not respond in 5 seconds') from error
        if isinstance(value, Exception):
            raise value
        if value is None:
            raise RuntimeError('shadow host exited: ' + '; '.join(self.errors))
        if value.get('scope') != self.scope or value.get('engine_apply_allowed') is not False:
            raise ValueError('host scope/apply violation')
        return value

    def tick(self, record):
        batch = record['worker_batch']
        scope = {'fixture': 1, 'runtime_external_observation': 2}[batch['source_scope']]
        data = bytearray(BATCH.pack(batch['capture_epoch'], batch['sequence'], len(batch['entities']),
                                   scope, batch['capture_start_ns'], batch['capture_end_ns']))
        for row in batch['entities']:
            data.extend(ROW.pack(row['observation_token'], row['team'], row['x'], row['z']))
        self.process.stdin.write(data)
        self.process.stdin.flush()
        value = self.receive()
        if (value.get('record'), value.get('epoch'), value.get('sequence')) != (
                'tick', batch['capture_epoch'], batch['sequence']):
            raise ValueError('host response batch mismatch')
        return value

    def close(self):
        if self.process.stdin and not self.process.stdin.closed:
            try:
                self.process.stdin.close()
            except OSError:
                pass
        try:
            self.process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=5)
        self.reader.join(timeout=1)
        self.error_reader.join(timeout=1)
        for pipe in (self.process.stdout, self.process.stderr):
            if pipe and not pipe.closed:
                pipe.close()


def raw_fixture(frame):
    epoch = 1 + frame // 80
    sequence = 1 + frame % 80
    keys = list(range(48))
    if 50 <= frame < 56:
        keys.remove(5)
    rows = []
    for i in keys:
        # Static intervals permit cross-frame diagnostic acceptance. Moving,
        # team and membership changes exercise conservative rejection.
        x = (i % 8) * 12.5 + (frame % 8 if 24 <= frame < 40 else 0)
        team = 1 + i % 2 if frame < 44 else 2 - i % 2
        rows.append({'source_key': f'artificial-{i}', 'sample_valid': True,
                     'team': team, 'position_xyz': [x, 0, (i // 8) * 12.5]})
    at = time.monotonic_ns()
    return {'scope': 'fixture', 'capture_epoch': epoch, 'sequence': sequence,
            'capture_start_ns': at, 'capture_end_ns': at, 'roster_stable': True,
            'entities': rows}


def self_test(out, variant='p0'):
    report = {'scope': 'AI_SHADOW_TESTKIT_FIXTURE', 'engine_apply_allowed': False,
              'runtime_collection_performed': False, 'variant': variant, 'modes': {}}
    for mode in ('thread', 'process'):
        stream, decisions, ticks = ObservationStream(allow_fixture=True), Counter(), []
        host = Host(mode, max_age_ms=100, variant=variant)
        try:
            for frame in range(112):
                # Intentional stall proves age validation; the game is not involved.
                time.sleep(.2 if frame == 20 else .01)
                output = host.tick(stream.push(raw_fixture(frame)))
                decisions[output['decision']] += 1
                ticks.append(output)
        finally:
            host.close()
        if host.process.returncode != 0:
            raise RuntimeError('; '.join(host.errors))
        accepted = 'DiagnosticAccepted' if variant == 'p0' else 'RefinedDiagnostic'
        if not decisions[accepted] or not decisions['Expired']:
            raise ValueError(f'{mode}: static acceptance/expiry not exercised: {decisions}')
        if variant == 'p0' and not (decisions['Position'] or decisions['Team'] or decisions['Membership'] or decisions['SceneRevision']):
            raise ValueError(f'{mode}: dynamic invalidation not exercised')
        (out / f'{mode}-ticks.jsonl').write_text(''.join(json.dumps(v) + '\n' for v in ticks), encoding='utf-8')
        report['modes'][mode] = {'frames': len(ticks), 'decisions': dict(decisions),
                                 'host_exit_code': host.process.returncode}
    return report


def preflight(out):
    output = out / 'preflight.json'
    shell = shutil.which('pwsh.exe')
    if not shell:
        raise RuntimeError('PowerShell 7 (pwsh.exe) is required for the existing preflight')
    command = [shell, '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File',
               str(ROOT / 'temp/runs/async-ai-capture-20261020/preflight.ps1'), '-Output', str(output)]
    result = subprocess.run(command, capture_output=True, timeout=60)
    if result.returncode:
        raise RuntimeError(result.stderr.decode('utf-8', errors='replace'))
    result = json.loads(output.read_text(encoding='utf-8-sig'))
    return {'scope': 'AI_SHADOW_TESTKIT_READINESS', 'bf2_process_count': result['bf2_process_count'],
            'status': 'await_bf2_process' if not result['bf2_process_count'] else 'needs_supported_loaded_profile',
            'runtime_collection_performed': False, 'engine_apply_allowed': False,
            'preflight': str(output)}


def live(out, *, pid=None, seconds=30, hz=20, mode='process', variant='p0', capture_backend='narrow'):
    sys.path.insert(0, str(HERE.parent / 'ai-minimal-producer-20261020'))
    from windows_reader import discover, ProcessReader
    from minimal_producer import Layout, read_raw_frame
    from raw_normalize import normalize
    from runtime_gate import attach, recheck
    if capture_backend == 'bulk':
        sys.path.insert(0, str(HERE.parent / 'ai-bulk-reader-20261020'))
        from bulk_producer import read_raw_frame
    elif capture_backend not in ('narrow', 'native'):
        raise ValueError('unsupported capture backend')
    try:
        metadata = discover(pid)
    except ValueError as error:
        if hasattr(error, 'discovery'):
            (out / 'discovery.json').write_text(json.dumps(error.discovery, indent=2)+'\n', encoding='utf-8')
        raise
    (out / 'discovery.json').write_text(json.dumps(metadata, indent=2) + '\n', encoding='utf-8')
    report = {'scope': 'AI_EXTERNAL_RAW_SPATIAL_SHADOW', 'engine_apply_allowed': False,
              'runtime_collection_performed': False, 'query_semantics': 'unclassified_xz_proximity_no_team_semantics',
              'native_ai_work_replaced': False, 'seconds_requested': seconds, 'hz_requested': hz}
    report['variant'] = variant
    report['capture_backend'] = capture_backend
    if metadata['status'] != 'ready':
        return report | {'status': 'deferred', 'reason': metadata['reason']}
    with ExitStack() as sessions:
        reader = sessions.enter_context(ProcessReader(metadata['pid'], expected_started_utc=metadata['process_started_utc']))
        try:
            identity, windows = attach(metadata, reader)
        except ValueError as error:
            return report | {'status': 'profile_rejected', 'reason': str(error)}
        (out / 'identity.json').write_text(json.dumps({'identity': identity,
              'matched_live_windows': [{'address': a, 'bytes': len(b)} for a, b in windows],
              'scope': 'DISK_IDENTITY_AND_FINITE_LIVE_WINDOWS_NOT_FULL_RUNTIME_ABI'}, indent=2)+'\n', encoding='utf-8')
        stream = ObservationStream(normalizer=normalize)
        capture_age = CaptureAge()
        layout = Layout(metadata['exe_base'], metadata['exe_size'], metadata['aidll_base'])
        if capture_backend == 'native':
            sys.path.insert(0, str(HERE.parent/'ai-native-reader-bridge-20261020'))
            from native_capture_bridge import NativeCapture
            capture_session = sessions.enter_context(NativeCapture(metadata, reader.creation_ticks))
            read_raw_frame = capture_session.read_raw_frame
        counts, decisions, producer_rejects = Counter(), Counter(), Counter()
        epoch, sequence, failed_interval = 1, 0, False
        host = Host(mode, variant=variant)
        started, next_tick, checked_modules = time.monotonic(), time.monotonic(), 0.
        status = 'window_completed'
        try:
            with (out / 'raw-observations.jsonl').open('x', encoding='utf-8') as raw_file, \
                 (out / 'normalized.jsonl').open('x', encoding='utf-8') as normalized_file, \
                 (out / 'host-ticks.jsonl').open('x', encoding='utf-8') as tick_file:
                while time.monotonic()-started < seconds:
                    if (out / 'STOP').exists():
                        status = 'stop_file'
                        break
                    if not reader.alive():
                        status = 'target_exited'
                        break
                    now = time.monotonic()
                    if now-checked_modules >= 1:
                        latest = discover(metadata['pid'])
                        keys = ('process_started_utc', 'exe_path', 'exe_base', 'exe_size', 'aidll_path', 'aidll_base', 'aidll_size')
                        if latest['status'] != 'ready' or any(latest.get(k) != metadata.get(k) for k in keys):
                            raise ValueError('target process or loaded modules changed')
                        recheck(reader, windows)
                        checked_modules = now
                    sequence += 1
                    capture_reader = CountingReader(reader)
                    capture_controller_started = time.perf_counter_ns()
                    try:
                        raw = read_raw_frame(capture_reader, layout, epoch=epoch, sequence=sequence,
                                             identity=identity, profile_gates_passed=True,
                                             clock=time.perf_counter_ns)
                    except ValueError as error:
                        counts['rejected_batches'] += 1
                        raw_file.write(json.dumps({'scope': 'REJECTED_RAW_CAPTURE', 'reason': str(error),
                                                  'epoch': epoch, 'sequence': sequence,
                                                  'capture_read_metrics': capture_reader.metrics})+'\n')
                        if not failed_interval:
                            epoch, sequence, failed_interval = epoch+1, 0, True
                    else:
                        failed_interval = False
                        report['runtime_collection_performed'] = True
                        producer_rejects.update(raw['producer_rejected'])
                        raw['capture_clock'] = 'python.perf_counter_ns/QueryPerformanceCounter'
                        raw['capture_read_metrics'] = capture_reader.metrics
                        capture_now = time.perf_counter_ns()
                        if capture_now < raw['capture_end_ns'] or capture_now-raw['capture_start_ns'] > CAPTURE_MAX_AGE_NS:
                            counts['capture_rejected_before_publish'] += 1
                            raw_file.write(json.dumps(raw, ensure_ascii=False)+'\n')
                            epoch, sequence, failed_interval = epoch+1, 0, True
                            next_tick = time.monotonic()+1/hz
                            time.sleep(1/hz)
                            continue
                        normalize_started = time.perf_counter_ns()
                        normalized = stream.push(raw)
                        normalize_ended = time.perf_counter_ns()
                        result = host.tick(normalized)
                        returned = time.perf_counter_ns()
                        result = capture_age.observe(normalized['worker_batch'], result, returned)
                        result['stage_wall_ms'] = {
                            'capture_read': (raw['capture_end_ns']-raw['capture_start_ns'])/1e6,
                            'capture_controller': (capture_now-capture_controller_started)/1e6,
                            'normalize': (normalize_ended-normalize_started)/1e6,
                            'external_round_trip': (returned-normalize_ended)/1e6,
                        }
                        result['capture_clock'] = raw['capture_clock']
                        result['capture_read_metrics'] = capture_reader.metrics
                        if 'bulk_read_metrics' in raw:
                            result['bulk_read_metrics'] = raw['bulk_read_metrics']
                        counts['captured_batches'] += 1
                        counts['observed_rows'] += len(raw['entities'])
                        counts['worker_results_checked'] += result['same_batch_oracle'] is True
                        counts['current_observed_results_checked'] += result.get('current_observed_oracle') is True
                        decisions[result['decision']] += 1
                        for file, value in ((raw_file, raw), (normalized_file, normalized), (tick_file, result)):
                            file.write(json.dumps(value, ensure_ascii=False, allow_nan=False)+'\n')
                    next_tick += 1/hz
                    wait = next_tick-time.monotonic()
                    if wait > 0:
                        time.sleep(wait)
                    else:
                        next_tick = time.monotonic()  # No catch-up queue or burst.
        except KeyboardInterrupt:
            status = 'user_interrupted'
        except Exception as error:
            status = 'failed'
            report['error'] = f'{type(error).__name__}: {error}'
            raise
        finally:
            host.close()
            report.update(status=status, elapsed_seconds=time.monotonic()-started,
                          identity=identity, counters=dict(counts), producer_rejected=dict(producer_rejects),
                          decisions=dict(decisions), host_exit_code=host.process.returncode,
                          capture_max_age_ms=CAPTURE_MAX_AGE_NS/1_000_000,
                          capture_clock='python.perf_counter_ns/QueryPerformanceCounter',
                          boundary='Read-only external observation; raw team not decoded. Worker receives only '
                                   'product tokens and unclassified XZ samples. No hooks, actions or AI CPU replacement.')
            (out / 'LIVE_RESULT.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
        if host.process.returncode:
            raise RuntimeError('shadow host failed: ' + '; '.join(host.errors))
        return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--self-test', action='store_true')
    parser.add_argument('--preflight', action='store_true')
    parser.add_argument('--live', action='store_true', help='bounded, exact-profile external raw shadow capture')
    parser.add_argument('--pid', type=int)
    parser.add_argument('--seconds', type=int, default=30)
    parser.add_argument('--hz', type=int, default=20)
    parser.add_argument('--mode', choices=('thread', 'process'), default='process')
    parser.add_argument('--variant', choices=('p0', 'p1'), default='p0')
    parser.add_argument('--capture-backend', choices=('narrow', 'bulk', 'native'), default='narrow')
    parser.add_argument('--out-dir', type=Path)
    args = parser.parse_args()
    if not args.self_test and not args.preflight and not args.live:
        parser.error('choose --self-test, --preflight and/or --live')
    if not 5 <= args.seconds <= 120 or not 1 <= args.hz <= 20:
        parser.error('seconds must be 5..120 and hz 1..20')
    out = args.out_dir or ROOT / 'temp/runs/ai-shadow-testkit-20261020' / str(time.time_ns())
    out.mkdir(parents=True, exist_ok=False)
    result = {'output_directory': str(out)}
    try:
        if args.self_test:
            result['self_test'] = self_test(out, args.variant)
        if args.preflight:
            result['readiness'] = preflight(out)
        if args.live:
            result['live'] = live(out, pid=args.pid, seconds=args.seconds, hz=args.hz, mode=args.mode,
                                  variant=args.variant, capture_backend=args.capture_backend)
    except Exception as error:
        result['error'] = f'{type(error).__name__}: {error}'
        raise
    finally:
        (out / 'RESULT.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(result, ensure_ascii=False))
    if result.get('live', {}).get('status') == 'profile_rejected':
        raise SystemExit(2)


if __name__ == '__main__':
    main()
