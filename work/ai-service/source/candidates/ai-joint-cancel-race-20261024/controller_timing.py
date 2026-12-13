"""Sample stage cycles on the calling controller thread, never scheduling work.

mark(name) closes the interval since begin_poll/the preceding mark under name.
The caller ends the poll before sleeping. IO and worker thread cycles are excluded;
wall time is elapsed time and can include waits. Cycles are not converted to CPU
seconds, percentages or FPS, and samples are never extrapolated.
"""
import ctypes as C
import time


try:
    _kernel = C.WinDLL('kernel32', use_last_error=True)
    _cycle_query = _kernel.QueryThreadCycleTime
    _cycle_query.argtypes = (C.c_void_p, C.POINTER(C.c_uint64))
    _cycle_query.restype = C.c_int
    _current_thread = _kernel.GetCurrentThread
    _current_thread.argtypes = ()
    _current_thread.restype = C.c_void_p
    # GetCurrentThread returns the -2 pseudo handle. It refers to the calling
    # thread on every query, owns no resource, and must not be closed.
    _thread_handle = _current_thread()
except Exception:
    _cycle_query = None


def _thread_cycles():
    if _cycle_query is None:
        raise OSError('QueryThreadCycleTime unavailable')
    cycles = C.c_uint64()
    if not _cycle_query(_thread_handle, C.byref(cycles)):
        raise C.WinError(C.get_last_error())
    return cycles.value


class ControllerTiming:
    def __init__(self, lane, cpu_clock=_thread_cycles, wall_clock=time.perf_counter_ns):
        self.lane = lane
        self._cpu_clock, self._wall_clock = cpu_clock, wall_clock
        self._state = 0
        self._enabled, self._active = True, False
        self._reason = None
        self._poll_count = self._sampled_polls = self._completed_polls = 0
        self._cpu = self._wall = 0
        self._stages = {}

    def _disable(self, reason):
        self._enabled = self._active = False
        self._reason = reason

    def _read(self):
        try:
            cpu = self._cpu_clock()
        except Exception as error:
            self._disable('cpu_clock_exception:' + type(error).__name__)
            return None
        try:
            wall = self._wall_clock()
        except Exception as error:
            self._disable('wall_clock_exception:' + type(error).__name__)
            return None
        if type(cpu) is not int or type(wall) is not int or cpu < 0 or wall < 0:
            self._disable('invalid_clock_value')
            return None
        return cpu, wall

    def begin_poll(self):
        if not self._enabled:
            return
        if self._active:
            self._disable('poll_begin_before_end')
            return
        self._poll_count += 1
        self._state = (1664525 * self._state + 1013904223) & 0xffffffff
        if self._state & 63:
            return
        clocks = self._read()
        if clocks is not None:
            self._cpu, self._wall = clocks
            self._active = True
            self._sampled_polls += 1

    def mark(self, stage_name):
        if not self._active:
            return
        if type(stage_name) is not str or not stage_name:
            self._disable('invalid_stage_name')
            return
        clocks = self._read()
        if clocks is None:
            return
        cpu, wall = clocks
        if cpu < self._cpu or wall < self._wall:
            self._disable('clock_went_backwards')
            return
        cpu_cycles, wall_ns = cpu - self._cpu, wall - self._wall
        stage = self._stages.setdefault(stage_name, dict(sample_count=0, cpu_cycles=0, wall_ns=0, max_cpu_cycles=0))
        stage['sample_count'] += 1
        stage['cpu_cycles'] += cpu_cycles
        stage['wall_ns'] += wall_ns
        stage['max_cpu_cycles'] = max(stage['max_cpu_cycles'], cpu_cycles)
        self._cpu, self._wall = cpu, wall

    def end_poll(self):
        if not self._active:
            return
        self.mark('other')
        if self._active:
            self._completed_polls += 1
        self._active = False

    def snapshot(self):
        return dict(schema='controller-thread-stage-sample-v1', lane=self.lane,
            unit='cycles',
            enabled=self._enabled, reason=self._reason, active=self._active,
            poll_count=self._poll_count, sampled_poll_count=self._sampled_polls,
            completed_sampled_polls=self._completed_polls,
            sampling='LCG32 low-six-bits zero; one poll per 64; no extrapolation',
            stages={name: dict(values) for name, values in self._stages.items()},
            scope='Sampled calling controller thread cycles only; excludes IO/worker thread cycles. '
                'Caller ends poll before sleep. wall_ns is elapsed time, not CPU time. '
                'No conversion to CPU seconds, percentages or FPS; no unsampled-work estimate.')
