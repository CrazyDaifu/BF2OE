"""Authenticated synchronous ACP2 commands to the main-image AIL2 coordinator.

There are no remote threads, mutable RPM admission records, or per-job calls.
The target creates the command pipe; the original watcher owns this client.
A lane claim precedes PREPARE and protects all its synchronous cold RPCs and
native owners until concrete owner/worker/dispatch retirement evidence exists.
"""
from __future__ import annotations
import ctypes as C
from ctypes import wintypes as W
from dataclasses import dataclass
import json
import os
from pathlib import Path
import struct
import threading
import time

MAGIC = 0x32504341
ABI = 2
BYTES = 128
WORDS = struct.Struct('<32I')
SNAPSHOT, CLAIM_LANE, RETIRE_LANE, RELEASE, STOP, ACQUIRE_LEASE, CANCEL_UNSTARTED, BEGIN_PREFLIGHT, END_PREFLIGHT = range(1, 10)
DONE, RESTORED, FREED, WORKERS_EXITED, BYE_MATCHED, PENDING_EMPTY, DISPATCH_INACTIVE = (1, 2, 4, 8, 16, 32, 64)
ALL_PROOFS = 127
LANES = {'local': 0, 'cluster': 1}


def u32(value, name):
    if type(value) is not int or not 0 <= value <= 0xffffffff:
        raise ValueError('invalid ' + name)
    return value


def pair(value, name):
    if type(value) is not int or not 0 < value <= 0xffffffffffffffff:
        raise ValueError('invalid ' + name)
    return value & 0xffffffff, value >> 32


def wire_id(value, name):
    if not isinstance(value, dict) or set(value) != {'low', 'high'}:
        raise ValueError('invalid ' + name)
    lo, hi = u32(value['low'], name), u32(value['high'], name)
    if not lo and not hi: raise ValueError('zero ' + name)
    return lo, hi


@dataclass(frozen=True)
class Snapshot:
    words: tuple

    @classmethod
    def decode(cls, values):
        values = tuple(values)
        if len(values) != 24 or values[:4] != (0x324c4941, 2, 96, 2):
            raise ValueError('invalid completed AIL2 snapshot')
        if values[7] > 8 or values[19] > 2:
            raise ValueError('invalid AIL2 state')
        return cls(values)

    @property
    def phase(self): return self.words[7]
    @property
    def session(self): return self.words[8:12]
    @property
    def lease(self): return self.words[12:14]
    @property
    def stop(self): return self.words[22:24]
    @property
    def stopping(self): return self.words[14] != 0


class WindowsPipe:
    """Retain exact target process; authenticate server PID on each connection."""
    def __init__(self, name, pid, creation_ticks):
        if os.name != 'nt': raise OSError('ACP2 requires Windows')
        if not name.startswith('\\\\.\\pipe\\BF2OE_AI_') or len(name) > 240:
            raise ValueError('invalid ACP2 pipe path')
        self.name, self.pid, self.creation_ticks = name, u32(pid, 'pid'), creation_ticks
        pair(creation_ticks, 'target creation')
        self.k = C.WinDLL('kernel32', use_last_error=True)
        signatures = {
            'CreateFileW': ([W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE], W.HANDLE),
            'CloseHandle': ([W.HANDLE], W.BOOL),
            'WaitNamedPipeW': ([W.LPCWSTR, W.DWORD], W.BOOL),
            'ReadFile': ([W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p], W.BOOL),
            'WriteFile': ([W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p], W.BOOL),
            'GetNamedPipeServerProcessId': ([W.HANDLE, C.POINTER(W.ULONG)], W.BOOL),
            'OpenProcess': ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
            'GetProcessTimes': ([W.HANDLE] + [C.POINTER(W.FILETIME)] * 4, W.BOOL),
            'GetProcessId': ([W.HANDLE], W.DWORD),
            'WaitForSingleObject': ([W.HANDLE, W.DWORD], W.DWORD),
        }
        for name_, (args, result) in signatures.items():
            fn = getattr(self.k, name_); fn.argtypes, fn.restype = args, result
        self.target = self._ok(self.k.OpenProcess(0x1000 | 0x100000, False, self.pid))
        try:
            self._check_target()
        except BaseException:
            self.k.CloseHandle(self.target); self.target = None; raise

    @staticmethod
    def _ok(result):
        if not result: raise C.WinError(C.get_last_error())
        return result

    def _creation(self, handle):
        times = [W.FILETIME() for _ in range(4)]
        self._ok(self.k.GetProcessTimes(handle, *[C.byref(t) for t in times]))
        return times[0].dwLowDateTime | times[0].dwHighDateTime << 32

    def _check_target(self):
        if (not self.target or self.k.GetProcessId(self.target) != self.pid or
                self._creation(self.target) != self.creation_ticks or
                self.k.WaitForSingleObject(self.target, 0) != 0x102):
            raise RuntimeError('target exited or exact process identity lost')

    def target_exited(self):
        """Prove the retained process object for this exact PID/creation has signaled."""
        if not self.target or self.k.GetProcessId(self.target) != self.pid or self._creation(self.target) != self.creation_ticks:
            raise RuntimeError('retained target process identity changed')
        result=self.k.WaitForSingleObject(self.target,0)
        if result==0:return True
        if result==0x102:return False
        if result==0xFFFFFFFF:raise C.WinError(C.get_last_error())
        raise RuntimeError('unexpected retained target wait result')

    def owner_identity(self, process):
        # Popen holds the same Windows process object; opening while it is still
        # alive pins its FILETIME. Native independently opens/rechecks that pair.
        if process.poll() is not None: raise RuntimeError('lane exited before claim')
        h = self._ok(self.k.OpenProcess(0x1000 | 0x100000, False, process.pid))
        try:
            if self.k.GetProcessId(h) != process.pid or self.k.WaitForSingleObject(h, 0) != 0x102:
                raise RuntimeError('lane identity lost before claim')
            return process.pid, self._creation(h)
        finally: self._ok(self.k.CloseHandle(h))

    def transact(self, raw):
        if len(raw) != BYTES: raise ValueError('ACP2 request size')
        self._check_target()
        # A single-instance server may still be flushing/disconnecting the
        # preceding reply. Retry only before ANY bytes of this request are sent.
        # A timeout limits connection establishment; never overrides retirement.
        deadline = time.monotonic() + 2.0
        while True:
            handle = self.k.CreateFileW(self.name, 0xc0000000, 0, None, 3, 0, None)
            if handle not in (None, C.c_void_p(-1).value): break
            error = C.get_last_error()
            if error not in (2, 231) or time.monotonic() >= deadline:
                raise C.WinError(error)
            self._check_target()
            if not self.k.WaitNamedPipeW(self.name, 100):
                wait_error = C.get_last_error()
                if wait_error not in (2, 121, 231): raise C.WinError(wait_error)
                if wait_error == 2: time.sleep(0.01)
        try:
            server = W.ULONG()
            self._ok(self.k.GetNamedPipeServerProcessId(handle, C.byref(server)))
            if server.value != self.pid: raise RuntimeError('ACP2 server is not the pinned target')
            self._check_target()
            buf = C.create_string_buffer(raw); count = W.DWORD()
            self._ok(self.k.WriteFile(handle, buf, BYTES, C.byref(count), None))
            if count.value != BYTES: raise RuntimeError('short ACP2 write; outcome uncertain')
            result = C.create_string_buffer(BYTES); count = W.DWORD()
            self._ok(self.k.ReadFile(handle, result, BYTES, C.byref(count), None))
            if count.value != BYTES: raise RuntimeError('short ACP2 reply; outcome uncertain')
            return result.raw
        finally: self._ok(self.k.CloseHandle(handle))

    def close(self):
        if self.target:
            self._ok(self.k.CloseHandle(self.target)); self.target = None


