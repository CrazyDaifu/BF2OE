"""Two physical compute slots per lane, shared by immutable graph contexts.

The game ABI and each result's original graph/request identities stay unchanged.
Endpoints own no process or IO thread. All STOP/QUIT work belongs to the pool.
"""
import importlib.util
from pathlib import Path
import math
import queue
import struct
import threading
import time
from worker_lifetime import wrap_service

HERE = Path(__file__).resolve().parent


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


LOCAL = _load('_pool_local_contract', HERE.parent/'ai-worker-material-20261024/service.py')
CLUSTER = _load('_pool_cluster_contract', HERE.parent/'ai-worker-cluster-cut-20261024/service.py')
BaseService = LOCAL.legacy.Service


def write_registry(path, graphs):
    if not graphs or len(graphs) > 8 or len({g for g, _ in graphs}) != len(graphs):
        raise ValueError('owned graph registry count/identity')
    raw = bytearray(struct.pack('<8sI', b'AGRAPH01', len(graphs)))
    for generation, graph in graphs:
        name = str(Path(graph).resolve()).encode('utf-8')
        if type(generation) is not int or not 0 < generation <= 0xffffffffffffffff or not 0 < len(name) <= 32768 or b'\0' in name:
            raise ValueError('owned graph registry generation/path')
        raw += struct.pack('<QI', generation, len(name)) + name
    Path(path).write_bytes(raw)


class PhysicalService(BaseService):
    def __init__(self, pool, exe, registry, clock):
        self.pool = pool
        self._batch_graphs = {}
        super().__init__(exe, registry, 1, 0, clock)

    def _read(self):
        try:
            while True:
                size = struct.unpack('<I', self._exact(4))[0]
                if not 4 <= size <= LOCAL.legacy.MAX_FRAME:
                    raise ValueError('shared worker response frame size')
                raw = self._exact(size)
                received = self.clock.sample()
                self.response_bytes += size + 4
                if self.ready_value is None:
                    if len(raw) < 16:
                        raise ValueError('shared worker READY length')
                    tag, lane, threads, count = struct.unpack_from('<4sIII', raw)
                    generations = tuple(self.pool.contexts)
                    if ((tag, lane, threads, count) != (b'RDY2', self.lane, 1, len(generations)) or
                            len(raw) != 16 + 8*count or struct.unpack_from(f'<{count}Q', raw, 16) != generations):
                        raise ValueError('shared worker READY graph/thread identity')
                    self.ready_value = dict(ready=True, schema=2, transport='shared-graphs-v1',
                        actual_threads=1, graph_generations=list(generations), graph_generation=0)
                    self.ready.set()
                elif raw[:4] == b'BYE1':
                    if len(raw) != 12 or struct.unpack_from('<Q', raw, 4)[0] != self.completed or self._pending or not self.finishing:
                        raise ValueError('shared worker BYE acknowledgement')
                    if self.process.stdout.read(1):
                        raise ValueError('worker emitted bytes after BYE')
                    self.acknowledged = True
                    return
                else:
                    if len(raw) < 24:
                        raise ValueError('shared worker result header')
                    batch, generation = struct.unpack_from('<QQ', raw, 8)
                    start = time.perf_counter_ns()
                    with self._lock:
                        if self._batch_graphs.get(batch) != generation:
                            raise ValueError('shared worker result graph/batch binding')
                        context = self.pool.contexts[generation]
                        result = context.decode(raw, self._pending)
                        if context.contract is not None:
                            context.contract.validate_batches([dict(result=result)])
                        del self._pending[batch]
                        del self._batch_graphs[batch]
                        self.completed += 1
                    self.decode_ns += time.perf_counter_ns() - start
                    self.outputs.put(dict(result=result, received=received))
        except BaseException as exc:
            self.errors.put(f'{type(exc).__name__}: {exc}')
        finally:
            self.ready.set()

    def submit_frame(self, batch, generation, jobs, payload):
        self.check()
        if self.closed or self.finishing:
            raise RuntimeError('shared physical worker no longer accepts requests')
        with self._lock:
            if batch in self._pending:
                raise ValueError('duplicate shared worker batch')
            if len(self._pending) >= 64:
                return False
            self._pending[batch] = jobs
            self._batch_graphs[batch] = generation
            try:
                self.inputs.put_nowait(payload)
            except queue.Full:
                del self._pending[batch]
                del self._batch_graphs[batch]
                return False
            self.sent += 1
            return True

    def load(self):
        with self._lock:
            return len(self._pending)


ManagedPhysicalService = wrap_service(PhysicalService)


