"""Read-only eligibility for the qualified x86 dynamic exception handler."""
import ctypes as C
from ctypes import wintypes as W


def require_owner_read_policy(pid,creation_ticks):
    k=C.WinDLL('kernel32',use_last_error=True)
    k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD];k.OpenProcess.restype=W.HANDLE
    k.CloseHandle.argtypes=[W.HANDLE];k.CloseHandle.restype=W.BOOL
    k.WaitForSingleObject.argtypes=[W.HANDLE,W.DWORD];k.WaitForSingleObject.restype=W.DWORD
    k.GetProcessTimes.argtypes=[W.HANDLE]+[C.POINTER(W.FILETIME)]*4;k.GetProcessTimes.restype=W.BOOL
    k.IsWow64Process.argtypes=[W.HANDLE,C.POINTER(W.BOOL)];k.IsWow64Process.restype=W.BOOL
    try:
        dep=k.GetProcessDEPPolicy
    except AttributeError as exc:
        raise RuntimeError('当前系统无法查询目标DEP策略；未启用owner几何快照。') from exc
    dep.argtypes=[W.HANDLE,C.POINTER(W.DWORD),C.POINTER(W.BOOL)];dep.restype=W.BOOL
    handle=k.OpenProcess(0x100400,False,pid)
    if not handle:raise C.WinError(C.get_last_error())
    try:
        def check_instance():
            times=[W.FILETIME() for _ in range(4)]
            if not k.GetProcessTimes(handle,*[C.byref(t) for t in times]):raise C.WinError(C.get_last_error())
            actual=times[0].dwLowDateTime|(times[0].dwHighDateTime<<32)
            if actual!=int(creation_ticks) or k.WaitForSingleObject(handle,0)!=0x102:
                raise ValueError('owner read policy process instance changed or exited')
        check_instance()
        wow64=W.BOOL()
        if not k.IsWow64Process(handle,C.byref(wow64)):raise C.WinError(C.get_last_error())
        if not wow64.value:raise RuntimeError('owner几何快照仅支持当前已验证的32位WOW64目标。')
        flags=W.DWORD();permanent=W.BOOL()
        if not dep(handle,C.byref(flags),C.byref(permanent)):
            raise RuntimeError('无法确认目标DEP策略，未安装owner几何快照：'+str(C.WinError(C.get_last_error())))
        if flags.value!=0:
            raise RuntimeError('目标启用了DEP或不支持的执行策略，未安装owner几何快照；请继续使用上一版已测候选。')
        check_instance()
        return dict(pid=pid,creation_ticks=str(creation_ticks),wow64=True,
            depFlags=flags.value,depPermanent=bool(permanent.value),policyChanged=False,
            scope='Observed DEP-disabled x86 process; no image flag inference or process policy modification.')
    finally:
        if not k.CloseHandle(handle):raise C.WinError(C.get_last_error())
