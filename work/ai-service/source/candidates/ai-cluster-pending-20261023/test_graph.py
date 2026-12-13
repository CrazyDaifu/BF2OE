"""Synthetic snapshot/owned graph tests. Never enumerates or touches BF2."""
import importlib.util
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location('owned_cluster_graph_test', HERE / 'graph.py')
graph = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(graph)


def main():
    out = HERE / 'graph-fixture-results' / str(time.time_ns())
    out.mkdir(parents=True)
    child = subprocess.Popen([str(HERE/'snapshot.exe'), '--fixture'], stdin=subprocess.PIPE,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8')
    lines = queue.Queue()
    def pump():
        for line in child.stdout: lines.put(line)
    threading.Thread(target=pump, daemon=True).start()
    def receive():
        try: return json.loads(lines.get(timeout=5))
        except queue.Empty as exc: raise AssertionError('synthetic target stopped responding') from exc
    def command(value):
        child.stdin.write(value+'\n'); child.stdin.flush(); return receive()
    cases = []
    try:
        metadata = receive()
        (out/'FIXTURE.json').write_text(json.dumps(metadata, indent=2), encoding='utf-8')
        values = [metadata[k] for k in ('tree','graph','selector','cluster_count','cluster_ptr',
                                       'portal_count','portal_ptr','cost_object')]
        heartbeat = command('ping')['heartbeat']
        def run(name, values_override=None, ticks=None, success=False, raw=None):
            nonlocal heartbeat
            spec = out/(name+'.spec.bin')
            spec.write_bytes(raw if raw is not None else b'BF2CLSS1'+struct.pack('<I8I',1,*(values if values_override is None else values_override)))
            target = out/name
            result = subprocess.run([str(HERE/'snapshot.exe'),'--snapshot',str(metadata['pid']),
                                     str(ticks or metadata['creation_ticks']),str(spec),str(target)],
                                    capture_output=True, text=True, encoding='utf-8', timeout=15)
            assert (result.returncode == 0) == success, (name,result.stdout,result.stderr)
            time.sleep(.025)
            current = command('ping')['heartbeat']
            assert current > heartbeat, (name, 'thread restoration not confirmed')
            heartbeat = current
            cases.append(dict(name=name,exit_code=result.returncode,stderr=result.stderr,heartbeat=current))
            if success:
                snapshot = json.loads((target/'SNAPSHOT.json').read_text())
                assert snapshot['threads_resumed'] and snapshot['suspended_threads'] >= 2
                item = snapshot['maps'][0]
                for key,stride in graph.STRIDES.items():
                    assert (target/item['files'][key]).stat().st_size == item['counts'][key]*stride
                return graph.Graph.from_snapshot(target/'SNAPSHOT.json')
        owned = run('normal',success=True)
        assert owned.clusters[1]['degree'] == 2 and owned.selector == 0
        assert owned.portal(0,0)['destination'] == 1
        assert owned.reverse_ordinal(owned.portal(0,0)) == 0
        assert owned.reverse_ordinal(owned.portal(1,1)) == 0
        assert owned.reverse_ordinal(owned.portal(2,0)) == 1
        assert owned.pair_cost(1,0,1) == owned.pair_cost(1,1,0) == 1
        assert owned.pair_cost(1,0,0) == 0
        assert owned.costs == (-1,1)
        run('wrong_ticks',ticks=metadata['creation_ticks']+1)
        wrong = values.copy();wrong[1] = 1;run('bad_graph_pointer',wrong)
        wrong = values.copy();wrong[3] += 1;run('changed_cluster_identity',wrong)
        wrong = values.copy();wrong[6] += 4;run('changed_portal_identity',wrong)
        wrong = values.copy();wrong[2] = 1;run('selector_span',wrong)
        command('bad_count');run('bad_count');command('good_count')
        command('bad_destination');run('bad_destination');command('good_destination')
        command('bad_weight');run('bad_weight');command('good_weight')
        wrong = values.copy();wrong[-1] = 0
        assert run('optional_cost_absent',wrong,success=True).costs == ()
        run('bad_magic',raw=b'wrongtag'+struct.pack('<I8I',1,*values))
        restored = run('normal_after_errors',success=True)
        assert restored.weights == (0,1)
        result = dict(passed=True,cases=cases,graph_assertions='paircost symmetry/prefix, reverse XYZ+polygon matching, owned counts, optional material costs')
        (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
        print(out/'RESULT.json')
    finally:
        if child.poll() is None:
            child.stdin.write('quit\n');child.stdin.flush()
            child.wait(timeout=5)
        assert child.returncode == 0, child.stderr.read()


if __name__ == '__main__': main()