class NativeRejected(RuntimeError):
    def __init__(self, operation, status, proof, snapshot):
        super().__init__(f'ACP2 operation {operation} rejected status={status} proof={proof}')
        self.operation, self.status, self.proof, self.snapshot = operation, status, proof, snapshot


class LifecycleClient:
    def __init__(self, pipe_name, pid, creation_ticks, *, transport=None):
        self.pid, self.creation_ticks = u32(pid, 'pid'), creation_ticks
        self.pipe_name = pipe_name
        self.creation_pair = pair(creation_ticks, 'target creation')
        self.transport = transport or WindowsPipe(pipe_name, pid, creation_ticks)
        self.lock = threading.Lock()
        self.request_id = 0
        self.session = self.lease = self.stop_token = None
        self.owners = {}
        self.retired = set()
        self.released = False
        self.release_event = threading.Event()
        self.acquire_confirmed = False
        self.last_operation = None
        self.last_status = None
        self.preflight_open = False
        self.acquire_attempted = False
        self.acquire_rejected_without_debt = False
        self.native_stop_observed = False
        self.target_exit_confirmed = False
        self.python_stop_request = None

    def _call(self, op, *, lane=0, owner=(0, 0), proofs=0):
        with self.lock:
            if self.request_id == 0xffffffff: raise RuntimeError('ACP2 request IDs exhausted')
            self.request_id += 1
            self.last_operation = op
            words = [0] * 32
            words[:5] = [MAGIC, ABI, BYTES, op, self.request_id]
            if self.session is not None: words[5:9] = self.session
            if self.lease is not None: words[9:11] = self.lease
            if self.stop_token is not None: words[11:13] = self.stop_token
            words[13], words[14] = lane, owner[0]
            if owner[1]: words[15:17] = pair(owner[1], 'owner creation')
            words[17:21] = [proofs, self.pid, *self.creation_pair]
            raw = self.transport.transact(WORDS.pack(*words))
            if type(raw) is not bytes or len(raw) != BYTES: raise RuntimeError('invalid ACP2 reply size')
            response = WORDS.unpack(raw)
            if response[:5] != tuple(words[:5]) or response[31]: raise RuntimeError('ACP2 reply identity mismatch')
            self.last_status = response[5]
            snapshot = Snapshot.decode(response[6:30])
            if response[5] not in ((0, 15) if op == RELEASE else (0,)):
                raise NativeRejected(op, response[5], response[30], snapshot)
            if response[30]: raise RuntimeError('ACP2 retirement proof rejected')
            if self.session is not None and snapshot.session != self.session:
                raise RuntimeError('ACP2 stale session reply')
            if self.lease is not None and snapshot.lease != self.lease:
                raise RuntimeError('ACP2 stale lease reply')
            return snapshot

    def diagnostics(self):
        # Projection of already completed replies/receipts only. No extra RPC,
        # RPM, worker probing or per-frame filesystem writes for monitoring.
        return dict(abi=2,pid=self.pid,creationTicks=self.creation_ticks,
            session=list(self.session) if self.session else None,
            lease=list(self.lease) if self.lease else None,
            stop=list(self.stop_token) if self.stop_token else None,
            leaseState='target-exited' if self.target_exit_confirmed else 'released' if self.released else 'acquired' if self.acquire_confirmed else 'unconfirmed',
            preflightOpen=self.preflight_open,claimedLanes=sorted(self.owners),
            retiredLanes=sorted(self.retired),releaseConfirmed=self.released,
            targetExitConfirmed=self.target_exit_confirmed,
            ownerProcesses={lane:dict(pid=p[0],creationTicks=p[1]) for lane,p in self.owners.items()},
            lastOperation=self.last_operation,lastStatus=self.last_status,
            nativeStopObserved=self.native_stop_observed,
            pythonStopRequest=dict(self.python_stop_request) if self.python_stop_request else None,
            stopProvenance=dict(nativeStopObserved=self.native_stop_observed,
                nativeStopReason=None,
                nativeStopReasonAvailable=False if self.native_stop_observed else None,
                pythonRequest=dict(self.python_stop_request) if self.python_stop_request else None))

    def begin_preflight(self):
        if self.preflight_open: raise RuntimeError('duplicate preflight reservation')
        self.preflight_open = True  # uncertain reply retains possible debt.
        try: self._call(BEGIN_PREFLIGHT)
        except NativeRejected:
            self.preflight_open = False
            raise

    def end_preflight(self):
        if self.preflight_open:
            self._call(END_PREFLIGHT)
            self.preflight_open = False

    def lane_environment(self, lane):
        if lane not in LANES or self.session is None or self.lease is None:
            raise RuntimeError('lane environment requires acquired native lease')
        env = dict(os.environ)
        env.update(BF2OE_AIL2_PIPE=self.pipe_name,
            BF2OE_AIL2_SESSION=','.join(str(v) for v in self.session),
            BF2OE_AIL2_LEASE=','.join(str(v) for v in self.lease),
            BF2OE_AIL2_LANE=str(LANES[lane]))
        return env

    def snapshot_bytes(self):
        """Completed lock-copied host observation, never a mutable RPM record."""
        return struct.pack('<24I', *self._call(SNAPSHOT).words)

    def _accept_released_snapshot(self, snapshot):
        if (self.owners or snapshot.session != self.session or snapshot.phase != 7 or
                snapshot.lease == (0,0) or snapshot.stop == (0,0) or snapshot.words[15] != 3 or
                any(snapshot.words[i] for i in (16,17,18,19)) or
                (self.lease is not None and self.lease != snapshot.lease)):
            return False
        self.lease=snapshot.lease;self.stop_token=snapshot.stop;self.released=True
        self.release_event.set()
        return True

    def from_ready_event(self, event):
        if self.session is not None: raise RuntimeError('client is already bound; create per session')
        if (event.get('schema') != 'BF2OE_AI_LIFECYCLE_PIPE_V2' or event.get('abi') != 2 or
                event.get('type') != 'map_ready' or event.get('pid') != self.pid or
                event.get('creation_ticks') != self.creation_ticks):
            raise ValueError('wrong MapReady event')
        self.session = wire_id(event.get('module_token'), 'module') + wire_id(event.get('session_nonce'), 'session')
        # MapReady is a readiness receipt, NOT an owning reference. Acquire
        # lazily and synchronously in the host owner gate before any lane starts.
        if 'lease_id' in event: wire_id(event['lease_id'], 'optional lease')
        self.acquire_attempted = True
        try:
            snapshot = self._call(ACQUIRE_LEASE)
        except NativeRejected as exc:
            # These rejected admissions happen before any reference operation.
            # A PlatformFailure/ModuleMismatch can instead carry owned debt.
            self.acquire_rejected_without_debt = exc.status in (1, 2, 3, 5, 0x103)
            if self._accept_released_snapshot(exc.snapshot):
                self.acquire_rejected_without_debt=False  # exact prior release, not a guessed reject.
            if not self.acquire_rejected_without_debt and exc.snapshot.session == self.session:
                if exc.snapshot.lease != (0, 0): self.lease = exc.snapshot.lease
            raise
        if snapshot.phase != 4 or snapshot.stopping or snapshot.lease == (0, 0):
            raise RuntimeError('MapReady closed or native ordinary lease acquisition failed')
        self.lease = snapshot.lease
        self.acquire_confirmed = True
        return self

    def leased_event(self, ready_event):
        if self.session is None or self.lease is None:
            raise RuntimeError('native lease has not been acquired')
        result = dict(ready_event)
        result['lease_id'] = dict(low=self.lease[0], high=self.lease[1])
        return result

    def finish_unstarted(self, *, source='LifecycleClient.finish_unstarted',
                          reason='admission ended before any owner lane was claimed'):
        """Cleanup only a failed admission that has never claimed a lane.

        Lost/short Acquire replies are reconciled through a fresh synchronized
        host snapshot; a changed session fails closed instead of guessing.
        """
        if self.owners: raise RuntimeError('claimed lanes need real retirement receipts')
        if self.released:return True
        if not self.acquire_attempted or self.acquire_rejected_without_debt: return False
        if self.lease is None:
            snapshot = self._call(SNAPSHOT)
            if self._accept_released_snapshot(snapshot):return True
            if snapshot.lease == (0, 0): return False
            self.lease = snapshot.lease
        self.request_stop(source=source, reason=reason)
        self.release()
        return True

    def claim_lane(self, lane, process):
        if lane not in LANES or lane in self.owners or self.stop_token is not None:
            raise RuntimeError('duplicate/invalid/stopping lane claim')
        if self.session is None: raise RuntimeError('MapReady handshake missing')
        owner = self.transport.owner_identity(process)
        self._call(CLAIM_LANE, lane=LANES[lane], owner=owner)
        self.owners[lane] = owner

    def request_stop(self, *, source='LifecycleClient.request_stop',
                     reason='no additional reason supplied'):
        if self.session is None: raise RuntimeError('MapReady handshake missing')
        source = str(source)[:160]
        reason = str(reason)[:2048]
        self.python_stop_request = dict(source=source,reason=reason,status='attempted',stopToken=None)
        snapshot = self._call(STOP)
        if not snapshot.stopping or snapshot.stop == (0, 0): raise RuntimeError('native STOP receipt missing')
        if self.stop_token is not None and snapshot.stop != self.stop_token:
            raise RuntimeError('STOP identity changed')
        self.stop_token = snapshot.stop
        self.python_stop_request = dict(source=source,reason=reason,status='acknowledged',
            stopToken=list(snapshot.stop))
        return snapshot

    def retire_lane(self, lane, receipt):
        if self.stop_token is None or lane not in self.owners or lane in self.retired:
            raise RuntimeError('lane retirement ordering invalid')
        if not isinstance(receipt, RetirementProof) or receipt.lane != lane or receipt.owner != self.owners[lane]:
            raise ValueError('retirement receipt owner mismatch')
        if (receipt.pid, receipt.creation_ticks) != (self.pid, self.creation_ticks) or receipt.flags not in (ALL_PROOFS, PREPARED_NO_WORKERS_PROOFS):
            raise ValueError('incomplete retirement evidence')
        if receipt.session != self.session or receipt.lease != self.lease:
            raise ValueError('retirement proof belongs to another incarnation/lease')
        if receipt.target_exited:
            confirm=getattr(self.transport,'target_exited',None)
            if confirm is None or not confirm():
                raise RuntimeError('target exit retirement lacks matching signaled process handle')
        else:
            self._call(RETIRE_LANE, lane=LANES[lane], owner=self.owners[lane], proofs=receipt.flags)
        self.retired.add(lane)

    def cancel_unstarted(self, lane, receipt):
        if self.stop_token is None or lane not in self.owners or lane in self.retired:
            raise RuntimeError('unstarted cancellation ordering invalid')
        if (not isinstance(receipt, NoTargetProof) or receipt.lane != lane or
                receipt.owner != self.owners[lane] or receipt.session != self.session or receipt.lease != self.lease or
                (receipt.pid, receipt.creation_ticks) != (self.pid, self.creation_ticks)):
            raise ValueError('unstarted proof identity mismatch')
        target_exited=getattr(self.transport,'target_exited',None)
        if target_exited is not None and target_exited():
            pass
        else:
            self._call(CANCEL_UNSTARTED, lane=LANES[lane], owner=self.owners[lane], proofs=128)
        self.retired.add(lane)

    def observe_native_stop(self, event):
        if (event.get('pid') != self.pid or event.get('creation_ticks') != self.creation_ticks or
                wire_id(event.get('module_token'),'module') + wire_id(event.get('session_nonce'),'session') != self.session or
                wire_id(event.get('lease_id'),'lease') != self.lease):
            raise ValueError('native event token mismatch')
        stop = wire_id(event.get('stop_id'),'stop')
        if self.stop_token is not None and self.stop_token != stop:
            raise ValueError('native stop identity changed')
        self.stop_token = stop
        self.native_stop_observed = True

    def observe_native_release(self, event):
        if event.get('type') != 'module_lease_released': raise ValueError('not a release event')
        self.observe_native_stop(event)
        if self.retired != set(self.owners): raise RuntimeError('native release precedes claimed lane proofs')
        self.released = True
        self.release_event.set()

    def release(self):
        if self.stop_token is None: raise RuntimeError('STOP must precede release')
        if self.retired != set(self.owners): raise RuntimeError('claimed lane retirement evidence missing')
        # Native knows which lanes were never claimed. Its STOP transition alone
        # may retire those; no Python receipt or synthetic process is invented.
        if self.released: return
        try:
            snapshot = self._call(RELEASE)
        except (OSError, RuntimeError):
            # No blind mutation replay. The authenticated event receiver may
            # deliver the exact release receipt even when this reply was lost.
            target_exited=getattr(self.transport,'target_exited',None)
            if target_exited is not None and target_exited():
                self.target_exit_confirmed=True;self.released=True;self.release_event.set();return
            if self.release_event.wait(2.0): return
            if target_exited is not None and target_exited():
                self.target_exit_confirmed=True;self.released=True;self.release_event.set();return
            raise
        if snapshot.phase != 7 or snapshot.words[18] or snapshot.words[19]:
            raise RuntimeError('native reference release not confirmed')
        self.released = True
        self.release_event.set()


