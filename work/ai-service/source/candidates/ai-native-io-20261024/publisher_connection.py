"""PWB2 exact sparse packets and ordered, nontransactional small batches."""
import ctypes
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading
import time

HERE = Path(__file__).resolve().parent
MAX_BATCH = 16


class BatchTransportError(RuntimeError):
    """Validated replies are retained; operations at unknown_from may have run."""
    def __init__(self, message, responses, unknown_from):
        super().__init__(message)
        self.responses = tuple(responses)
        self.unknown_from = unknown_from


class BatchOperationError(RuntimeError):
    """Every operation has a reply, including earlier/later successes and proofs."""
    def __init__(self, responses, failed_indexes):
        super().__init__('publisher rejected batch operations: '+str(failed_indexes))
        self.responses = tuple(responses)
        self.failed_indexes = tuple(failed_indexes)
        self.unknown_from = None


class Codec:
    def __init__(self):
        self.dll = ctypes.CDLL(str(HERE/'packet_codec.dll'))
        for name in ('pwb2_encode', 'pwb2_decode'):
            function = getattr(self.dll, name)
            function.argtypes = (ctypes.c_char_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32)
            function.restype = ctypes.c_uint32

    def encode(self, packet):
        if not isinstance(packet, bytes) or len(packet) != 0x10000:
            raise ValueError('publisher input must be exact immutable 64KiB bytes')
        output = ctypes.create_string_buffer(0x10010)
        count = self.dll.pwb2_encode(packet, len(packet), output, len(output))
        if not 16 <= count <= 0x10010:
            raise ValueError('PWB2 native encode failed')
        return output.raw[:count]

    def decode(self, encoded):
        output = ctypes.create_string_buffer(0x10000)
        count = self.dll.pwb2_decode(encoded, len(encoded), output, len(output))
        if count != 0x10000:
            raise ValueError('PWB2 native decode rejected malformed input')
        return output.raw


def read_exact(stream, count):
    parts = bytearray()
    while len(parts) < count:
        part = stream.read(count-len(parts))
        if not part:
            raise EOFError('publisher truncated binary response')
        parts.extend(part)
    return bytes(parts)


