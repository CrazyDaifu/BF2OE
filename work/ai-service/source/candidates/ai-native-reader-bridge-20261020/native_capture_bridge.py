"""Trusted-profile Python controller for an external read-only native collector."""
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import queue
import subprocess
import threading
import time

EXE = Path(__file__).resolve().parents[1]/'ai-native-reader-20261020/native_reader.exe'
SCOPE = 'EXTERNAL_NATIVE_RAW_CAPTURE'


def qpc_frequency():
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    frequency = ctypes.c_longlong()
    counter = ctypes.c_longlong()
    kernel.QueryPerformanceFrequency.argtypes = [ctypes.POINTER(ctypes.c_longlong)]
    kernel.QueryPerformanceFrequency.restype = wintypes.BOOL
    kernel.QueryPerformanceCounter.argtypes = [ctypes.POINTER(ctypes.c_longlong)]
    kernel.QueryPerformanceCounter.restype = wintypes.BOOL
    if not kernel.QueryPerformanceFrequency(ctypes.byref(frequency)) or frequency.value <= 0:
        raise RuntimeError('QPC frequency unavailable')
    before = time.perf_counter_ns()
    if not kernel.QueryPerformanceCounter(ctypes.byref(counter)):
        raise RuntimeError('QPC unavailable')
    after = time.perf_counter_ns()
    converted = counter.value*1_000_000_000//frequency.value
    if not before-1000 <= converted <= after+1000:
        raise RuntimeError('Python perf_counter and native QPC do not share the expected clock origin')
    return frequency.value


class NativeCapture:
    def __init__(self, metadata, creation_ticks):
        self.process = None
        self.messages = queue.Queue()
        self.errors = []
        self.metadata = metadata
        self.frequency = qpc_frequency()
        self.last_metrics = {'calls': 0, 'requested_bytes': 0, 'failed_calls': 0}
        command = [str(EXE), str(metadata['pid']), str(creation_ticks), str(metadata['exe_base']),
                   str(metadata['exe_size']), str(metadata['aidll_base'])]
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True, encoding='utf-8',
                                        creationflags=subprocess.CREATE_NO_WINDOW)
        self.output_thread = threading.Thread(target=self._output, daemon=True)
        self.error_thread = threading.Thread(target=self._errors, daemon=True)
        self.output_thread.start()
        self.error_thread.start()
        try:
            ready = self._receive()
            if (ready.get('record') != 'ready' or ready.get('scope') != SCOPE or
                    ready.get('pid') != metadata['pid'] or ready.get('creation_ticks') != creation_ticks or
                    ready.get('qpc_frequency') != self.frequency):
                raise RuntimeError('native collector ready identity/clock mismatch')
        except BaseException:
            self.close()
            raise

    def _output(self):
        try:
            for line in self.process.stdout:
                self.messages.put(json.loads(line))
        except Exception as error:
            self.messages.put(error)
        finally:
            self.messages.put(None)

    def _errors(self):
        for line in self.process.stderr:
            self.errors.append(line.rstrip())

    def _receive(self):
        try:
            value = self.messages.get(timeout=5)
        except queue.Empty:
            raise RuntimeError('native collector response timed out') from None
        if isinstance(value, Exception):
            raise RuntimeError(f'invalid native collector output: {value}')
        if value is None:
            raise RuntimeError('native collector exited: '+'; '.join(self.errors))
        return value

    def read_raw_frame(self, reader, layout, *, epoch, sequence, identity,
                       profile_gates_passed=False, clock=time.perf_counter_ns):
        if not profile_gates_passed or not identity:
            raise ValueError('native capture requires upper-layer profile gates')
        if any(getattr(layout, key) != self.metadata[key] for key in ('exe_base', 'exe_size', 'aidll_base')):
            raise ValueError('native capture layout changed')
        for key in ('pid', 'exe_base', 'aidll_base'):
            if identity.get(key) != self.metadata[key]:
                raise ValueError('native capture identity changed')
        before = clock()
        self.process.stdin.write(f'{epoch} {sequence}\n')
        self.process.stdin.flush()
        response = self._receive()
        returned = clock()
        if (response.get('scope') != SCOPE or response.get('epoch') != epoch or
                response.get('sequence') != sequence or response.get('record') not in ('capture', 'capture_error')):
            raise RuntimeError('native capture response provenance mismatch')
        start = response['capture_start_qpc']*1_000_000_000//self.frequency
        end = response['capture_end_qpc']*1_000_000_000//self.frequency
        if not before-1000 <= start <= end <= returned+1000:
            raise RuntimeError('native capture clock/provenance outside request interval')
        metrics = response['capture_read_metrics']
        if any(type(metrics.get(k)) is not int or metrics[k] < 0 for k in self.last_metrics):
            raise RuntimeError('invalid native read metrics')
        self.last_metrics = metrics
        reader.metrics.update(metrics)
        if response['record'] == 'capture_error':
            raise ValueError(response['error'])
        return {'scope': 'runtime_raw_spatial_observation', 'capture_epoch': epoch, 'sequence': sequence,
                'capture_start_ns': start, 'capture_end_ns': end, 'roster_stable': True,
                'identity': identity, 'profile_gates_passed': True, 'entities': response['entities'],
                'producer_rejected': response['producer_rejected'],
                'native_lifetime_confirmed': False, 'engine_apply_allowed': False,
                'bulk_read_metrics': response['bulk_read_metrics'],
                'native_capture_transport': 'persistent_external_json_pipe',
                'native_qpc_frequency': self.frequency}

    def close(self):
        if self.process is None:
            return
        if self.process.stdin and not self.process.stdin.closed:
            try:
                self.process.stdin.close()
            except OSError:
                pass
        try:
            self.process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=3)
        self.output_thread.join(timeout=1)
        self.error_thread.join(timeout=1)
        self.process.stdout.close()
        self.process.stderr.close()

    def __enter__(self): return self
    def __exit__(self, *args): self.close()
