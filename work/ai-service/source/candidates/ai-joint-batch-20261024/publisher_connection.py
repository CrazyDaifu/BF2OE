"""Framed native publisher pipe; exact 64KiB proof, no hex on the wire."""
import json
from pathlib import Path
import queue
import struct
import subprocess
import threading


def read_exact(stream, count):
    parts = bytearray()
    while len(parts) < count:
        part = stream.read(count-len(parts))
        if not part:
            raise EOFError('publisher truncated binary response')
        parts.extend(part)
    return bytes(parts)


def decode_proof(encoded):
    if not encoded:
        return b''
    if len(encoded) < 16:
        raise ValueError('publisher proof header truncated')
    magic, size, mode, ranges = struct.unpack_from('<4s3I', encoded)
    if magic != b'PWB1' or size != 0x10000 or mode not in (0, 1):
        raise ValueError('publisher proof header mismatch')
    if mode == 0:
        if ranges or len(encoded) != size+16:
            raise ValueError('publisher raw proof size mismatch')
        return encoded[16:]
    if ranges > size//4:
        raise ValueError('publisher sparse range count')
    raw = bytearray(size)
    cursor, previous = 16, 0
    for _ in range(ranges):
        if cursor+8 > len(encoded):
            raise ValueError('publisher sparse range header truncated')
        offset, length = struct.unpack_from('<2I', encoded, cursor)
        cursor += 8
        if not length or (offset | length) & 3 or offset < previous or offset+length > size or cursor+length > len(encoded):
            raise ValueError('publisher sparse range bounds/order')
        raw[offset:offset+length] = encoded[cursor:cursor+length]
        cursor += length
        previous = offset+length
    if cursor != len(encoded):
        raise ValueError('publisher sparse proof trailing bytes')
    return bytes(raw)


class Connection:
    def __init__(self, allocation, out, *, exe, variant):
        self.responses = queue.Queue()
        self.closed = self.broken = False
        self.process = self.thread = self.stderr = None
        self.out = Path(out)
        self.metrics = dict(protocol='PWB1', calls=0, sent_bytes=0, received_bytes=0,
                            packet_original_bytes=0, packet_wire_bytes=0,
                            proof_original_bytes=0, proof_wire_bytes=0)
        try:
            self.stderr = (self.out/'publisher.stderr.txt').open('w', encoding='utf-8')
            self.process = subprocess.Popen([str(exe), '--publisher-binary', str(allocation['pid']),
                str(allocation['creation_ticks']), str(allocation['allocation_base'])], stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=self.stderr, creationflags=subprocess.CREATE_NO_WINDOW)
            self.thread = threading.Thread(target=self._read, daemon=True)
            self.thread.start()
            ready = self._receive()
            if ready != dict(ready=True, variant=variant, slots=8):
                raise ValueError('binary publisher READY mismatch: '+str(ready))
        except BaseException:
            self.abort_transport()
            raise

    def _read(self):
        try:
            while True:
                header = read_exact(self.process.stdout, 8)
                metadata_size, proof_size = struct.unpack('<2I', header)
                if not 1 <= metadata_size <= 16384 or proof_size > 0x10010:
                    raise ValueError('publisher response frame bounds')
                response = json.loads(read_exact(self.process.stdout, metadata_size))
                proof = read_exact(self.process.stdout, proof_size)
                self.metrics['received_bytes'] += 8+metadata_size+proof_size
                if proof:
                    response['proof'] = decode_proof(proof)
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
            raise TimeoutError('publisher binary response timeout; allocation remains pinned')
        if isinstance(result, BaseException):
            self.broken = True
            raise RuntimeError(str(result))
        if not isinstance(result, dict):
            self.broken = True
            raise ValueError('publisher response is not an object')
        return result

    def call(self, op, slot=0, cookie=0, packet=b'', allow_stop_rejection=False):
        if self.closed or self.broken:
            raise RuntimeError('publisher pipe closed or response identity uncertain')
        if op == 1:
            if len(packet) != 0x10000:
                raise ValueError('publisher input packet size')
            original = len(packet)
            packet = packet.rstrip(b'\0')
            self.metrics['packet_original_bytes'] += original
            self.metrics['packet_wire_bytes'] += len(packet)
        elif packet:
            raise ValueError('packet supplied for non-publish opcode')
        body = struct.pack('<3I', op, slot, cookie)+packet
        try:
            self.process.stdin.write(struct.pack('<I', len(body))+body)
            self.process.stdin.flush()
            self.metrics['sent_bytes'] += 4+len(body)
            self.metrics['calls'] += 1
            response = self._receive()
        except BaseException:
            self.broken = True
            raise
        if (response.get('op'), response.get('slot'), response.get('cookie')) != (op, slot, cookie):
            self.broken = True
            raise ValueError('publisher binary operation identity mismatch')
        if not response.get('ok'):
            stopped = (op == 1 and allow_stop_rejection and response.get('state_changed') is False
                and response.get('state_before') == 0 and response.get('state_after') == 0
                and response.get('error') == 'publishing is disabled/stopping or publisher lifetime is not pinned')
            if not stopped:
                raise RuntimeError('publisher rejected operation: '+str(response))
        if op == 2 and response.get('ok') and len(response.get('proof', b'')) != 0x10000:
            self.broken = True
            raise ValueError('publisher missing exact proof')
        return response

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