@dataclass(frozen=True)
class RetirementProof:
    lane: str
    owner: tuple
    pid: int
    creation_ticks: int
    flags: int
    files: tuple
    session: tuple
    lease: tuple
    target_exited: bool = False


def _read_json(path):
    def pairs(items):
        out = {}
        for k, v in items:
            if k in out: raise ValueError('duplicate proof key: ' + k)
            out[k] = v
        return out
    value = json.loads(Path(path).read_text(encoding='utf-8-sig'), object_pairs_hook=pairs)
    if not isinstance(value, dict): raise ValueError('proof is not object: ' + str(path))
    return value


def verified_retirement(session_dir, lane, process, owner, pid, creation_ticks, session_token, lease_token):
    """Read actual owner-produced files ONLY after the lane process has exited.

    Every allocation, including serial preparation, needs a matching completed
    native cleanup. The parent-owned unique session directory is never reused.
    A timeout, killed process, empty/missing receipt or DONE alone grants nothing.
    """
    if lane not in LANES or process.pid != owner[0] or process.poll() != 0:
        raise RuntimeError('lane process not successfully joined')
    config = _read_json(Path(session_dir) / 'SESSION.json')
    identity = config.get('native_lifecycle')
    if (config.get('pid') != pid or config.get('creation_ticks') != creation_ticks or
            identity != {'session': list(session_token), 'lease': list(lease_token)}):
        raise RuntimeError('retirement files do not belong to the native session/lease')
    root = Path(session_dir) / lane
    done_path, workers_path = root / 'DONE.json', root / 'WORKER_EXIT.json'
    done, workers = _read_json(done_path), _read_json(workers_path)
    if done.get('passed') is not True or workers.get('errors'):
        raise RuntimeError('lane DONE/worker cleanup failed')
    codes, pids, transports = workers.get('exit_codes'), workers.get('pids'), workers.get('transport')
    if (not isinstance(codes, list) or not codes or not isinstance(pids, list) or
            not isinstance(transports, list) or len(codes) != len(pids) or len(codes) != len(transports) or
            any(type(code) is not int or code != 0 for code in codes) or
            any(type(p) is not int or p <= 0 for p in pids)):
        raise RuntimeError('worker exit identities incomplete')
    for t in transports:
        if (not isinstance(t, dict) or t.get('lane') != lane or t.get('quit_acknowledged') is not True or
                type(t.get('sent_batches')) is not int or t['sent_batches'] < 0 or
                type(t.get('completed_batches')) is not int or t['completed_batches'] != t['sent_batches'] or
                type(t.get('pending_batches')) is not int or t['pending_batches'] != 0 or
                ('outstanding_batches' in t and t['outstanding_batches'] != 0)):
            raise RuntimeError('worker BYE/count/pending proof incomplete')
    formal = root / ('capture' if lane == 'local' else 'formal') / 'CAPTURE.json'
    captures = {formal}
    for allocated in root.rglob('ALLOCATED.json'):
        allocation = _read_json(allocated)
        if allocation.get('pid') != pid or allocation.get('creation_ticks') != creation_ticks:
            raise RuntimeError('allocation belongs to a different target')
        capture = allocated.with_name('CAPTURE.json')
        recovery = allocated.with_name('RECOVERY_RESULT.json')
        if recovery.exists(): capture = recovery
        captures.add(capture)
    for path in captures:
        capture = _read_json(path)
        if (capture.get('pid') != pid or capture.get('creation_ticks') != creation_ticks or
                capture.get('restored') is not True or capture.get('freed') is not True or
                capture.get('static_dispatch_inactive') is not True or capture.get('mapping_unmapped') is not True or
                capture.get('cleanup_error') or capture.get('error')):
            raise RuntimeError('native owner retirement incomplete: ' + str(path))
    return RetirementProof(lane, tuple(owner), pid, creation_ticks, ALL_PROOFS,
                           tuple(str(p) for p in sorted(captures)) + (str(done_path), str(workers_path)),
                           tuple(session_token), tuple(lease_token))


