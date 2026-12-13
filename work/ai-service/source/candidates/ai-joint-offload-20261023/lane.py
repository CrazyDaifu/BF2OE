"""One isolated local/cluster controller for a jointly owned test session."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
SOURCES = dict(local='ai-path-expanded-20261023', cluster='ai-cluster-pending-20261023')


def save(path, value):
    path = Path(path)
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
    os.replace(temporary, path)


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def wait(path, session, timeout=90):
    until = time.monotonic() + timeout
    while not path.exists():
        if (session/'STOP').exists():
            raise RuntimeError('joint session stopped before stage admission')
        if time.monotonic() > until:
            raise TimeoutError('joint stage deadline: ' + str(path))
        time.sleep(.01)
    if (session/'STOP').exists():
        raise RuntimeError('joint session stopped')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('lane', choices=SOURCES)
    parser.add_argument('--session', type=Path)
    parser.add_argument('--validate', action='store_true')
    args = parser.parse_args()
    source = HERE.parent/SOURCES[args.lane]
    sys.path.insert(0, str(source))
    import run
    native = run.native if args.lane == 'local' else run.observe
    if args.validate:
        print(json.dumps(native.require_validation()))
        return
    session = args.session.resolve()
    config = read(session/'SESSION.json')
    out = session/args.lane
    out.mkdir(exist_ok=True)
    metadata = config['metadata'][args.lane]
    pid = metadata['pid']
    services = {}
    finished = threading.Event()
    native.NATIVE = HERE/args.lane/'observer_timed.exe'
    if args.lane == 'local':
        import publisher
        publisher.HERE = HERE/'local'
    else:
        import connection
        connection.HERE = HERE/'cluster'
    formal = out/('capture' if args.lane == 'local' else 'formal')

    def stop_watcher():
        sent = False
        while not finished.wait(.02):
            allocation = formal/'ALLOCATED.json'
            if not sent and (session/'STOP').exists() and allocation.exists():
                try:
                    a = read(allocation)
                    native.invoke('--request-stop', pid, a['creation_ticks'], a['allocation_base'])
                    save(out/'STOP_SENT.json', dict(sent=True))
                    sent = True
                except (OSError, ValueError, RuntimeError) as exc:
                    # Allocation/header may still be being installed. Retry until
                    # the child has either accepted STOP or finished cleanup.
                    save(out/'STOP_RETRY.json', dict(error=str(exc)))

    watcher = threading.Thread(target=stop_watcher, daemon=True)
    watcher.start()
    try:
        wait(session/('PREPARE_' + args.lane.upper()), session)
        reader_args = (pid,) if config['fixture'] else (pid, metadata['process_started_utc'])
        with native.helper.ProcessReader(*reader_args) as reader:
            if reader.creation_ticks != config['creation_ticks']:
                raise ValueError('joint process creation identity changed')
            if args.lane == 'local':
                if config['fixture']:
                    specs = [(metadata['tree'], metadata.get('polygon_count', 2),
                              metadata['rows'], metadata['neighbors'], metadata['costobject'])]
                else:
                    warmup = run.prepare_requests(pid, out)
                    specs = run.specs_from(warmup)
                    save(out/'WARMUP.json', dict(capture=str(warmup)))
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                maps = run.prepare_maps(out/'before', snap)
            else:
                if config['fixture']:
                    specs = [(metadata['tree'], metadata['graph'], 0, metadata['cluster_count'],
                              metadata['cluster_ptr'], metadata['portal_count'], metadata['portal_ptr'], 0)]
                    prepared = None
                else:
                    prepared, _ = run.phase(metadata, reader, 8, out/'preparation')
                    selected = {}
                    for r in prepared.requests.values():
                        if 'ready_event' in r:
                            e = r['ready_event']
                            selected[r['graph'], r['selector'] & 65535] = (r['tree'], r['graph'],
                                r['selector'] & 65535, e['w2'], e['w3'], e['w4'], e['w5'], 0)
                    specs = list(selected.values())
                    if not specs:
                        raise ValueError('no cluster requests during joint preparation')
                snap = run.snapshot(pid, reader.creation_ticks, specs, out/'before')
                maps = run.prepare_graphs(out/'before', snap)
                if prepared:
                    for key, m in maps.items():
                        m['runtime_selectors'] = sorted({r['selector'] for r in prepared.requests.values()
                            if (r['graph'], r['selector'] & 65535) == key and r.get('ready_event')})
            if not 1 <= len(maps) <= 2:
                raise ValueError('joint experiment supports 1..2 owned maps per lane; thread cap is 2')
            clock = run.Clock()
            count = 2 if len(maps) == 1 else 1
            for key, m in maps.items():
                graph = m['graph'] if args.lane == 'local' else m['graph_file']
                services[key] = run.Service(source/'worker.exe', graph, count, m['generation'], clock)
                ready = services[key].ready_value
                if not ready.get('ready') or ready['graph_generation'] != m['generation']:
                    raise ValueError('joint worker READY/generation mismatch')
                original_drain = services[key].drain
                def guarded_drain(drain=original_drain):
                    try:
                        if (session/('FAIL_' + args.lane.upper())).exists():
                            raise RuntimeError('injected joint worker failure: ' + args.lane)
                        return drain()
                    except BaseException:
                        (session/'STOP').touch()
                        raise
                services[key].drain = guarded_drain
            actual_threads = sum(s.ready_value['actual_threads'] for s in services.values())
            if actual_threads > 2:
                raise ValueError('joint lane actual worker thread cap exceeded')
            save(out/'READY.json', dict(pid=pid, creation_ticks=reader.creation_ticks,
                worker_threads=actual_threads, maps=len(maps), prepared=True))
            wait(session/'FORMAL', session)
            if args.lane == 'local':
                command = [sys.executable, '-X', 'utf8', '-B', str(HERE/'local_capture.py'), str(session)]
                capture, tracker, summary = run.live_phase(pid, config['seconds'], out, maps, services,
                    clock, reader, command=command)
                adopted = summary['adoption']['adopted']
            else:
                original_build = run.payload.build
                def joint_build(allocation, module):
                    data = bytearray(original_build(allocation, module))
                    struct.pack_into('<I', data, 0x58, 1)
                    return bytes(data)
                run.payload.build = joint_build
                tracker, summary = run.phase(metadata, reader, config['seconds'], formal, maps, services)
                if not summary['passed']:
                    raise RuntimeError('cluster requested joint stop: ' + str(summary['abort_reason']))
                adopted = summary['adopted']
            save(out/'SUMMARY.json', summary)
            save(out/'DONE.json', dict(passed=True, adopted=adopted, worker_threads=actual_threads))
    except BaseException as exc:
        save(out/'ERROR.json', dict(type=type(exc).__name__, error=str(exc)))
        (session/'STOP').touch()
        raise
    finally:
        for service in services.values():
            if not service.closed:
                try:
                    service.finish()
                except Exception as exc:
                    save(out/'WORKER_CLEANUP_ERROR.json', dict(error=str(exc)))
        finished.set()
        watcher.join(timeout=2)


if __name__ == '__main__':
    main()
