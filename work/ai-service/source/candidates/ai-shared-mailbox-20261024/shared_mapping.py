"""Existing named mapping access. Never creates a mapping or guesses pointers."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
PREFIX=0x1000
FORMAL_SIZE=0x490000
MAPPING_SIZE=PREFIX+FORMAL_SIZE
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

class SharedView:
 def __init__(self,allocation,*,write=False,variant=None):
  self.allocation=dict(allocation);self.handle=self.address=self.process=None
  a=self.allocation;self.pid=int(a['pid']);self.ticks=int(a['creation_ticks']);self.base=int(a['allocation_base'])
  self.variant=int(variant if variant is not None else a['variant']);self.nonce=int(a['mapping_nonce'])
  if self.variant not in (26,29) or a.get('mapping_offset')!=PREFIX or a.get('mapping_size')!=MAPPING_SIZE or not 0x10000<=self.base<=0xFFFFFFFF-FORMAL_SIZE or not self.nonce:raise ValueError('shared mapping metadata bounds')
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
  expected=(b'BF2SHM01',1,1,self.pid,1 if self.variant==26 else 2,self.variant,FORMAL_SIZE,self.base,PREFIX,MAPPING_SIZE,0,self.ticks,self.nonce)
  if values!=expected or access.shared_load32(self.address+12)!=1:raise ValueError('shared mapping identity mismatch')
 def alive(self):return bool(self.process and kernel.WaitForSingleObject(self.process,0)==0x102)
 def pointer(self,address,size):
  if type(address) is not int or type(size) is not int or size<0 or address<self.base or address+size>self.base+FORMAL_SIZE:raise ValueError('shared formal range')
  if not self.address:raise RuntimeError('shared view closed')
  return self.address+PREFIX+address-self.base
 def read(self,address,size):return C.string_at(self.pointer(address,size),size)
 def word(self,address):return access.shared_load32(self.pointer(address,4))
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
   start,end=self.view.base,self.view.base+FORMAL_SIZE
   if address<end and address+size>start:
    if address<start or address+size>end:return None
    if access.shared_load32(self.view.address+12)!=1:return None
    self.metrics['shared_read_calls']+=1;self.metrics['shared_read_bytes']+=size
    return self.view.read(address,size)
  self.metrics['remote_read_calls']+=1;self.metrics['remote_read_requested_bytes']+=size
  return self.backing.read(address,size)
 def alive(self):return not self.closed and self.backing.alive() and (self.view is None or self.view.alive())
 def close(self):
  if self.view:self.view.close();self.view=None
  if self.close_backing:self.backing.close()
  self.closed=True
 def __enter__(self):return self
 def __exit__(self,*_):self.close()
 def __getattr__(self,name):return getattr(self.backing,name)
