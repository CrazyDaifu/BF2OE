"""Existing named mapping access. Never creates a mapping or guesses pointers."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
PREFIX=0x1000
FORMAL_SIZES={26:0x490000,30:0xA70000}
SLOT_SIZES={26:0x10000,30:0xCC000}
FORMAL_SIZE=FORMAL_SIZES[26]
MAPPING_SIZE=0xA71000

def formal_size(variant):
 try:return FORMAL_SIZES[variant]
 except KeyError:raise ValueError('unsupported shared mapping variant') from None

def slot_size(variant):
 try:return SLOT_SIZES[variant]
 except KeyError:raise ValueError('unsupported shared mapping variant') from None
DESCRIPTOR=struct.Struct('<8s10I2Q')
kernel=C.WinDLL('kernel32',use_last_error=True)
for name,args,result in (
 ('OpenFileMappingW',(W.DWORD,W.BOOL,W.LPCWSTR),W.HANDLE),
 ('MapViewOfFile',(W.HANDLE,W.DWORD,W.DWORD,W.DWORD,C.c_size_t),C.c_void_p),
 ('UnmapViewOfFile',(C.c_void_p,),W.BOOL),('CloseHandle',(W.HANDLE,),W.BOOL),
 ('CreateMutexW',(C.c_void_p,W.BOOL,W.LPCWSTR),W.HANDLE),
 ('WaitForSingleObject',(W.HANDLE,W.DWORD),W.DWORD),
 ('ReleaseMutex',(W.HANDLE,),W.BOOL),
 ('OpenProcess',(W.DWORD,W.BOOL,W.DWORD),W.HANDLE),
 ('GetProcessTimes',(W.HANDLE,C.POINTER(W.FILETIME),C.POINTER(W.FILETIME),C.POINTER(W.FILETIME),C.POINTER(W.FILETIME)),W.BOOL)):
 f=getattr(kernel,name);f.argtypes=args;f.restype=result
access=C.CDLL(str(HERE/'shared_access.dll'))
access.shared_load32.argtypes=(C.c_void_p,);access.shared_load32.restype=C.c_uint32
access.shared_store32.argtypes=(C.c_void_p,C.c_uint32);access.shared_store32.restype=None
access.shared_slot_headers_v1.argtypes=(C.c_void_p,C.c_uint32,C.c_uint32,C.c_uint64,C.c_uint64,C.c_uint32,C.c_uint32,C.c_void_p,C.c_uint32)
access.shared_slot_headers_v1.restype=C.c_uint32
SLOT_HEADERS=struct.Struct('<16I')

def _error(label):return OSError(C.get_last_error(),label)
def process_ticks(handle):
 times=[W.FILETIME() for _ in range(4)]
 if not kernel.GetProcessTimes(handle,*[C.byref(t) for t in times]):raise _error('GetProcessTimes')
 return times[0].dwLowDateTime|(times[0].dwHighDateTime<<32)

class NamedMutex:
 def __init__(self,name,timeout=5000):
  self.handle=kernel.CreateMutexW(None,False,name);self.held=False
  if not self.handle:raise _error('CreateMutex')
  status=kernel.WaitForSingleObject(self.handle,timeout)
  if status not in (0,0x80):self.close();raise RuntimeError('allocation operation lock timeout' if timeout else 'another publisher client owns this allocation')
  self.held=True
 def close(self):
  if self.handle:
   if self.held:kernel.ReleaseMutex(self.handle);self.held=False
   kernel.CloseHandle(self.handle);self.handle=None
 def __enter__(self):return self
 def __exit__(self,*_):self.close()

class OperationMutex:
 """One named handle per Connection; ownership lasts for one bounded batch."""
 def __init__(self,name,metrics,timeout=5000):
  self.handle=None;self.held=False;self.metrics=metrics;self.timeout=timeout
  metrics['operation_mutex_create_calls']+=1
  self.handle=kernel.CreateMutexW(None,False,name)
  if not self.handle:raise _error('CreateMutex operation')
  metrics['operation_mutex_handles_created']+=1
 def __enter__(self):
  if not self.handle or self.held:raise RuntimeError('operation mutex closed or already acquired')
  self.metrics['operation_mutex_wait_calls']+=1
  status=kernel.WaitForSingleObject(self.handle,self.timeout)
  if status not in (0,0x80):
   if status==0x102:self.metrics['operation_mutex_timeouts']+=1
   if status==0xFFFFFFFF:raise _error('WaitForSingleObject operation')
   raise RuntimeError('allocation operation lock timeout' if status==0x102 else f'allocation operation lock status {status}')
  self.held=True;self.metrics['operation_mutex_acquired']+=1
  self.metrics['operation_mutex_abandoned']+=int(status==0x80)
  return self
 def __exit__(self,*_):
  if not self.handle or not self.held:raise RuntimeError('operation mutex ownership missing')
  self.metrics['operation_mutex_release_calls']+=1
  if not kernel.ReleaseMutex(self.handle):raise _error('ReleaseMutex operation')
  self.held=False;self.metrics['operation_mutex_released']+=1
 def close(self):
  if self.handle:
   if self.held:raise RuntimeError('cannot close an owned operation mutex')
   self.metrics['operation_mutex_close_calls']+=1
   if not kernel.CloseHandle(self.handle):raise _error('CloseHandle operation mutex')
   self.handle=None;self.metrics['operation_mutex_handles_closed']+=1

class SharedView:
 def __init__(self,allocation,*,write=False,variant=None):
  self.allocation=dict(allocation);self.handle=self.address=self.process=None
  a=self.allocation;self.pid=int(a['pid']);self.ticks=int(a['creation_ticks']);self.base=int(a['allocation_base'])
  self.variant=int(variant if variant is not None else a['variant']);self.nonce=int(a['mapping_nonce'])
  self.formal_size=formal_size(self.variant);self.slot_size=slot_size(self.variant)
  if a.get('mapping_offset')!=PREFIX or a.get('mapping_size')!=MAPPING_SIZE or not 0x10000<=self.base<=0xFFFFFFFF-self.formal_size or not self.nonce:raise ValueError('shared mapping metadata bounds')
  name=a['mapping_name']
  if not isinstance(name,str) or not 1<=len(name)<=200 or '\x00' in name:raise ValueError('shared mapping name')
  try:
   self.process=kernel.OpenProcess(0x1000|0x100000,False,self.pid)
   if not self.process:raise _error('OpenProcess identity')
   if process_ticks(self.process)!=self.ticks or not self.alive():raise ValueError('process creation identity mismatch')
   self.handle=kernel.OpenFileMappingW(0x6 if write else 0x4,False,name)
   if not self.handle:raise _error('OpenFileMapping existing mapping')
   self.address=kernel.MapViewOfFile(self.handle,0x6 if write else 0x4,0,0,MAPPING_SIZE)
   if not self.address:raise _error('MapViewOfFile')
   self.validate()
  except BaseException:self.close();raise
 def validate(self):
  if not self.address or access.shared_load32(self.address+12)!=1:raise ValueError('shared mapping is not ready')
  values=DESCRIPTOR.unpack(C.string_at(self.address,DESCRIPTOR.size))
  expected=(b'BF2SHM01',2,1,self.pid,1 if self.variant==26 else 2,self.variant,self.formal_size,self.base,PREFIX,MAPPING_SIZE,0,self.ticks,self.nonce)
  if values!=expected or access.shared_load32(self.address+12)!=1:raise ValueError('shared mapping identity mismatch')
 def alive(self):return bool(self.process and kernel.WaitForSingleObject(self.process,0)==0x102)
 def pointer(self,address,size):
  if type(address) is not int or type(size) is not int or size<0 or address<self.base or address+size>self.base+self.formal_size:raise ValueError('shared formal range')
  if not self.address:raise RuntimeError('shared view closed')
  return self.address+PREFIX+address-self.base
 def read(self,address,size):return C.string_at(self.pointer(address,size),size)
 def word(self,address):return access.shared_load32(self.pointer(address,4))
 def slot_headers(self):
  """Fresh atomic status/cookie pairs for all eight slots in one FFI call."""
  if not self.address:raise RuntimeError('shared view closed')
  words=(C.c_uint32*16)()
  status=access.shared_slot_headers_v1(self.address,MAPPING_SIZE,self.pid,self.ticks,self.nonce,self.base,self.variant,words,16)
  if status:raise ValueError('shared mapping is not ready' if status==1 else 'shared mapping identity mismatch')
  values=SLOT_HEADERS.unpack(words)
  return tuple(values[index:index+2] for index in range(0,16,2))
 def close(self):
  if self.address:kernel.UnmapViewOfFile(self.address);self.address=None
  if self.handle:kernel.CloseHandle(self.handle);self.handle=None
  if self.process:kernel.CloseHandle(self.process);self.process=None

class SharedProcessReader:
 """Translate only formal-buffer addresses; delegate all engine reads."""
 def __init__(self,backing_reader,allocation=None,*,allocation_path=None,close_backing=False):
  self.backing=backing_reader;self.creation_ticks=backing_reader.creation_ticks
  self.process_started_utc=getattr(backing_reader,'process_started_utc',None)
  self.allocation_path=Path(allocation_path) if allocation_path is not None else None
  self.close_backing=close_backing;self.view=None;self.closed=False
  self.metrics=dict(shared_read_calls=0,shared_read_bytes=0,remote_read_calls=0,remote_read_requested_bytes=0)
  if allocation is not None:self.attach(allocation)
 def attach(self,allocation):
  if self.view:raise RuntimeError('shared reader already attached')
  if int(allocation['creation_ticks'])!=self.creation_ticks:raise ValueError('shared reader process changed')
  self.view=SharedView(allocation)
 def read(self,address,size):
  if self.closed or type(address) is not int or type(size) is not int or not 0<size<=4096 or not 0x10000<=address<=0xFFFFFFFF-size:return None
  if self.view is None and self.allocation_path is not None and self.allocation_path.exists():
   self.attach(json.loads(self.allocation_path.read_text(encoding='utf-8-sig')))
  if self.view is not None:
   start,end=self.view.base,self.view.base+self.view.formal_size
   if address<end and address+size>start:
    if address<start or address+size>end:return None
    if access.shared_load32(self.view.address+12)!=1:return None
    self.metrics['shared_read_calls']+=1;self.metrics['shared_read_bytes']+=size
    return self.view.read(address,size)
  self.metrics['remote_read_calls']+=1;self.metrics['remote_read_requested_bytes']+=size
  return self.backing.read(address,size)
 def alive(self):return not self.closed and self.backing.alive() and (self.view is None or self.view.alive())
 def slot_headers(self,base):
  if self.closed:return None
  if self.view is None and self.allocation_path is not None and self.allocation_path.exists():
   self.attach(json.loads(self.allocation_path.read_text(encoding='utf-8-sig')))
  if self.view is None or type(base) is not int or base!=self.view.base:return None
  values=self.view.slot_headers()
  self.metrics['shared_read_calls']+=1;self.metrics['shared_read_bytes']+=SLOT_HEADERS.size
  return values
 def close(self):
  if self.view:self.view.close();self.view=None
  if self.close_backing:self.backing.close()
  self.closed=True
 def __enter__(self):return self
 def __exit__(self,*_):self.close()
 def __getattr__(self,name):return getattr(self.backing,name)
