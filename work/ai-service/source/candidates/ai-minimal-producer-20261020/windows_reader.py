"""Windows discovery and bounded read-only process access; no profile approval.

discover() enumerates metadata only. ProcessReader opens VM_READ/query rights.
No process writes, target calls, allocation, hooks, or supported-binary registry.
"""
from __future__ import annotations

import ctypes as C
from ctypes import wintypes as W
from datetime import datetime, timedelta, timezone
import os
import ntpath

TH32CS_SNAPPROCESS = 0x00000002
TH32CS_SNAPMODULE = 0x00000008
TH32CS_SNAPMODULE32 = 0x00000010
PROCESS_VM_READ = 0x0010
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
ERROR_NO_MORE_FILES = 18
ERROR_BAD_LENGTH = 24
INVALID_HANDLE_VALUE = C.c_void_p(-1).value


class PROCESSENTRY32W(C.Structure):
    _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD),
                ('th32ProcessID', W.DWORD), ('th32DefaultHeapID', C.c_size_t),
                ('th32ModuleID', W.DWORD), ('cntThreads', W.DWORD),
                ('th32ParentProcessID', W.DWORD), ('pcPriClassBase', W.LONG),
                ('dwFlags', W.DWORD), ('szExeFile', W.WCHAR * 260)]


class MODULEENTRY32W(C.Structure):
    _fields_ = [('dwSize', W.DWORD), ('th32ModuleID', W.DWORD),
                ('th32ProcessID', W.DWORD), ('GlblcntUsage', W.DWORD),
                ('ProccntUsage', W.DWORD), ('modBaseAddr', C.c_void_p),
                ('modBaseSize', W.DWORD), ('hModule', W.HMODULE),
                ('szModule', W.WCHAR * 256), ('szExePath', W.WCHAR * 260)]


def _api():
    if os.name != 'nt':
        raise OSError('Windows API required')
    k = C.WinDLL('kernel32', use_last_error=True)
    signatures = {
        'CreateToolhelp32Snapshot': ([W.DWORD, W.DWORD], W.HANDLE),
        'Process32FirstW': ([W.HANDLE, C.POINTER(PROCESSENTRY32W)], W.BOOL),
        'Process32NextW': ([W.HANDLE, C.POINTER(PROCESSENTRY32W)], W.BOOL),
        'Module32FirstW': ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
        'Module32NextW': ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
        'OpenProcess': ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
        'ReadProcessMemory': ([W.HANDLE, C.c_void_p, C.c_void_p,
                               C.c_size_t, C.POINTER(C.c_size_t)], W.BOOL),
        'CloseHandle': ([W.HANDLE], W.BOOL),
        'GetProcessTimes': ([W.HANDLE, C.POINTER(W.FILETIME), C.POINTER(W.FILETIME),
                             C.POINTER(W.FILETIME), C.POINTER(W.FILETIME)], W.BOOL),
        'QueryFullProcessImageNameW': ([W.HANDLE, W.DWORD, W.LPWSTR,
                                       C.POINTER(W.DWORD)], W.BOOL),
    }
    for name, (args, result) in signatures.items():
        method = getattr(k, name)
        method.argtypes, method.restype = args, result
    return k


def _error(message):
    code = C.get_last_error()
    return OSError(code, f'{message}: {C.FormatError(code).strip()}')


