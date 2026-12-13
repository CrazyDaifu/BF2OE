"""Reject overlapping controllers and lanes, including abandoned supervisors."""
import ctypes as C


class SessionLease:
    def __init__(self, pid, ticks, kind='Session'):
        self.api = C.WinDLL('kernel32', use_last_error=True)
        self.api.CreateMutexW.argtypes = [C.c_void_p, C.c_int, C.c_wchar_p]
        self.api.CreateMutexW.restype = C.c_void_p
        self.api.WaitForSingleObject.argtypes = [C.c_void_p, C.c_uint]
        self.api.WaitForSingleObject.restype = C.c_uint
        self.api.ReleaseMutex.argtypes = [C.c_void_p]
        self.api.CloseHandle.argtypes = [C.c_void_p]
        self.handle = self.api.CreateMutexW(None, False, f'Local\\BF2AIJoint{kind}_{pid}_{ticks}')
        if not self.handle:
            raise C.WinError(C.get_last_error())
        result = self.api.WaitForSingleObject(self.handle, 0)
        if result not in (0, 0x80):
            self.api.CloseHandle(self.handle)
            self.handle = None
            raise RuntimeError('已有联合会话或尚未退出的lane：' + kind)
        try:
            if kind == 'Session':
                # A dead supervisor abandons its mutex before its children finish.
                # Their independent leases stay held through restoration and reap.
                for lane in ('local', 'cluster'):
                    old = SessionLease(pid, ticks, 'Lane_' + lane)
                    old.close()
        except BaseException:
            self.close()
            raise

    def close(self):
        if self.handle:
            self.api.ReleaseMutex(self.handle)
            self.api.CloseHandle(self.handle)
            self.handle = None