class Endpoint:
    def __init__(self, pool, generation, graph, lane, *, compact=False):
        self.pool, self.graph_generation, self.lane = pool, generation, lane
        self.compact = compact
        self.contract = LOCAL.GraphContract(graph, generation) if lane == 'local' else None
        if lane == 'cluster':
            with Path(graph).open('rb') as stream:
                header = stream.read(32)
            if len(header) != 32 or header[:8] != b'CASTAR01' or struct.unpack_from('<Q', header, 24)[0] != generation:
                raise ValueError('shared cluster owned graph identity')
            self.cluster_count = struct.unpack_from('<I', header, 8)[0]
            if not 1 <= self.cluster_count <= 65535:
                raise ValueError('shared cluster owned graph count')
        self.outputs = queue.SimpleQueue()
        self.sent = self.completed = self.dropped = 0
        self.ready_value = dict(ready=True, graph_generation=generation, actual_threads=0,
            compute_slots=2, shared_pool=True)

    def encode(self, batch, jobs):
        if self.lane == 'local':
            jobs = [LOCAL.legacy.echo(dict(j, material_overrides=self.contract._patches(j)), 1) for j in jobs]
            payload = LOCAL.legacy.encode(batch, self.graph_generation, jobs, 1)
        else:
            jobs, payload = CLUSTER.encode_batch(batch, self.graph_generation, jobs, self.cluster_count)
        return jobs, payload

    def decode(self, raw, pending):
        if self.lane == 'local':
            if self.compact:
                return LOCAL.legacy.decode_result(raw, pending, 1, 1, self.graph_generation, compact=True)
            return LOCAL.legacy.decode_result(raw, pending, 1, 1, self.graph_generation)
        return CLUSTER.decode_result(raw, pending, 1, self.graph_generation, self.cluster_count)

    def submit(self, batch, jobs, *, allow_split=False):
        return self.pool.submit(self, batch, jobs, allow_split=allow_split)

    def drain(self):
        self.pool.route()
        return self.drain_ready()

    def drain_ready(self):
        out = []
        while True:
            try:
                out.append(self.outputs.get_nowait())
            except queue.Empty:
                return out

    def finish(self):
        self.pool.finish()

    @property
    def closed(self):
        return self.pool.closed

    def metrics(self):
        return dict(transport='shared-graph-endpoint', graph_generation=self.graph_generation,
            sent_batches=self.sent, completed_batches=self.completed, dropped_jobs=self.dropped,
            actual_threads=0)


def local_split(jobs):
    """A scheduling hint only. Never change solver inputs or their order."""
    if not 2 <= len(jobs) <= 32:
        return 0
    weights = []
    for job in jobs:
        x, _, z, u, _, w = struct.unpack('<6f', struct.pack('<6I', *job['xyz_bits']))
        distance2 = (u-x)**2 + (w-z)**2
        if not math.isfinite(distance2):
            return 0
        weights.append(1 + min(int(distance2 / 1024), 64))
    # Only amortize the extra frame for two or more long XZ displacements.
    if sum(weight >= 5 for weight in weights) < 2:
        return 0
    total = sum(weights)
    best, prefix, cut = total, 0, 0
    for index, weight in enumerate(weights[:-1], 1):
        prefix += weight
        delta = abs(total - 2*prefix)
        if delta < best:
            best, cut = delta, index
    return cut