class Connection:
    def __init__(self, allocation, out, *, exe, variant):
        self.responses = queue.Queue()
        self.closed = self.broken = False
        self.process = self.thread = self.stderr = None
        self.out = Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.next_batch = 1
        self.codec = Codec()
        self.metrics = dict(protocol='PWB2', calls=0, batches=0, batch_operations_saved=0,
                            max_batch=0, sent_bytes=0, received_bytes=0,
                            packet_original_bytes=0, packet_wire_bytes=0,
                            proof_original_bytes=0, proof_wire_bytes=0,
                            packet_encode_ns=0, rejected_operations=0,
                            remote_read_calls=0, remote_read_requested_bytes=0,
                            remote_write_calls=0, remote_write_requested_bytes=0)
        try:
            self.stderr = (self.out/'publisher.stderr.txt').open('w', encoding='utf-8')
            self.process = subprocess.Popen([str(exe), '--publisher-batch', str(allocation['pid']),
                str(allocation['creation_ticks']), str(allocation['allocation_base'])], stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=self.stderr, creationflags=subprocess.CREATE_NO_WINDOW)
            self.thread = threading.Thread(target=self._read, daemon=True)
            self.thread.start()
            ready = self._receive()
            expected = dict(ready=True, protocol='PWB2', variant=variant, slots=8, max_batch=MAX_BATCH)
            if ready != expected:
                raise ValueError('binary publisher READY mismatch: '+str(ready))
        except BaseException:
            self.abort_transport()
            raise

    def _read(self):
        try:
            while True:
                metadata_size, proof_size = struct.unpack('<2I', read_exact(self.process.stdout, 8))
                if not 1 <= metadata_size <= 16384 or proof_size > 0x10010:
                    raise ValueError('publisher response frame bounds')
                response = json.loads(read_exact(self.process.stdout, metadata_size))
                proof = read_exact(self.process.stdout, proof_size)
                self.metrics['received_bytes'] += 8+metadata_size+proof_size
                if proof:
                    response['proof'] = self.codec.decode(proof)
                    self.metrics['proof_original_bytes'] += 0x10000
                    self.metrics['proof_wire_bytes'] += proof_size
                self.responses.put(response)
        except BaseException as exc:
            self.responses.put(exc)

    def _receive(self):
        try:
            result = self.responses.get(timeout=5)
        except queue.Empty:
            self.broken = True
            raise TimeoutError('publisher response timeout; allocation remains pinned')
        if isinstance(result, BaseException):
            self.broken = True
            raise RuntimeError(str(result))
        if not isinstance(result, dict):
            self.broken = True
            raise ValueError('publisher response is not an object')
        return result

    @staticmethod
    def _stopped(response, item):
        return (item['op'] == 1 and item.get('allow_stop_rejection', False)
            and response.get('state_changed') is False and response.get('state_before') == 0
            and response.get('state_after') == 0
            and response.get('error') == 'publishing is disabled/stopping or publisher lifetime is not pinned')

    def call_many(self, operations, *, raise_on_error=True):
        """Return replies in order. Items: op, slot=0, cookie=0, packet=b'',
        allow_stop_rejection=False. BatchOperationError.responses contains ALL
        replies/proofs; BatchTransportError.responses contains validated earlier
        replies and unknown_from is the first uncertain index. Never replay an
        uncertain item. DONE (op3) must be alone. Not thread-safe or atomic.
        """
        if self.closed or self.broken:
            raise RuntimeError('publisher pipe closed or response identity uncertain')
        items = [dict(item) for item in operations]
        if not 1 <= len(items) <= MAX_BATCH:
            raise ValueError('publisher batch must have 1..16 operations')
        batch = self.next_batch
        body = bytearray(struct.pack('<4s3I', b'PWB2', batch, len(items), 0))
        packet_stats = []
        for index, item in enumerate(items):
            if set(item)-{'op', 'slot', 'cookie', 'packet', 'allow_stop_rejection'}:
                raise ValueError('unknown publisher operation fields')
            item.setdefault('slot', 0); item.setdefault('cookie', 0)
            op, slot, cookie = item.get('op'), item['slot'], item['cookie']
            if op not in (1, 2, 3, 4) or any(type(x) is not int or not 0 <= x <= 0xFFFFFFFF for x in (slot, cookie)):
                raise ValueError('invalid publisher op/slot/cookie')
            if (op in (3, 4) and (slot or cookie)) or (op == 3 and len(items) != 1):
                raise ValueError('DONE must be alone; DONE/STOP require zero slot/cookie')
            packet = item.get('packet', b'')
            if op == 1:
                start = time.perf_counter_ns(); encoded = self.codec.encode(packet)
                packet_stats.append((len(packet), len(encoded), time.perf_counter_ns()-start))
            else:
                if packet:
                    raise ValueError('packet supplied for non-publish opcode')
                encoded = b''
            body.extend(struct.pack('<5I', index, op, slot, cookie, len(encoded)))
            body.extend(encoded)
        frame = struct.pack('<I', len(body))+body
        results = []
        try:
            if self.process.stdin.write(frame) != len(frame):
                raise OSError('short publisher batch write')
            self.process.stdin.flush()
            self.next_batch += 1
            self.metrics['sent_bytes'] += len(frame)
            self.metrics['calls'] += len(items); self.metrics['batches'] += 1
            self.metrics['batch_operations_saved'] += len(items)-1
            self.metrics['max_batch'] = max(self.metrics['max_batch'], len(items))
            for original, wire, ns in packet_stats:
                self.metrics['packet_original_bytes'] += original
                self.metrics['packet_wire_bytes'] += wire
                self.metrics['packet_encode_ns'] += ns
            for index, item in enumerate(items):
                response = self._receive()
                identity = (response.get('protocol'), response.get('batch_id'), response.get('index'),
                            response.get('count'), response.get('op'), response.get('slot'), response.get('cookie'))
                if identity != ('PWB2', batch, index, len(items), item['op'], item['slot'], item['cookie']):
                    raise ValueError('publisher response batch/operation identity mismatch')
                if response.get('ok') is not True and response.get('ok') is not False:
                    raise ValueError('publisher response lacks operation outcome')
                if item['op'] == 2 and response['ok'] and len(response.get('proof', b'')) != 0x10000:
                    raise ValueError('publisher missing exact recycled proof')
                if item['op'] != 2 and response.get('proof'):
                    raise ValueError('publisher proof attached to wrong operation')
                io = response.get('remote_io')
                names = ('read_calls','read_requested_bytes','write_calls','write_requested_bytes')
                if not isinstance(io, dict) or set(io) != set(names) or any(type(io[k]) is not int or io[k] < 0 for k in names):
                    raise ValueError('publisher remote I/O telemetry absent or invalid')
                for name in names:
                    self.metrics['remote_'+name] += io[name]
                results.append(response)
        except BaseException as exc:
            self.broken = True
            raise BatchTransportError(str(exc), results, len(results)) from exc
        failed = [i for i, (item, response) in enumerate(zip(items, results))
                  if not response['ok'] and not self._stopped(response, item)]
        self.metrics['rejected_operations'] += len(failed)
        if failed and raise_on_error:
            raise BatchOperationError(results, failed)
        return results

    def call(self, op, slot=0, cookie=0, packet=b'', allow_stop_rejection=False):
        return self.call_many([dict(op=op, slot=slot, cookie=cookie, packet=packet,
                                   allow_stop_rejection=allow_stop_rejection)])[0]

    def _save(self):
        (self.out/'PUBLISHER_TRANSPORT.json').write_text(json.dumps(self.metrics, indent=2), encoding='utf-8')

    def finish(self):
        response = self.call(3)
        self.process.stdin.close()
        self.process.wait(timeout=5)
        self.thread.join(timeout=2)
        self.stderr.close()
        self.closed = True
        self._save()
        if self.process.returncode or self.thread.is_alive():
            raise RuntimeError('publisher binary service did not exit cleanly')
        return response

    def abort_transport(self):
        self.broken = True
        if self.process is not None:
            if self.process.poll() is None:
                self.process.terminate()
            self.process.wait(timeout=3)
            if self.process.stdin is not None:
                try:
                    self.process.stdin.close()
                except OSError:
                    pass
        if self.thread is not None:
            self.thread.join(timeout=2)
        if self.stderr is not None:
            self.stderr.close()
        self.closed = True
        self._save()
