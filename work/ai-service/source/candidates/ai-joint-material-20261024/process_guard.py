"""Hold the exact controller process object, including its FILETIME identity."""
import ctypes as C
from ctypes import wintypes as W
import os


class ProcessGuard:
    def __init__(self, pid, creation_ticks=None):
        self.api = C.WinDLL('kernel32', use_last_error=True)
        self.api.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
        self.api.OpenProcess.restype = W.HANDLE
        self.api.GetProcessTimes.argtypes = [W.HANDLE] + [C.POINTER(W.FILETIME)] * 4
        self.api.GetProcessTimes.restype = W.BOOL
        self.api.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
        self.api.WaitForSingleObject.restype = W.DWORD
        self.api.CloseHandle.argtypes = [W.HANDLE]
        self.handle = self.api.OpenProcess(0x100000 | 0x1000, False, pid)
        if not self.handle:
            raise C.WinError(C.get_last_error())
        self.pid = pid
        try:
            times = [W.FILETIME() for _ in range(4)]
            if not self.api.GetProcessTimes(self.handle, *[C.byref(t) for t in times]):
                raise C.WinError(C.get_last_error())
            self.creation_ticks = times[0].dwLowDateTime | times[0].dwHighDateTime << 32
            if creation_ticks is not None and self.creation_ticks != creation_ticks:
                raise ValueError('controller process creation identity differs')
            if not self.alive():
                raise RuntimeError('controller has already exited')
        except BaseException:
            self.close()
            raise

    def alive(self):
        result = self.api.WaitForSingleObject(self.handle, 0)
        if result == 0xFFFFFFFF:
            raise C.WinError(C.get_last_error())
        return result == 0x102

    def close(self):
        if self.handle:
            self.api.CloseHandle(self.handle)
            self.handle = None

    def identity(self):
        return dict(pid=self.pid, creation_ticks=self.creation_ticks)


def current_identity():
    guard = ProcessGuard(os.getpid())
    try:
        return guard.identity()
    finally:
        guard.close()