class SharedPool:
    def __init__(self, lane, exe, maps, clock, folder, before_worker=lambda: None,
                 *, owned_workers=None, compact=False):
        if lane not in ('local', 'cluster') or not 1 <= len(maps) <= (4 if lane == 'local' else 8):
            raise ValueError('shared pool lane/native graph capacity')
        # A product lane owns this list before construction begins.  Keeping
        # completed constructors there makes its normal finalizer authoritative
        # even if admission/another constructor fails before the pool returns.
        self.lane, self.workers, self.contexts = lane, ([] if owned_workers is None else owned_workers), {}
        self.closed = self.finishing = False
        self.inflight = {}
        self.split = {}
        self._dispatch_cursor = 0
        self._lock = threading.RLock()
        self.endpoints = {}
        graphs = []
        for key, value in maps.items():
            generation = value['generation']
            if generation in self.contexts:
                raise ValueError('duplicate shared graph generation')
            graph = value['graph'] if lane == 'local' else value['graph_file']
            endpoint = Endpoint(self, generation, graph, lane, compact=compact)
            self.contexts[generation] = endpoint
            self.endpoints[key] = endpoint
            graphs.append((generation, graph))
        registry = Path(folder)/'WORKER_GRAPHS.bin'
        write_registry(registry, graphs)
        try:
            for _ in range(2):
                before_worker()
                self.workers.append(ManagedPhysicalService(self, exe, registry, clock))
        except BaseException:
            if owned_workers is None:
                for worker in self.workers:
                    worker.finish()
            raise

    def submit(self, context, batch, jobs, *, allow_split=False):
        if self.closed or self.finishing:
            raise RuntimeError('shared pool no longer accepts requests')
        start = time.perf_counter_ns()
        with self._lock:
            if batch in self.inflight:
                raise ValueError('duplicate in-flight lane batch')
            # Only this owner submits. An empty inflight table means both
            # queues are empty, including replies not yet drained by route().
            cut = local_split(jobs) if allow_split and self.lane == 'local' and not self.inflight else 0
            if cut:
                parts = []
                for group in (jobs[:cut], jobs[cut:]):
                    copies, payload = context.encode(batch, group)
                    end = time.perf_counter_ns()
                    parts.append((copies, payload, end-start))
                    start = end
                # Preserve the original single JOB3 frame limit (24 byte header).
                if sum(len(payload)-4 for _, payload, _ in parts)-24 > LOCAL.legacy.MAX_FRAME:
                    raise ValueError('request frame too large')
                try:
                    for worker, (copies, payload, elapsed) in zip(self.workers, parts):
                        if not worker.submit_frame(batch, context.graph_generation, copies, payload):
                            raise RuntimeError('idle local worker refused split batch')
                        worker.encode_ns += elapsed
                except Exception:
                    # A partially sent batch must never be retried or published.
                    self.finishing = True
                    raise
                self.split[batch] = {}
                self.inflight[batch] = context.graph_generation
                context.sent += 1
                return True
            copies, payload = context.encode(batch, jobs)
            encoding_ns = time.perf_counter_ns() - start
            candidates = sorted(enumerate(self.workers),
                key=lambda item: (item[1].load(), (item[0]-self._dispatch_cursor) % len(self.workers)))
            for index, worker in candidates:
                if worker.submit_frame(batch, context.graph_generation, copies, payload):
                    worker.encode_ns += encoding_ns
                    self.inflight[batch] = context.graph_generation
                    self._dispatch_cursor = (index+1) % len(self.workers)
                    context.sent += 1
                    return True
            context.dropped += len(jobs)
            return False

    def route(self):
        with self._lock:
            for index, worker in enumerate(self.workers):
                for envelope in worker.drain():
                    result = envelope['result']
                    batch, generation = result['batch_id'], result['graph_generation']
                    if self.inflight.get(batch) != generation:
                        raise ValueError('shared pool reply graph/batch routing')
                    if batch in self.split:
                        # Each worker validated its own graph, count and ordered
                        # request identities. Deliver only the complete logical batch.
                        parts = self.split[batch]
                        if index in parts:
                            raise ValueError('duplicate local batch part')
                        parts[index] = envelope
                        if len(parts) != 2:
                            continue
                        del self.split[batch]
                        envelope = max(parts.values(), key=lambda e: e['received']['host_ns'])
                        first, second = parts[0]['result'], parts[1]['result']
                        merged = dict(envelope['result'], results=first['results'] + second['results'],
                                      host_wall_ms=max(first['host_wall_ms'], second['host_wall_ms']))
                        envelope = dict(envelope, result=merged)
                    del self.inflight[batch]
                    endpoint = self.contexts[generation]
                    endpoint.completed += 1
                    endpoint.outputs.put(envelope)

    def finish(self):
        if self.closed:
            return
        self.finishing = True
        errors = []
        for worker in self.workers:
            try:
                worker.finish()
            except BaseException as exc:
                errors.append(str(exc))
        self.closed = True
        if errors:
            raise RuntimeError('; '.join(errors))
        self.route()
        if self.inflight:
            raise RuntimeError('shared pool did not return all submitted batches')


def physical_services(services, *, owned=()):
    out, seen = [], set()
    for source in (services.values(), owned):
        for endpoint in source:
            for worker in getattr(getattr(endpoint, 'pool', None), 'workers', (endpoint,)):
                if id(worker) not in seen:
                    out.append(worker)
                    seen.add(id(worker))
    return out


def drain_services(services):
    """Poll each physical pool once, then deliver every logical queue.

    No observations survive this call. A reply arriving after its physical
    poll is collected on the next active controller iteration.
    """
    routed = set()
    for endpoint in services.values():
        pool = getattr(endpoint, 'pool', None)
        if pool is not None and id(pool) not in routed:
            pool.route()
            routed.add(id(pool))
    for key, endpoint in services.items():
        replies = endpoint.drain_ready() if getattr(endpoint, 'pool', None) is not None else endpoint.drain()
        for reply in replies:
            yield key, reply