@dataclass(frozen=True)
class NoTargetProof:
    lane: str
    owner: tuple
    pid: int
    creation_ticks: int
    session: tuple
    lease: tuple


def verified_unstarted(session_dir, lane, process, owner, pid, creation_ticks, session_token, lease_token):
    if lane not in LANES or process.pid != owner[0] or process.poll() != 0:
        raise RuntimeError('unstarted lane has not cleanly joined')
    root = Path(session_dir) / lane
    r = _read_json(root / 'PREPARE_NOT_ENTERED.json')
    if (r.get('schema') != 'BF2OE_AIL2_NO_TARGET_V1' or r.get('lane') != lane or
            r.get('target_access_started') is not False or r.get('workers_started') != 0 or
            r.get('stop_watcher_joined') is not True or r.get('pid') != pid or
            r.get('creation_ticks') != creation_ticks or r.get('owner_pid') != owner[0] or
            r.get('owner_creation_ticks') != owner[1] or r.get('session') != list(session_token) or
            r.get('lease') != list(lease_token) or list(root.rglob('ALLOCATED.json'))):
        raise RuntimeError('missing/conflicting actual no-target receipt')
    return NoTargetProof(lane, tuple(owner), pid, creation_ticks, tuple(session_token), tuple(lease_token))

# A lane that never launched an owned-computation worker reports an explicit
# stage fact, not fake process-exit/BYE receipts. All native helper attempts must
# still be individually restored and unmapped before this mask is usable.
WORKERS_NEVER_STARTED = 256
PREPARED_NO_WORKERS_PROOFS = DONE | RESTORED | FREED | PENDING_EMPTY | DISPATCH_INACTIVE | WORKERS_NEVER_STARTED


