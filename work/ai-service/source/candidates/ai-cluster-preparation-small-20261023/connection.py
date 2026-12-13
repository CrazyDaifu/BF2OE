"""Bounded native mailbox pool and a persistent, framed publisher connection."""
from collections import Counter,deque
import importlib.util
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time

HERE=Path(__file__).resolve().parent
RECORD=struct.Struct('<IIQ')


class Connection:
    def __init__(self,allocation,out):
        self.responses=queue.Queue();self.closed=False;self.broken=False
        self.stderr=(Path(out)/'publisher.stderr.txt').open('w',encoding='utf-8')
        self.process=subprocess.Popen([str(HERE/'observer_timed.exe'),'--publisher-service',
            str(allocation['pid']),str(allocation['creation_ticks']),str(allocation['allocation_base'])],
            stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=self.stderr,creationflags=subprocess.CREATE_NO_WINDOW)
        def receive():
            try:
                for line in self.process.stdout:self.responses.put(json.loads(line))
            except BaseException as exc:self.responses.put(exc)
            finally:self.responses.put(EOFError('publisher service ended'))
        self.thread=threading.Thread(target=receive,daemon=True);self.thread.start()
        try:
            ready=self._receive()
            if ready!={'ready':True,'variant':129,'slots':8}:raise ValueError(f'publisher READY mismatch: {ready}')
        except BaseException:
            self.process.stdin.close()
            try:self.process.wait(timeout=2)
            except subprocess.TimeoutExpired:self.process.terminate();self.process.wait(timeout=2)
            self.stderr.close()
            raise

    def _receive(self):
        try:result=self.responses.get(timeout=5)
        except queue.Empty:
            self.broken=True
            raise TimeoutError('publisher response timeout; private allocation remains pinned')
        if isinstance(result,BaseException):raise RuntimeError(str(result))
        return result

    def call(self,op,slot=0,cookie=0,packet=b'',allow_stop_rejection=False):
        if self.closed or self.broken:raise RuntimeError('publisher service closed or response stream uncertain')
        body=struct.pack('<3I',op,slot,cookie)+packet
        self.process.stdin.write(struct.pack('<I',len(body))+body);self.process.stdin.flush()
        response=self._receive()
        if (response.get('op'),response.get('slot'),response.get('cookie'))!=(op,slot,cookie):
            self.broken=True
            raise ValueError('publisher response operation identity mismatch')
        if not response.get('ok'):
            stopped=(op==1 and allow_stop_rejection and response.get('state_changed') is False
                and response.get('state_before')==0 and response.get('state_after')==0
                and response.get('error')=='publishing is disabled/stopping or publisher lifetime is not pinned')
            if not stopped:raise RuntimeError(f'publisher rejected operation: {response}')
        return response

    def finish(self):
        response=self.call(3)
        self.closed=True;self.process.stdin.close();self.process.wait(timeout=5)
        self.thread.join(timeout=2);self.stderr.close()
        if self.process.returncode:raise RuntimeError('publisher service did not exit cleanly')
        return response


    def abort_transport(self):
        """End uncertain IPC before a standalone owner acknowledges the pin."""
        self.broken=True
        if self.process.poll() is None:self.process.terminate()
        self.process.wait(timeout=3)
        try:self.process.stdin.close()
        except OSError:pass
        self.thread.join(timeout=2);self.stderr.close();self.closed=True

