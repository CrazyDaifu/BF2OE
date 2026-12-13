"""Exercise existing Service transports with small, disposable Python workers."""
import importlib.util
import json
from pathlib import Path
import queue
import struct
import subprocess
import sys
import time
import types

from worker_lifetime import wrap_service

HERE = Path(__file__).resolve().parent


def worker(mode):
    if mode == 'eof':
        return
    if mode == 'malformed':
        print('{broken', flush=True)
        return
    print(json.dumps(dict(ready=True, graph_generation=1)), flush=True)
    while True:
        raw = sys.stdin.buffer.read(4)
        if not raw:
            return
        size, = struct.unpack('<I', raw)
        frame = sys.stdin.buffer.read(size)
        if frame == b'QUIT':
            return


class Clock:
    def sample(self):
        return dict(tsc=0, aux=0, host_ns=time.perf_counter_ns())


def main():
    receipts = []
    for lane, source in (('local', 'ai-path-expanded-20261023'),
                         ('cluster', 'ai-cluster-pending-20261023')):
        spec = importlib.util.spec_from_file_location('test_transport_' + lane,
            HERE.parent/source/'service.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        processes = []

        def popen(args, **kwargs):
            process = subprocess.Popen([sys.executable, '-u', str(Path(__file__).resolve()),
                                        '--worker', str(args[2])], **kwargs)
            processes.append(process)
            return process

        module.subprocess = types.SimpleNamespace(Popen=popen, PIPE=subprocess.PIPE)
        for case in ('normal', 'eof', 'malformed', 'finish_queue_error'):
            base = module.Service
            if case == 'finish_queue_error':
                class QueueFailure(base):
                    def finish(self):
                        self.closed = True
                        raise queue.Full('injected finish queue failure')
                base = QueueFailure
            managed = wrap_service(base)
            instance = managed.__new__(managed)
            error = None
            try:
                instance.__init__(sys.executable, case, 1, 1, Clock())
                instance.finish()
            except (RuntimeError, ValueError, queue.Full) as exc:
                error = str(exc)
            assert (error is None) == (case == 'normal'), (lane, case, error)
            receipt = instance.lifetime_receipt
            assert receipt and receipt['process_exited'] and not receipt['live_threads'], (lane, case, error, receipt)
            assert receipt['pipes_closed'], receipt
            assert all(p.poll() is not None for p in processes), 'worker survived adapter cleanup'
            assert instance.finish() == receipt, 'cleanup is not idempotent'
            receipts.append(dict(lane=lane, case=case, error=error, receipt=receipt))
    print(json.dumps(dict(passed=True, cases=receipts), indent=2))


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--worker':
        worker(sys.argv[2])
    else:
        main()