def _times(k, handle):
    created, exited, kernel, user = W.FILETIME(), W.FILETIME(), W.FILETIME(), W.FILETIME()
    if not k.GetProcessTimes(handle, C.byref(created), C.byref(exited), C.byref(kernel), C.byref(user)):
        raise _error('GetProcessTimes failed')
    ticks = (created.dwHighDateTime << 32) | created.dwLowDateTime
    stamp = datetime(1601, 1, 1, tzinfo=timezone.utc) + timedelta(microseconds=ticks // 10)
    return ticks, stamp.isoformat(), bool(exited.dwHighDateTime or exited.dwLowDateTime)


def _snapshot(k, flags, pid):
    # Toolhelp documents ERROR_BAD_LENGTH as retryable for module snapshots.
    for _ in range(4):
        handle = k.CreateToolhelp32Snapshot(flags, pid)
        if handle not in (None, INVALID_HANDLE_VALUE):
            return handle
        if C.get_last_error() != ERROR_BAD_LENGTH:
            break
    raise _error('CreateToolhelp32Snapshot failed')


def _entries(k, flags, pid, entry_type, first, following):
    handle = _snapshot(k, flags, pid)
    try:
        entry = entry_type()
        entry.dwSize = C.sizeof(entry)
        ok = getattr(k, first)(handle, C.byref(entry))
        while ok:
            # A fresh copy avoids retaining the subsequently overwritten buffer.
            yield entry_type.from_buffer_copy(entry)
            entry.dwSize = C.sizeof(entry)
            ok = getattr(k, following)(handle, C.byref(entry))
        if C.get_last_error() != ERROR_NO_MORE_FILES:
            raise _error(f'{following} failed')
    finally:
        k.CloseHandle(handle)


def _path_key(path):
    value = ntpath.normpath(path)
    if value.startswith('\\\\?\\'):
        value = value[4:]
    return ntpath.normcase(value)


def select_module(modules, name, *, process_image_path=None):
    """Collapse repeated entries, never collapse different mapped images.

    The executable must also match QueryFullProcessImageNameW, rather than a
    second DLL/image whose basename happens to be BF2.exe.
    """
    unique = {}
    for module in modules:
        if module['name'].lower() != name.lower():
            continue
        if process_image_path is not None and _path_key(module['path']) != _path_key(process_image_path):
            continue
        key = (_path_key(module['path']), module['base'], module['size'])
        unique.setdefault(key, module)
    matches = list(unique.values())
    if len(matches) > 1:
        detail = '; '.join(f"{m['path']} base=0x{m['base']:X} size=0x{m['size']:X}" for m in matches)
        raise ValueError(f'ambiguous loaded {name} mappings: {detail}')
    return matches[0] if matches else None


def discover(pid=None):
    """Return actual loaded module metadata or deferred; never read game memory.

    A 64-bit Python interpreter is recommended; SNAPMODULE32 includes x86 modules.
    No guessing among multiple BF2 processes or multiple AIDLL modules is done.
    """
    if pid is not None and (type(pid) is not int or not 1 <= pid <= 0xFFFFFFFF):
        raise ValueError('invalid PID')
    k = _api()
    found = [e.th32ProcessID for e in _entries(k, TH32CS_SNAPPROCESS, 0,
              PROCESSENTRY32W, 'Process32FirstW', 'Process32NextW')
             if e.szExeFile.lower() == 'bf2.exe' and (pid is None or e.th32ProcessID == pid)]
    if not found:
        return {'status': 'deferred', 'reason': 'BF2 process not found', 'pid': pid}
    if len(found) != 1:
        raise ValueError(f'multiple BF2 processes; specify PID: {found}')
    pid = found[0]
    handle = k.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not handle:
        raise _error('query-only OpenProcess failed')
    try:
        creation_ticks, started, exited = _times(k, handle)
        if exited:
            return {'status': 'deferred', 'reason': 'BF2 exited', 'pid': pid}
        path = C.create_unicode_buffer(32768)
        length = W.DWORD(len(path))
        if not k.QueryFullProcessImageNameW(handle, 0, path, C.byref(length)):
            raise _error('QueryFullProcessImageNameW failed')
        modules = [{'name': e.szModule, 'path': e.szExePath,
                    'base': int(e.modBaseAddr or 0), 'size': int(e.modBaseSize)}
                   for e in _entries(k, TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid,
                         MODULEENTRY32W, 'Module32FirstW', 'Module32NextW')]
        if _times(k, handle)[2]:
            return {'status': 'deferred', 'reason': 'BF2 exited during discovery', 'pid': pid}
        metadata = {'status': 'ready', 'pid': pid, 'process_started_utc': started,
                    'process_creation_ticks': creation_ticks, 'exe_path': path.value,
                    'modules': modules}
        for label, name in (('exe', 'bf2.exe'), ('aidll', 'aidll.dll')):
            try:
                m = select_module(modules, name, process_image_path=path.value if label == 'exe' else None)
            except ValueError as error:
                error.discovery = metadata
                raise
            if m is None:
                metadata.update(status='deferred', reason=f'loaded {name} module not found')
                continue
            metadata.update({label+'_path': m['path'], label+'_base': m['base'], label+'_size': m['size']})
        return metadata
    finally:
        k.CloseHandle(handle)


class ProcessReader:
    def __init__(self, pid, expected_started_utc=None):
        if type(pid) is not int or not 1 <= pid <= 0xFFFFFFFF:
            raise ValueError('invalid PID')
        self.kernel, self.handle = _api(), None
        self.handle = self.kernel.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
        if not self.handle:
            raise _error('read-only OpenProcess failed')
        try:
            self.creation_ticks, self.process_started_utc, exited = _times(self.kernel, self.handle)
            if exited or (expected_started_utc is not None and expected_started_utc != self.process_started_utc):
                raise ValueError('process exited or PID creation identity changed')
        except BaseException:
            self.close()
            raise

    def read(self, address, size):
        if (type(address) is not int or type(size) is not int or
                not 0 < size <= 4096 or not 0x10000 <= address <= 0xFFFFFFFF-size):
            return None
        if not self.handle:
            return None
        buffer = C.create_string_buffer(size)
        received = C.c_size_t()
        ok = self.kernel.ReadProcessMemory(self.handle, C.c_void_p(address), buffer,
                                           size, C.byref(received))
        return buffer.raw if ok and received.value == size else None

    def alive(self):
        if not self.handle:
            return False
        ticks, _, exited = _times(self.kernel, self.handle)
        return ticks == self.creation_ticks and not exited

    def close(self):
        if self.handle:
            self.kernel.CloseHandle(self.handle)
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()