def _atomic_json(path, value):
    path = Path(path); temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, sort_keys=True), encoding='utf-8')
    os.replace(temporary, path)


def _unallocated_stop(receipt, pid, ticks, *, lane, owner, session_token, lease_token):
    """Native result for this returned allocate command, before CREATE_MAPPING."""
    stop = receipt.get('stop_request')
    if (lane not in LANES or owner is None or session_token is None or lease_token is None or
            receipt.get('scope') != 'NATIVE_AIDLL_ALLOCATION_CANCELLED' or
            receipt.get('schemaVersion') != 1 or receipt.get('state') != 'stopped_before_create' or
            receipt.get('pid') != pid or receipt.get('creation_ticks') != ticks or
            type(receipt.get('module_base')) is not int or not 0 < receipt['module_base'] <= 0xffffffff or
            receipt.get('variant') != (26 if lane == 'local' else 30) or
            receipt.get('lane') != LANES[lane]+1 or receipt.get('owner_pid') != owner[0] or
            receipt.get('owner_creation_ticks') != owner[1] or
            receipt.get('session') != list(session_token) or receipt.get('lease') != list(lease_token) or
            receipt.get('allocation_base') != 0 or receipt.get('phase') != 5 or
            receipt.get('stopping') is not True or receipt.get('create_mapping_invoked') is not False or
            receipt.get('reservation_write_attempted') is not False or
            receipt.get('allocation_created') is not False or
            receipt.get('static_dispatch_inactive') is not True or
            receipt.get('future_allocation_blocked') is not True or
            not isinstance(stop, list) or len(stop) != 2 or
            any(type(w) is not int or not 0 <= w <= 0xffffffff for w in stop) or not any(stop)):
        raise RuntimeError('native unallocated STOP proof mismatch')


