"""Verified process affinity for the product controller and its new workers."""
import ctypes as C
from ctypes import wintypes as W
import os

PROCESS_QUERY_LIMITED_INFORMATION=0x1000
PROCESS_SET_INFORMATION=0x0200


def _api():
    if os.name!='nt':raise OSError('Windows process affinity APIs are unavailable')
    k=C.WinDLL('kernel32',use_last_error=True)
    k.GetCurrentProcess.restype=W.HANDLE
    k.GetCurrentProcessId.restype=W.DWORD
    k.GetProcessAffinityMask.argtypes=[W.HANDLE,C.POINTER(C.c_size_t),C.POINTER(C.c_size_t)]
    k.GetProcessAffinityMask.restype=W.BOOL
    k.SetProcessAffinityMask.argtypes=[W.HANDLE,C.c_size_t]
    k.SetProcessAffinityMask.restype=W.BOOL
    k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD];k.OpenProcess.restype=W.HANDLE
    k.CloseHandle.argtypes=[W.HANDLE];k.CloseHandle.restype=W.BOOL
    return k


def _read(k,handle):
    process,system=C.c_size_t(),C.c_size_t()
    if not k.GetProcessAffinityMask(handle,C.byref(process),C.byref(system)):
        raise C.WinError(C.get_last_error())
    return process.value,system.value


def set_controller_affinity():
    """Widen only this new controller to the OS-reported allowed process mask."""
    try:
        k=_api();handle=k.GetCurrentProcess();before,allowed=_read(k,handle)
        if not allowed:raise OSError('system allowed affinity mask is empty')
        changed=False
        if before!=allowed:
            if not k.SetProcessAffinityMask(handle,allowed):raise C.WinError(C.get_last_error())
            changed=True
        actual,system=_read(k,handle)
        if actual!=allowed or system!=allowed:
            raise OSError('process affinity did not match the verified allowed mask')
        count=actual.bit_count() if hasattr(int,'bit_count') else bin(actual).count('1')
        return dict(status='confirmed' if count>1 else 'degraded-single-cpu',beforeMask='0x%x'%before,
            allowedMask='0x%x'%allowed,actualMask='0x%x'%actual,allowedCpuCount=count,changed=changed)
    except Exception as exc:
        return dict(status='degraded-unverified',error='%s: %s'%(type(exc).__name__,exc),actualMask=None,allowedCpuCount=None)


def observe_worker_affinity(pid):
    """Read, do not mutate, the actual new worker process mask after launch."""
    handle=None
    try:
        k=_api();handle=k.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,False,int(pid))
        if not handle:raise C.WinError(C.get_last_error())
        actual,allowed=_read(k,handle)
        count=actual.bit_count() if hasattr(int,'bit_count') else bin(actual).count('1')
        return dict(status='confirmed' if actual and actual&~allowed==0 and count>1 else 'degraded-single-cpu-or-mask',
            pid=int(pid),actualMask='0x%x'%actual,allowedMask='0x%x'%allowed,allowedCpuCount=count)
    except Exception as exc:
        return dict(status='degraded-unverified',pid=int(pid),error='%s: %s'%(type(exc).__name__,exc))
    finally:
        if handle:
            try:k.CloseHandle(handle)
            except Exception:pass
