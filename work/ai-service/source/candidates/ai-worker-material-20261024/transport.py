"""Bounded binary worker transport for both owned search lanes.

Service keeps the historical submit/drain/finish API. The worker only receives
owned graph files and value jobs; no live game memory API is used here.
"""
import ctypes
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time

HERE = Path(__file__).resolve().parent
MAX_FRAME = 67108864
LANES = {1: 'local', 2: 'cluster'}


class Clock:
    def __init__(self):
        self.lib = ctypes.WinDLL(str(HERE.parent / 'ai-path-expanded-20261023/clock_bridge.dll'))
        self.lib.sample_tsc.argtypes = [ctypes.POINTER(ctypes.c_uint64), ctypes.POINTER(ctypes.c_uint32)]
        self.lib.sample_tsc.restype = ctypes.c_int

    def sample(self):
        t, a = ctypes.c_uint64(), ctypes.c_uint32()
        if not self.lib.sample_tsc(ctypes.byref(t), ctypes.byref(a)):
            raise RuntimeError('RDTSCP/invariant TSC unavailable')
        return dict(tsc=t.value, aux=a.value, host_ns=time.perf_counter_ns())


class Decoder:
    def __init__(self, raw):
        self.raw, self.offset = raw, 0

    def values(self, fmt):
        size = struct.calcsize(fmt)
        if size > len(self.raw) - self.offset:
            raise ValueError('truncated binary response')
        out = struct.unpack_from(fmt, self.raw, self.offset)
        self.offset += size
        return out

    def scalar(self, fmt):
        return self.values('<' + fmt)[0]

    def text(self):
        count = self.scalar('H')
        if count > len(self.raw) - self.offset:
            raise ValueError('truncated response string')
        out = self.raw[self.offset:self.offset + count].decode('ascii')
        self.offset += count
        return out

    def vector(self, maximum=10000000):
        count = self.scalar('I')
        if count > maximum or 4 * count > len(self.raw) - self.offset:
            raise ValueError('response vector bounds')
        return list(self.values(f'<{count}I'))

    def done(self):
        if self.offset != len(self.raw):
            raise ValueError('trailing binary response bytes')


def material_overrides(job):
    patches=job.get('material_overrides',[])
    if not isinstance(patches,list) or len(patches)>2:
        raise ValueError('material override list/count')
    out=[];previous=-1
    for patch in patches:
        if not isinstance(patch,dict) or set(patch)!= {'polygon','before','after'}:
            raise ValueError('material override fields')
        if any(type(patch[k]) is not int or not 0<=patch[k]<=0xFFFFFFFF for k in patch):
            raise ValueError('material override must contain uint32')
        polygon=patch['polygon']
        if polygon<=previous or polygon not in (job['start'],job['goal']) or patch['before']==patch['after']:
            raise ValueError('material override endpoint/order/no-op')
        previous=polygon;out.append(dict(patch))
    return out


def encode(batch_id, generation, jobs, lane):
    if lane!=1:raise ValueError('material worker transport is local only')
    if not 0 < batch_id <= 0xffffffffffffffff or len(jobs) > 100000:
        raise ValueError('batch identity/count')
    payload = bytearray(struct.pack('<4sQQI', b'JOB3', batch_id, generation, len(jobs)))
    for j in jobs:
        if lane == 1:
            payload += struct.pack('<QQII6I4I', j['request_id'], j['generation'], j['start'], j['goal'],
                                   *j['xyz_bits'], j['config2c'], j['config30'], j['flag34'], j.get('slope_mode', 1))
            alternate, regions = j.get('alternate_goals', []), j.get('allowed_regions', [])
            if len(alternate) > 1000000 or len(regions) > 65536:
                raise ValueError('owned set count bounds')
            if any(not isinstance(x, int) or not 0 <= x <= 0xffffffff for x in alternate):
                raise ValueError('alternate goal must be uint32')
            if any(not isinstance(x, int) or not 0 <= x <= 65535 for x in regions):
                raise ValueError('allowed region must be uint16')
            payload += struct.pack('<II', len(alternate), len(regions))
            payload += struct.pack(f'<{len(alternate)}I', *alternate)
            payload += struct.pack(f'<{len(regions)}I', *regions)
            patches=material_overrides(j)
            payload += struct.pack('<I',len(patches))
            for patch in patches:payload += struct.pack('<III',patch['polygon'],patch['before'],patch['after'])
        else:
            payload += struct.pack('<QQII6I3I', j['request_id'], j['generation'], j['start'], j['goal'],
                                   *j['xyz_bits'], j['selector'], j.get('max_iterations', 0), j.get('max_depth', 0xffffffff))
    if len(payload) > MAX_FRAME:
        raise ValueError('request frame too large')
    return struct.pack('<I', len(payload)) + payload