def _native_cleanup(root, attempts, pid, creation_ticks, *, target_exited=False,
                    lane=None, owner=None, session_token=None, lease_token=None):
    """Every recorded synchronous helper attempt needs concrete cleanup."""
    if type(target_exited) is not bool:raise ValueError('target exit proof must be boolean')
    allocations = set(root.rglob('ALLOCATED.json'))
    covered = set()
    files = []
    for item in attempts:
        if not isinstance(item, dict) or set(item) != {'folder', 'returned'} or item['returned'] is not True:
            raise RuntimeError('native helper call has not returned')
        relative = Path(item['folder'])
        if relative.is_absolute() or '..' in relative.parts: raise ValueError('helper folder escaped lane')
        folder = root / relative
        allocated = folder / 'ALLOCATED.json'
        if allocated in covered: raise ValueError('duplicate native helper allocation')
        capture_path = folder / 'CAPTURE.json'
        recovery_path = folder / 'RECOVERY_RESULT.json'
        allocation = _read_json(allocated) if allocated.exists() else None
        if allocation is None:
            if not target_exited:
                cancelled = folder/'UNALLOCATED_STOP.json'
                if not cancelled.exists():raise FileNotFoundError(allocated)
                if (capture_path.exists() or recovery_path.exists() or
                        (folder/'UNINSTALLED_RESERVATION_RELEASED.json').exists()):
                    raise RuntimeError('unallocated STOP proof conflicts with resource receipt')
                _unallocated_stop(_read_json(cancelled),pid,creation_ticks,lane=lane,owner=owner,
                    session_token=session_token,lease_token=lease_token)
                files.append(str(cancelled))
                continue
        elif allocation.get('pid') != pid or allocation.get('creation_ticks') != creation_ticks:
            raise RuntimeError('native attempt target mismatch')
        elif (folder/'UNALLOCATED_STOP.json').exists():
            raise RuntimeError('unallocated STOP proof conflicts with allocation')
        if not capture_path.exists() and not recovery_path.exists():
            if target_exited:
                if allocation is not None:covered.add(allocated)
                if allocation is not None:files.append(str(allocated))
                continue
            released = folder/'UNINSTALLED_RESERVATION_RELEASED.json'
            c = _read_json(released)
            preparation = _read_json(folder/'PREPARATION_CLEANUP.json')
            if (c.get('pid') != pid or c.get('creation_ticks') != creation_ticks
                    or c.get('allocation_base') != allocation.get('allocation_base')
                    or preparation.get('pid') != pid or preparation.get('creation_ticks') != creation_ticks
                    or preparation.get('allocation_base') != allocation.get('allocation_base')
                    or preparation.get('child_returned') is not True
                    or preparation.get('cleanup_confirmed') is not True
                    or any(c.get(k) is not True for k in ('freed','static_dispatch_inactive','mapping_unmapped'))
                    or preparation.get('free_receipt') != {k:v for k,v in c.items() if k not in ('pid','creation_ticks','allocation_base')}):
                raise RuntimeError('uninstalled reservation cleanup proof mismatch: '+str(folder))
            covered.add(allocated);files += [str(allocated),str(released),str(folder/'PREPARATION_CLEANUP.json')]
            continue
        path = recovery_path if recovery_path.exists() else capture_path
        c = _read_json(path)
        if (c.get('pid') != pid or c.get('creation_ticks') != creation_ticks or
                (allocation is not None and c.get('allocation_base') is not None and
                 c.get('allocation_base') != allocation.get('allocation_base'))):
            raise RuntimeError('native helper receipt belongs to a different allocation: ' + str(path))
        exited=(c.get('target_exited_confirmed') is True and
                c.get('cleanup_status')=='process_exited' and
                c.get('stop_reason')=='target_exited' and
                c.get('installation_state')=='target_exited')
        retired=(all(c.get(k) is True for k in
                    ('restored','freed','static_dispatch_inactive','mapping_unmapped')) and
                 not c.get('cleanup_error'))
        if not (target_exited or exited or retired):
            raise RuntimeError('native helper retains resources: ' + str(folder))
        if recovery_path.exists() and capture_path.exists():
            initial=_read_json(capture_path)
            if (initial.get('pid')!=pid or initial.get('creation_ticks')!=creation_ticks or
                    (allocation is not None and initial.get('allocation_base') is not None and
                     initial.get('allocation_base')!=allocation.get('allocation_base'))):
                raise RuntimeError('initial capture receipt differs from recovery allocation: '+str(capture_path))
            files.append(str(capture_path))
        # CAPTURE.error records execution/cancellation failure, not retained
        # resources. Exact cleanup flags, or an exact owner-confirmed process exit,
        # decide whether this lane still has target-side executable references.
        if allocation is not None:covered.add(allocated)
        files += ([str(allocated)] if allocation is not None else []) + [str(path)]
    if covered != allocations: raise RuntimeError('untracked native preparation/formal allocation')
    exit_receipt=Path(root)/'TARGET_EXITED.json'
    if target_exited and exit_receipt.exists():files.append(str(exit_receipt))
    return files


