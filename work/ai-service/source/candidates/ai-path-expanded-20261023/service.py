"""Bounded asynchronous host transport; owned graph, no game writes."""
import ctypes
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time


class Clock:
    def __init__(self):
        self.lib=ctypes.WinDLL(str(Path(__file__).resolve().parent/'clock_bridge.dll'))
        self.lib.sample_tsc.argtypes=[ctypes.POINTER(ctypes.c_uint64),ctypes.POINTER(ctypes.c_uint32)]
        self.lib.sample_tsc.restype=ctypes.c_int

    def sample(self):
        t,a=ctypes.c_uint64(),ctypes.c_uint32()
        if not self.lib.sample_tsc(ctypes.byref(t),ctypes.byref(a)):
            raise RuntimeError('RDTSCP/invariant TSC unavailable')
        return dict(tsc=t.value,aux=a.value,host_ns=time.perf_counter_ns())


class Service:
    def __init__(self,exe,graph,threads,graph_generation,clock):
        self.clock=clock;self.graph_generation=graph_generation
        self.inputs=queue.Queue(maxsize=32);self.outputs=queue.Queue();self.errors=queue.Queue()
        self.process=subprocess.Popen([str(exe),'--serve',str(graph),str(threads)],stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,stderr=subprocess.PIPE,bufsize=65536)
        self.ready=threading.Event();self.ready_value=None;self.closed=False
        self.sent=0;self.completed=0;self.dropped=0
        self.reader=threading.Thread(target=self._read,daemon=True)
        self.writer=threading.Thread(target=self._write,daemon=True)
        self.reader.start();self.writer.start()
        if not self.ready.wait(10):
            self.process.terminate();raise RuntimeError('persistent worker did not become READY')
        self.check()

    def _read(self):
        try:
            while True:
                raw=self.process.stdout.readline()
                if not raw:break
                received=self.clock.sample()
                result=json.loads(raw)
                if self.ready_value is None:
                    self.ready_value=result;self.ready.set()
                else:
                    self.outputs.put(dict(result=result,received=received));self.completed+=1
            if not self.closed:self.errors.put('persistent worker stdout closed')
        except BaseException as exc:self.errors.put(str(exc))
        finally:self.ready.set()

    def _write(self):
        try:
            while True:
                item=self.inputs.get()
                if item is None:break
                self.process.stdin.write(struct.pack('<I',len(item))+item)
                self.process.stdin.flush()
                self.inputs.task_done()
            frame=b'QUIT'
            self.process.stdin.write(struct.pack('<I',len(frame))+frame);self.process.stdin.flush()
        except BaseException as exc:self.errors.put(str(exc))

    def check(self):
        if not self.errors.empty():raise RuntimeError(self.errors.get())

    def submit(self,batch_id,jobs):
        payload=struct.pack('<4sQQI',b'JOB2',batch_id,self.graph_generation,len(jobs))
        for j in jobs:
            payload+=struct.pack('<QQII6I4I',j['request_id'],j['generation'],j['start'],j['goal'],*j['xyz_bits'],j['config2c'],j['config30'],j['flag34'],j.get('slope_mode',1))
            alternate=list(j.get('alternate_goals',[]));regions=list(j.get('allowed_regions',[]))
            if len(alternate)>1000000 or len(regions)>65536:raise ValueError('owned set count bounds')
            if any(not isinstance(x,int) or not 0<=x<=0xffffffff for x in alternate):raise ValueError('alternate goal must be uint32')
            if any(not isinstance(x,int) or not 0<=x<=65535 for x in regions):raise ValueError('allowed region must be uint16')
            payload+=struct.pack('<II',len(alternate),len(regions))
            payload+=struct.pack('<'+'I'*(len(alternate)+len(regions)),*alternate,*regions)
        if len(payload)>67108864:raise ValueError('JOB2 frame too large')
        try:self.inputs.put_nowait(payload)
        except queue.Full:self.dropped+=len(jobs);return False
        self.sent+=1;return True

    def drain(self):
        self.check();out=[]
        while True:
            try:out.append(self.outputs.get_nowait())
            except queue.Empty:return out

    def finish(self):
        if self.closed:return
        self.closed=True
        self.inputs.put(None,timeout=5)
        self.writer.join(timeout=10)
        if self.writer.is_alive():self.process.terminate();raise RuntimeError('worker transport did not finish')
        self.process.wait(timeout=15);self.reader.join(timeout=5)
        if self.process.returncode:
            raise RuntimeError(self.process.stderr.read().decode('utf-8','replace'))
        self.check()