def echo(job, lane):
    names = ('request_id', 'generation', 'start', 'goal')
    out = {k: job[k] for k in names}
    out['xyz_bits'] = list(job['xyz_bits'])
    if lane == 1:
        out.update({k: job[k] for k in ('config2c', 'config30', 'flag34')})
        out.update(slope_mode=job.get('slope_mode', 1), alternate_goals=list(job.get('alternate_goals', [])),
                   allowed_regions=list(job.get('allowed_regions', [])),material_overrides=material_overrides(job))
    else:
        out.update(selector=job['selector'], max_iterations=job.get('max_iterations', 0), max_depth=job.get('max_depth', 0xffffffff))
    return out


def decode_result(raw, pending, lane, threads, graph_generation, *, compact=False):
    d = Decoder(raw)
    tag, actual_lane, batch, generation, actual_threads, ms, published_tsc, published_aux, count = d.values('<4sIQQIdQII')
    if (tag, actual_lane, generation, actual_threads) != (b'RES4', lane, graph_generation, threads):
        raise ValueError('binary response lane/generation/thread identity mismatch')
    jobs = pending.get(batch)
    if jobs is None or count != len(jobs):
        raise ValueError('unknown/duplicate response batch or result count mismatch')
    results = []
    for job in jobs:
        rid, request_generation = d.values('<QQ')
        if (rid, request_generation) != (job['request_id'], job['generation']):
            raise ValueError('binary result request identity mismatch')
        answer = dict(job)
        patch_count=d.scalar('I')
        if patch_count>2:raise ValueError('binary material echo count')
        patches=[dict(zip(('polygon','before','after'),d.values('<III'))) for _ in range(patch_count)]
        if patches!=job.get('material_overrides',[]):raise ValueError('binary material override echo mismatch')
        answer['material_overrides']=patches
        answer['status'] = d.text()
        if lane == 1:
            answer['terminal_reason'] = d.text()
            values = d.values('<IdQQQQQI')
            for key, value in zip(('terminal_polygon', 'cost', 'expansions', 'updates', 'reopens', 'path_hash', 'finished_tsc', 'finished_aux'), values):
                answer[key] = str(value) if key == 'path_hash' else value
            answer['polygon_path'] = d.vector()
            nsteps = d.scalar('I')
            if nsteps > 10000000 or nsteps * 12 > len(raw) - d.offset:
                raise ValueError('portal step bounds')
            words = d.values(f'<{nsteps * 3}I')
            answer['portal_steps'] = [dict(polygon=words[k], ordinal=words[k+1], destination=words[k+2]) for k in range(0, len(words), 3)]
            answer['prepared_status']=d.text()
            numeric_count=d.scalar('I')
            if numeric_count>201*5 or numeric_count*4>len(raw)-d.offset:
                raise ValueError('response vector bounds')
            if numeric_count%5:raise ValueError('prepared numeric stride')
            if answer['prepared_status']=='ready':
                if answer['status']!='found' or numeric_count!=len(answer['polygon_path'])*5 or not numeric_count:
                    raise ValueError('prepared result shape')
            elif numeric_count:raise ValueError('unprepared result contains node bytes')
            numeric_raw=raw[d.offset:d.offset+numeric_count*4];d.offset+=numeric_count*4
            answer.update(prepared_base=0x10000,prepared_node_count=numeric_count//5,
                prepared_numeric_wire_bytes=numeric_count*4)
            if compact:
                # Keep the exact RES4 words JSON-recordable. The publication
                # codec constructs the 44B private nodes from these 20B rows.
                answer['prepared_numeric_wire_hex']=numeric_raw.hex()
            else:
                # The rich/debug contract keeps its original canonical image.
                numeric_words=struct.unpack('<'+'I'*numeric_count,numeric_raw)
                node_words=[]
                for index in range(numeric_count//5):
                    g,f,x,y,z=numeric_words[index*5:index*5+5]
                    parent=0 if index==0 else 0x10000+(index-1)*44
                    node_words.extend((0,0,parent,parent,answer['polygon_path'][index],g,f,index,x,y,z))
                answer['prepared_node_bytes_hex']=struct.pack('<'+'I'*len(node_words),*node_words).hex()
        else:
            values = d.values('<QQQQII')
            answer.update(zip(('expansions', 'updates', 'reopens', 'finished_tsc', 'finished_aux', 'counter'), values))
            answer['cluster_path'] = d.vector(65535)
            answer['incoming_portals'] = d.vector(65535)
            answer['read_indices'] = {k: d.vector() for k in ('clusters', 'portals', 'weights')}
            n = d.scalar('I')
            if n != len(answer['cluster_path']) or n != len(answer['incoming_portals']) or n * 20 > len(raw) - d.offset:
                raise ValueError('cluster node count/size mismatch')
            answer['node_words'] = [p | (i << 16) for p, i in zip(answer['cluster_path'], answer['incoming_portals'])]
            answer['nodes'] = []
            for p, incoming in zip(answer['cluster_path'], answer['incoming_portals']):
                g, f, depth = d.values('<ddI')
                answer['nodes'].append(dict(cluster=p, incoming=incoming, g=g, f=f, depth=depth))
        results.append(answer)
    d.done()
    return dict(schema=1, algorithm='native-shape-polygon-fifo-double-worker-prepared' if lane == 1 else 'cluster-owned-globalmin-fifo-double',
                batch_id=batch, actual_threads=threads, host_wall_ms=ms, graph_generation=generation,
                published_tsc=published_tsc, published_aux=published_aux, results=results)


class Service:
    READY_TIMEOUT = 10

    def __init__(self, exe, graph, threads, graph_generation, clock):
        self.clock, self.graph_generation, self.threads = clock, graph_generation, threads
        self.inputs, self.outputs, self.errors = queue.Queue(maxsize=32), queue.SimpleQueue(), queue.SimpleQueue()
        self.ready, self.ready_value = threading.Event(), None
        self.closed, self.finishing, self.acknowledged = False, False, False
        self.sent = self.completed = self.dropped = 0
        self.request_bytes = self.response_bytes = self.write_calls = 0
        self.decode_ns = self.encode_ns = 0
        self._pending, self._lock = {}, threading.Lock()
        self.process = self.reader = self.writer = self.stderr_thread = None
        self.stderr_tail = bytearray()
        self.lane = 1 if Path(exe).name.lower().startswith('local') else 2 if Path(exe).name.lower().startswith('cluster') else None
        if self.lane is None:
            raise ValueError('binary worker executable must be local_worker.exe or cluster_worker.exe')
        try:
            self.process = subprocess.Popen([str(exe), '--serve-binary', str(graph), str(threads)], stdin=subprocess.PIPE,
                                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=65536,
                                            creationflags=subprocess.CREATE_NO_WINDOW)
            self.reader = threading.Thread(target=self._read, daemon=True)
            self.writer = threading.Thread(target=self._write, daemon=True)
            self.stderr_thread = threading.Thread(target=self._stderr, daemon=True)
            self.reader.start(); self.writer.start(); self.stderr_thread.start()
            if not self.ready.wait(self.READY_TIMEOUT):
                raise RuntimeError('binary worker did not become READY')
            self.check()
            if self.ready_value is None:
                raise RuntimeError('binary worker closed before READY')
        except BaseException:
            self.abort()
            raise

    def _stderr(self):
        while True:
            raw = self.process.stderr.read1(4096)
            if not raw:
                return
            self.stderr_tail.extend(raw)
            if len(self.stderr_tail) > 65536:
                del self.stderr_tail[:-65536]

    def _exact(self, count):
        raw = self.process.stdout.read(count)
        if len(raw) != count:
            raise EOFError('binary worker closed mid-frame or before BYE acknowledgement')
        return raw

    def _read(self):
        try:
            while True:
                size = struct.unpack('<I', self._exact(4))[0]
                if not 4 <= size <= MAX_FRAME:
                    raise ValueError('binary response frame size')
                raw = self._exact(size)
                received = self.clock.sample()
                self.response_bytes += size + 4
                if self.ready_value is None:
                    if len(raw) != 20:
                        raise ValueError('binary READY frame length')
                    tag, lane, threads, generation = struct.unpack('<4sIIQ', raw)
                    if (tag, lane, threads, generation) != (b'RDY1', self.lane, self.threads, self.graph_generation):
                        raise ValueError('binary worker READY mismatch')
                    self.ready_value = dict(ready=True, schema=1, transport='binary-material-v4', lane=LANES[lane],
                                            actual_threads=threads, graph_generation=generation)
                    self.ready.set()
                elif raw[:4] == b'BYE1':
                    if len(raw) != 12 or struct.unpack_from('<Q', raw, 4)[0] != self.completed or self._pending or not self.finishing:
                        raise ValueError('binary BYE acknowledgement mismatch')
                    if self.process.stdout.read(1):
                        raise ValueError('worker emitted bytes after BYE')
                    self.acknowledged = True
                    return
                else:
                    start = time.perf_counter_ns()
                    with self._lock:
                        result = decode_result(raw, self._pending, self.lane, self.threads, self.graph_generation)
                        del self._pending[result['batch_id']]
                        self.completed += 1
                    self.decode_ns += time.perf_counter_ns() - start
                    self.outputs.put(dict(result=result, received=received))
        except BaseException as exc:
            self.errors.put(f'{type(exc).__name__}: {exc}')
        finally:
            self.ready.set()

    def _write(self):
        try:
            while True:
                item = self.inputs.get()
                if item is None:
                    break
                # Coalesce already queued frames without delaying a first job.
                blocks, size, stop = [item], len(item), False
                while size < 1048576:
                    try:
                        extra = self.inputs.get_nowait()
                    except queue.Empty:
                        break
                    if extra is None:
                        stop = True
                        break
                    blocks.append(extra); size += len(extra)
                raw = b''.join(blocks)
                self.process.stdin.write(raw); self.process.stdin.flush()
                self.write_calls += 1
                self.request_bytes += len(raw)
                if stop:
                    break
            raw = struct.pack('<I', 4) + b'QUIT'
            self.process.stdin.write(raw); self.process.stdin.flush()
            self.request_bytes += len(raw)
            self.write_calls += 1
        except BaseException as exc:
            self.errors.put(f'{type(exc).__name__}: {exc}')

    def check(self):
        if not self.errors.empty():
            raise RuntimeError(self.errors.get())

    def submit(self, batch_id, jobs):
        self.check()
        if self.closed or self.finishing:
            raise RuntimeError('binary service no longer accepts requests')
        start = time.perf_counter_ns()
        copies = [echo(j, self.lane) for j in jobs]
        payload = encode(batch_id, self.graph_generation, copies, self.lane)
        self.encode_ns += time.perf_counter_ns() - start
        with self._lock:
            if batch_id in self._pending:
                raise ValueError('duplicate in-flight batch identity')
            if len(self._pending) >= 64:
                self.dropped += len(jobs)
                return False
            self._pending[batch_id] = copies
            try:
                self.inputs.put_nowait(payload)
            except queue.Full:
                del self._pending[batch_id]
                self.dropped += len(jobs)
                return False
            self.sent += 1
        return True

    def drain(self):
        self.check()
        out = []
        while True:
            try:
                out.append(self.outputs.get_nowait())
            except queue.Empty:
                return out

    def metrics(self):
        return dict(transport='binary-material-v4', lane=LANES[self.lane], sent_batches=self.sent, completed_batches=self.completed,
                    dropped_jobs=self.dropped, request_bytes=self.request_bytes, response_bytes=self.response_bytes,
                    write_calls=self.write_calls, encode_ns=self.encode_ns, decode_ns=self.decode_ns,
                    pending_batches=len(self._pending), quit_acknowledged=self.acknowledged)

    def abort(self):
        self.closed = True
        if self.process is not None:
            if self.process.poll() is None:
                self.process.terminate()
            self.process.wait(timeout=3)
        try:
            self.inputs.put_nowait(None)
        except queue.Full:
            pass
        for thread in (self.reader, self.writer, self.stderr_thread):
            if thread is not None:
                thread.join(timeout=2)
        if self.process is not None:
            for pipe in (self.process.stdin, self.process.stdout, self.process.stderr):
                if pipe is not None:
                    try:
                        pipe.close()
                    except OSError:
                        pass

    def finish(self):
        if self.closed:
            return
        self.finishing = True
        try:
            self.inputs.put(None, timeout=5)
            self.writer.join(timeout=10)
            if self.writer.is_alive():
                raise RuntimeError('binary worker writer did not finish')
            self.process.wait(timeout=15)
            self.reader.join(timeout=5); self.stderr_thread.join(timeout=5)
            if self.process.returncode:
                raise RuntimeError(self.stderr_tail.decode('utf-8', 'replace') or f'worker exit {self.process.returncode}')
            self.check()
            if self.reader.is_alive() or not self.acknowledged or self.sent != self.completed or self._pending:
                raise RuntimeError('binary worker did not acknowledge all submitted batches and QUIT')
            self.closed = True
        except BaseException:
            self.abort()
            raise
        finally:
            if self.closed:
                for pipe in (self.process.stdin, self.process.stdout, self.process.stderr):
                    if pipe is not None:
                        try:
                            pipe.close()
                        except OSError:
                            pass
