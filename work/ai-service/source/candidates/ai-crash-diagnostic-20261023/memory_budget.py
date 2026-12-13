"""Read-only x86 address-space/commit metadata for allocation failures."""
import ctypes as C
from ctypes import wintypes as W


class Region(C.Structure):
    _fields_ = [('base', C.c_void_p), ('allocation_base', C.c_void_p),
                ('allocation_protect', W.DWORD), ('partition', W.WORD),
                ('size', C.c_size_t), ('state', W.DWORD), ('protect', W.DWORD), ('type', W.DWORD)]


class Performance(C.Structure):
    _fields_ = [('cb', W.DWORD)] + [(name, C.c_size_t) for name in
        ('commit_total', 'commit_limit', 'commit_peak', 'physical_total', 'physical_available',
         'system_cache', 'kernel_total', 'kernel_paged', 'kernel_nonpaged', 'page_size')] + [
        ('handles', W.DWORD), ('processes', W.DWORD), ('threads', W.DWORD)]


def survey(pid, ticks):
    # The handle is identity-bound, and no allocation/protection/write APIs exist here.
    from process_guard import ProcessGuard
    guard = ProcessGuard(pid, ticks)
    api = C.WinDLL('kernel32', use_last_error=True)
    api.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
    api.OpenProcess.restype = W.HANDLE
    api.CloseHandle.argtypes = [W.HANDLE]
    api.VirtualQueryEx.argtypes = [W.HANDLE, C.c_void_p, C.POINTER(Region), C.c_size_t]
    api.VirtualQueryEx.restype = C.c_size_t
    psapi = C.WinDLL('psapi', use_last_error=True)
    psapi.GetPerformanceInfo.argtypes = [C.POINTER(Performance), W.DWORD]
    psapi.GetPerformanceInfo.restype = W.BOOL
    cursor = 0
    spans = []
    totals = dict(free=0, reserved=0, committed=0)
    error = None
    query = None
    try:
        query = api.OpenProcess(0x400, False, pid)
        if not query:
            raise C.WinError(C.get_last_error())
        times = [W.FILETIME() for _ in range(4)]
        if not guard.api.GetProcessTimes(query, *[C.byref(t) for t in times]):
            raise C.WinError(C.get_last_error())
        actual = times[0].dwLowDateTime | times[0].dwHighDateTime << 32
        if actual != ticks or not guard.alive():
            raise ValueError('memory survey target identity changed or exited')
        while cursor < 0x100000000:
            region = Region()
            if not api.VirtualQueryEx(query, C.c_void_p(cursor), C.byref(region), C.sizeof(region)):
                error = dict(address=cursor, win32=C.get_last_error())
                break
            begin, size = int(region.base or 0), int(region.size)
            end = min(begin+size, 0x100000000)
            if size == 0 or end <= cursor:
                raise ValueError('VirtualQueryEx made no forward progress')
            label = {0x10000: 'free', 0x2000: 'reserved', 0x1000: 'committed'}.get(region.state)
            if label:
                totals[label] += end-max(begin, cursor)
            if label == 'free':
                # Reservation starts at allocation granularity (64 KiB).
                aligned = (begin+0xFFFF) & ~0xFFFF
                if aligned < end:
                    spans.append(dict(begin=aligned, end=end, bytes=end-aligned))
            cursor = end
        performance = Performance()
        performance.cb = C.sizeof(performance)
        commit = None
        if psapi.GetPerformanceInfo(C.byref(performance), C.sizeof(performance)):
            page = performance.page_size
            commit = dict(total=performance.commit_total*page, limit=performance.commit_limit*page,
                          remaining=(performance.commit_limit-performance.commit_total)*page,
                          physical_available=performance.physical_available*page)
        def largest(limit):
            return max((max(0, min(s['end'], limit)-s['begin']) for s in spans), default=0)
        sizes = dict(legacy_preparation=0x410000, compact_preparation=0xD0000,
                     compact_cluster_preparation=0x110000, formal_lane=0x490000)
        return dict(pid=pid, creation_ticks=ticks, queried_until=cursor, query_error=error,
            totals=totals, largest_free_below_2g=largest(0x80000000),
            largest_free_below_4g=largest(0x100000000),
            fitting_free_spans={name: sum(s['bytes'] >= size for s in spans) for name, size in sizes.items()},
            fitting_free_spans_below_2g={name: sum(max(0, min(s['end'], 0x80000000)-s['begin']) >= size
                for s in spans) for name, size in sizes.items()},
            fitting_free_spans_above_2g={name: sum(max(0, s['end']-max(s['begin'], 0x80000000)) >= size
                for s in spans) for name, size in sizes.items()},
            largest_free_spans=sorted(spans, key=lambda s: s['bytes'], reverse=True)[:12],
            system_commit=commit,
            limitation='Read-only metadata at sample time; free span/commit availability does not guarantee an allocation succeeds.')
    finally:
        if query:
            api.CloseHandle(query)
        guard.close()
