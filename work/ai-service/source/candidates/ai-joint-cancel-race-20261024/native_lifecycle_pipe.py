"""Small authenticated-by-client-PID local pipe for native AIL2 lifecycle events.

The native hook publisher is a separate integration seam. This module never
discovers or modifies a target process; it only accepts bounded messages from
the exact BF2 PID whose FILETIME identity is pinned by the watcher.
"""
import ctypes as C
from ctypes import wintypes as W
import json
import os

SCHEMA='BF2OE_AI_LIFECYCLE_PIPE_V2'
MAX_MESSAGE=4096


def _object_pairs(items):
    out={}
    for key,value in items:
        if key in out:raise ValueError('duplicate lifecycle event key')
        out[key]=value
    return out


def _word_pair(value,name):
    if not isinstance(value,dict) or set(value)!={'low','high'}:
        raise ValueError('invalid '+name)
    if any(type(value[k]) is not int or not 0<=value[k]<=0xffffffff for k in ('low','high')):
        raise ValueError('invalid '+name)
    if value['low']==0 and value['high']==0:raise ValueError('zero '+name)
    return value['high']<<32|value['low']


def _token_tuple(event,name):
    """Wire IDs are 64-bit fields; module/session IDs complete each AIL2 token."""
    module=_word_pair(event.get('module_token'),name+' module token')
    session=_word_pair(event.get('session_nonce'),name+' session nonce')
    token=_word_pair(event.get(name+'_id'),name+' id')
    return module,session,token


def validate_event(raw,*,pid,creation_ticks,client_pid):
    if type(raw) is not bytes or not 1<=len(raw)<=MAX_MESSAGE:raise ValueError('lifecycle message size')
    event=json.loads(raw.decode('utf-8'),object_pairs_hook=_object_pairs)
    if not isinstance(event,dict) or event.get('schema')!=SCHEMA or event.get('abi')!=2:
        raise ValueError('unsupported native lifecycle ABI')
    if type(client_pid) is not int or client_pid!=pid:raise ValueError('named-pipe client PID differs from target')
    if type(event.get('pid')) is not int or event['pid']!=pid or type(event.get('creation_ticks')) is not int or event['creation_ticks']!=creation_ticks:
        raise ValueError('native lifecycle target identity mismatch')
    if type(event.get('generation')) is not int or not 1<=event['generation']<=0xffffffffffffffff:
        raise ValueError('invalid native lifecycle generation')
    if event.get('type') not in ('map_ready','stop_requested','module_lease_released','pre_admission_failed'):
        raise ValueError('unknown native lifecycle event')
    _word_pair(event.get('module_token'),'module token')
    _word_pair(event.get('session_nonce'),'session nonce')
    if event['type']=='map_ready':
        if not isinstance(event.get('native_receipt'),str) or not event['native_receipt'] or len(event['native_receipt'])>256:
            raise ValueError('MapReady requires the native completion receipt')
        # MapReady is readiness only; AcquireLease is an explicit ACP2 call.
        if 'lease_id' in event:
            _token_tuple(event,'lease')
    if event['type'] in ('stop_requested','module_lease_released'):
        _token_tuple(event,'stop')
        _token_tuple(event,'lease')
    if event['type']=='pre_admission_failed':
        if event.get('no_owner_hook_or_lease') is not True or not isinstance(event.get('first_stderr'),str):
            raise ValueError('pre-admission failure requires native no-resource proof and first stderr')
    return event


class NamedPipeServer:
    """Windows message-mode, local-only pipe. Client PID is checked per message."""
    def __init__(self,name,*,pid,creation_ticks):
        if os.name!='nt':raise OSError('native lifecycle pipe is Windows-only')
        if not name.startswith('\\\\.\\pipe\\BF2OE_AI_') or len(name)>240:
            raise ValueError('invalid lifecycle pipe name')
        self.name=name;self.pid=pid;self.creation_ticks=creation_ticks
        self.k=C.WinDLL('kernel32',use_last_error=True)
        self.k.CreateNamedPipeW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,W.DWORD,W.DWORD,W.DWORD,W.DWORD,C.c_void_p]
        self.k.CreateNamedPipeW.restype=W.HANDLE
        self.k.ConnectNamedPipe.argtypes=[W.HANDLE,C.c_void_p];self.k.ConnectNamedPipe.restype=W.BOOL
        self.k.GetNamedPipeClientProcessId.argtypes=[W.HANDLE,C.POINTER(W.ULONG)];self.k.GetNamedPipeClientProcessId.restype=W.BOOL
        self.k.ReadFile.argtypes=[W.HANDLE,C.c_void_p,W.DWORD,C.POINTER(W.DWORD),C.c_void_p];self.k.ReadFile.restype=W.BOOL
        self.k.DisconnectNamedPipe.argtypes=[W.HANDLE];self.k.DisconnectNamedPipe.restype=W.BOOL
        self.k.CloseHandle.argtypes=[W.HANDLE];self.k.CloseHandle.restype=W.BOOL
        self.k.CancelIoEx.argtypes=[W.HANDLE,C.c_void_p];self.k.CancelIoEx.restype=W.BOOL
        self.handle=None;self.closed=False

    def receive(self):
        if self.closed:raise EOFError('lifecycle pipe closed')
        invalid=C.c_void_p(-1).value
        handle=self.k.CreateNamedPipeW(self.name,0x00000001,0x00000004|0x00000002|0x00000008,1,0,MAX_MESSAGE,0,None)
        if handle in (None,invalid):raise C.WinError(C.get_last_error())
        self.handle=handle
        try:
            connected=self.k.ConnectNamedPipe(handle,None)
            if not connected and C.get_last_error()!=535:raise C.WinError(C.get_last_error())
            client=W.ULONG()
            if not self.k.GetNamedPipeClientProcessId(handle,C.byref(client)):raise C.WinError(C.get_last_error())
            buf=C.create_string_buffer(MAX_MESSAGE);got=W.DWORD()
            if not self.k.ReadFile(handle,buf,MAX_MESSAGE,C.byref(got),None):raise C.WinError(C.get_last_error())
            return validate_event(buf.raw[:got.value],pid=self.pid,creation_ticks=self.creation_ticks,client_pid=int(client.value))
        finally:
            self.k.DisconnectNamedPipe(handle);self.k.CloseHandle(handle);self.handle=None

    def close(self):
        self.closed=True
        handle=self.handle
        if handle:
            self.k.CancelIoEx(handle,None)