def _native_target_exit_confirmed(root, attempts, pid, creation_ticks):
    for item in attempts:
        folder=Path(root)/item['folder']
        path=folder/'RECOVERY_RESULT.json' if (folder/'RECOVERY_RESULT.json').exists() else folder/'CAPTURE.json'
        if not path.exists():continue
        c=_read_json(path)
        if (c.get('pid')==pid and c.get('creation_ticks')==creation_ticks and
                c.get('target_exited_confirmed') is True and c.get('cleanup_status')=='process_exited' and
                c.get('stop_reason')=='target_exited' and c.get('installation_state')=='target_exited'):
            return True
    return False


def _worker_cleanup(workers, lane, launches):
    if type(launches) is not int or launches < 0: raise ValueError('worker launch count')
    pids, codes, transports = workers.get('pids'), workers.get('exit_codes'), workers.get('transport')
    if (workers.get('errors') != [] or not all(isinstance(x, list) for x in (pids, codes, transports)) or
            not len(pids) == len(codes) == len(transports) == launches):
        raise RuntimeError('worker construction/join receipts incomplete')
    if launches == 0:
        return PREPARED_NO_WORKERS_PROOFS
    if len(set(pids)) != len(pids) or any(type(p) is not int or p <= 0 for p in pids):
        raise RuntimeError('worker identities incomplete')
    for code, t in zip(codes, transports):
        if (type(code) is not int or code != 0 or not isinstance(t, dict) or t.get('lane') != lane or
                t.get('quit_acknowledged') is not True or type(t.get('sent_batches')) is not int or
                t['sent_batches'] < 0 or type(t.get('completed_batches')) is not int or
                t['completed_batches'] != t['sent_batches'] or type(t.get('pending_batches')) is not int or
                t['pending_batches'] != 0 or ('outstanding_batches' in t and t['outstanding_batches'] != 0)):
            raise RuntimeError('actual worker exit/BYE/pending proof missing')
    return ALL_PROOFS


class LaneRetirementJournal:
    """Producer in lane.py, scoped only to this existing serial helper pipeline.

    Register before each native prepare/formal helper invocation. The context
    records a normal return or an explicitly observed synchronous child exit,
    independent of its success status. Real CAPTURE/RECOVERY is still required;
    unknown partial allocation is never guessed clean.
    """
    def __init__(self, session_dir, lane, config, owner):
        self.root = Path(session_dir) / lane
        self.lane, self.config, self.owner = lane, config, dict(owner)
        self.attempts = []
        self.worker_launches = 0
        self.formal_started = False

    def native_call(self, folder, *, formal=False):
        journal = self
        class Call:
            def __enter__(self):
                relative = Path(folder).resolve().relative_to(journal.root.resolve())
                self.item = dict(folder=str(relative), returned=False)
                journal.attempts.append(self.item)
                journal.formal_started |= formal
                journal._save_attempts()
            def __exit__(self, kind, value, tb):
                # A normal return or explicit completed-child marker proves the synchronous
                # process returned; it does not prove success or cleanup. Unknown errors
                # (including launch/timeout failures) stay false. _native_cleanup still
                # requires matching allocation and target cleanup evidence.
                self.item['returned'] = (kind is None or (value is not None and
                    getattr(value, 'native_process_returned', False) is True))
                journal._save_attempts()
        return Call()

    def before_worker(self):
        self.worker_launches += 1
        self._save_attempts()

    def _save_attempts(self):
        _atomic_json(self.root/'NATIVE_ATTEMPTS.json', dict(attempts=self.attempts,
                     worker_launches=self.worker_launches, formal_started=self.formal_started))

    def finish(self, *, watcher_joined, cleanup_errors, target_exited=False):
        if not watcher_joined or cleanup_errors: raise RuntimeError('lane cleanup has outstanding callbacks/errors')
        if type(target_exited) is not bool:raise ValueError('target exit state must be boolean')
        c = self.config
        binding = c['native_lifecycle']
        _native_cleanup(self.root, self.attempts, c['pid'], c['creation_ticks'],target_exited=target_exited,
            lane=self.lane,owner=(self.owner['pid'],self.owner['creation_ticks']),
            session_token=binding['session'],lease_token=binding['lease'])
        workers = _read_json(self.root/'WORKER_EXIT.json')
        flags = _worker_cleanup(workers, self.lane, self.worker_launches)
        if target_exited:
            _atomic_json(self.root/'TARGET_EXITED.json',dict(schema='BF2OE_AIL2_TARGET_EXITED_V1',
                pid=c['pid'],creation_ticks=c['creation_ticks'],owner_pid=self.owner['pid'],
                owner_creation_ticks=self.owner['creation_ticks'],session=binding['session'],
                lease=binding['lease'],target_process_signaled=True,source='retained process handle',
                native_attempts=self.attempts,worker_launches=self.worker_launches))
        # This receipt is written only after the target reader context, every
        # synchronous helper, shared reader close and stop-watcher join ended.
        _atomic_json(self.root/'RETIREMENT.json', dict(schema='BF2OE_AIL2_LANE_RETIREMENT_V1',
            lane=self.lane, pid=c['pid'], creation_ticks=c['creation_ticks'],
            owner_pid=self.owner['pid'], owner_creation_ticks=self.owner['creation_ticks'],
            session=binding['session'], lease=binding['lease'], flags=flags,
            native_attempts=self.attempts, worker_launches=self.worker_launches,
            formal_started=self.formal_started, target_reads_returned=True,
            stop_watcher_joined=True, target_exited_confirmed=target_exited,
            worker_state='never-started' if not self.worker_launches else 'bye-joined'))
        return flags


