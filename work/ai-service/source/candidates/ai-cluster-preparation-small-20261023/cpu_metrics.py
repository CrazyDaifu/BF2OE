"""Two-point read-only Windows process CPU metrics; no game memory access.

Call start after installation and finish before helpers exit / final drain.
CPU seconds sum all threads. core_equivalents = CPU seconds / observed wall
seconds, without normalizing by machine core count. Cycles are raw counters,
not a duration or FPS measurement. Late helpers have shorter observed windows.
"""
from __future__ import annotations

import ctypes as C
from ctypes import wintypes as W
import os
import time


def _ticks(value):
    return (value.dwHighDateTime << 32) | value.dwLowDateTime


class Meter:
    def __init__(self, pid: int, helper_pids: dict[str, int]):
        if os.name != 'nt':
            raise OSError('Windows process metrics required')
        self._api = C.WinDLL('kernel32', use_last_error=True)
        for name, args, result in (
            ('OpenProcess', [W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
            ('CloseHandle', [W.HANDLE], W.BOOL),
            ('GetProcessTimes', [W.HANDLE] + [C.POINTER(W.FILETIME)] * 4, W.BOOL),
            ('QueryProcessCycleTime', [W.HANDLE, C.POINTER(C.c_ulonglong)], W.BOOL),
        ):
            method = getattr(self._api, name)
            method.argtypes, method.restype = args, result
        self._pids = {'bf2': int(pid)}
        self._handles = {}
        self._initial = {}
        self._start_ns = None
        self._finished = False
        for label, helper_pid in helper_pids.items():
            self.add(label, helper_pid)

    @staticmethod
    def _error(operation):
        code = C.get_last_error()
        return OSError(code, f'{operation}: {C.FormatError(code).strip()}')

    def _sample(self, handle):
        before = time.perf_counter_ns()
        created, exited, kernel, user = (W.FILETIME() for _ in range(4))
        if not self._api.GetProcessTimes(handle, C.byref(created), C.byref(exited),
                                         C.byref(kernel), C.byref(user)):
            raise self._error('GetProcessTimes')
        cycles = C.c_ulonglong()
        if not self._api.QueryProcessCycleTime(handle, C.byref(cycles)):
            raise self._error('QueryProcessCycleTime')
        after = time.perf_counter_ns()
        return {'sample_ns': (before + after) // 2,
                'sample_span_ns': after - before, 'creation_ticks': _ticks(created),
                'kernel_100ns': _ticks(kernel), 'user_100ns': _ticks(user),
                'cycles': cycles.value}

    def _open(self, label):
        handle = self._api.OpenProcess(0x1000, False, self._pids[label])
        if not handle:
            raise self._error(f'OpenProcess QUERY_LIMITED_INFORMATION ({label})')
        try:
            initial = self._sample(handle)
        except BaseException:
            self._api.CloseHandle(handle)
            raise
        self._handles[label], self._initial[label] = handle, initial

    def add(self, label: str, pid: int):
        """Register helper; if started, immediately take its first sample."""
        if self._finished:
            raise RuntimeError('Meter already finished')
        if not isinstance(label, str) or not label or label in self._pids:
            raise ValueError('helper label must be nonempty and unique; bf2 is reserved')
        pid = int(pid)
        if pid <= 0 or pid in self._pids.values():
            raise ValueError('process PID must be positive and unique')
        self._pids[label] = pid
        if self._start_ns is not None:
            try:
                self._open(label)
            except BaseException:
                del self._pids[label]
                raise

    def start(self):
        if self._start_ns is not None or self._finished:
            raise RuntimeError('Meter can only start once')
        if self._pids['bf2'] <= 0:
            raise ValueError('bf2 PID must be positive')
        self._start_ns = time.perf_counter_ns()
        try:
            for label in self._pids:
                self._open(label)
        except BaseException:
            self.close()
            raise

    def finish(self) -> dict:
        if self._start_ns is None or self._finished:
            raise RuntimeError('Meter must be started and unfinished')
        try:
            final = {label: self._sample(handle)
                     for label, handle in self._handles.items()}
            end_ns = time.perf_counter_ns()
            processes = {}
            for label, last in final.items():
                first = self._initial[label]
                if first['creation_ticks'] != last['creation_ticks']:
                    raise RuntimeError(f'process identity changed: {label}')
                wall = (last['sample_ns'] - first['sample_ns']) / 1e9
                kernel = (last['kernel_100ns'] - first['kernel_100ns']) / 1e7
                user = (last['user_100ns'] - first['user_100ns']) / 1e7
                cycles = last['cycles'] - first['cycles']
                if wall <= 0 or min(kernel, user, cycles) < 0:
                    raise RuntimeError(f'invalid process counter delta: {label}')
                processes[label] = {
                    'pid': self._pids[label], 'creation_ticks': first['creation_ticks'],
                    'elapsed_seconds': wall, 'kernel_seconds': kernel,
                    'user_seconds': user, 'cpu_seconds': kernel + user,
                    'core_equivalents': (kernel + user) / wall, 'cycles': cycles,
                    'start_offset_seconds': (first['sample_ns'] - self._start_ns) / 1e9,
                    'sample_span_ns': [first['sample_span_ns'], last['sample_span_ns']],
                }
            wall = (end_ns - self._start_ns) / 1e9
            total_cpu = sum(p['cpu_seconds'] for p in processes.values())
            return {'schema': 'BF2_PROCESS_CPU_METRICS_V1',
                    'elapsed_seconds': wall, 'processes': processes,
                    'observed_total_cpu_seconds': total_cpu,
                    'observed_total_core_equivalents': total_cpu / wall,
                    'observed_total_cycles': sum(p['cycles'] for p in processes.values()),
                    'scope': 'Two samples; late helpers cover only their observed window. '
                             'All process threads; CPU/wall is cores, cycles are not time/FPS.'}
        finally:
            self.close()

    def close(self):
        """Release query handles, including when capture aborts before finish."""
        for handle in self._handles.values():
            self._api.CloseHandle(handle)
        self._handles.clear()
        self._finished = True