def verified_phase_retirement(session_dir, lane, process, owner, pid, creation_ticks, session_token, lease_token,
                              *, target_exited=False):
    if lane not in LANES or process.pid != owner[0] or process.poll() is None:
        raise RuntimeError('lane has not joined; computation failure alone is not retirement')
    root = Path(session_dir) / lane
    r = _read_json(root/'RETIREMENT.json')
    if (r.get('schema') != 'BF2OE_AIL2_LANE_RETIREMENT_V1' or r.get('lane') != lane or
            r.get('pid') != pid or r.get('creation_ticks') != creation_ticks or
            r.get('owner_pid') != owner[0] or r.get('owner_creation_ticks') != owner[1] or
            r.get('session') != list(session_token) or r.get('lease') != list(lease_token) or
            r.get('target_reads_returned') is not True or r.get('stop_watcher_joined') is not True):
        raise RuntimeError('lane retirement token/stage identity mismatch')
    if type(target_exited) is not bool or (r.get('target_exited_confirmed') is True and not target_exited):
        raise RuntimeError('target exit state is not corroborated by the retained parent process handle')
    if r.get('target_exited_confirmed') is True:
        exited=_read_json(root/'TARGET_EXITED.json')
        if (exited.get('schema')!='BF2OE_AIL2_TARGET_EXITED_V1' or exited.get('pid')!=pid or
                exited.get('creation_ticks')!=creation_ticks or exited.get('owner_pid')!=owner[0] or
                exited.get('owner_creation_ticks')!=owner[1] or exited.get('session')!=list(session_token) or
                exited.get('lease')!=list(lease_token) or exited.get('target_process_signaled') is not True):
            raise RuntimeError('lane target exit receipt identity mismatch')
    attempts = r.get('native_attempts')
    if not isinstance(attempts, list): raise ValueError('native attempt proof absent')
    files = _native_cleanup(root, attempts, pid, creation_ticks,target_exited=target_exited,
        lane=lane,owner=owner,session_token=session_token,lease_token=lease_token)
    workers = _read_json(root/'WORKER_EXIT.json')
    flags = _worker_cleanup(workers, lane, r.get('worker_launches'))
    if (r.get('flags') != flags or r.get('target_exited_confirmed') is not target_exited or
            r.get('worker_state') != ('never-started' if flags == PREPARED_NO_WORKERS_PROOFS else 'bye-joined')):
        raise RuntimeError('worker stage contradicts the actual retirement proof')
    return RetirementProof(lane, tuple(owner), pid, creation_ticks, flags,
        tuple(files) + (str(root/'WORKER_EXIT.json'), str(root/'RETIREMENT.json')),
        tuple(session_token), tuple(lease_token), target_exited)


def synchronized_lifetime(config, *, admission, client=None):
    """Host-copy before image/config reads; no new lease or remote thread.

    Native owner executables separately use Snapshot(proof=1, owner identity)
    before their existing cold RPCs. This check is the Python read-side join.
    """
    own_client = client is None
    if own_client:
        client = LifecycleClient(config['native_command_pipe'], config['pid'], config['creation_ticks'])
        client.session = wire_id(config['native_module_token'], 'module') + wire_id(config['native_session_nonce'], 'session')
        client.lease = wire_id(config['native_lease_id'], 'lease')
    try:
        snapshot = client._call(SNAPSHOT)
        if snapshot.words[18] != snapshot.words[4] or not snapshot.words[18] or snapshot.words[19]:
            raise RuntimeError('completed native snapshot has no held ordinary module reference')
        execution_proof = snapshot.words[16] > 0 if client.preflight_open else all(snapshot.words[16:18])
        if admission and (snapshot.phase != 4 or snapshot.stopping or not execution_proof):
            raise RuntimeError('native lane execution admission is not open')
        if not admission and snapshot.phase not in (4, 5, 6):
            raise RuntimeError('native session has already released or changed')
        return snapshot
    finally:
        if own_client: client.transport.close()
