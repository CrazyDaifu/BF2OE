"""Local adapter ledger branches; protocol/native gates are separate receipts."""
from collections import deque
import json
from pathlib import Path
import struct
import time
from types import SimpleNamespace
import publisher

HERE = Path(__file__).resolve().parent
STOP_REJECTION = dict(ok=False, state_changed=False, state_before=0, state_after=0,
    error='publishing is disabled/stopping or publisher lifetime is not pinned')


class Uncertain(RuntimeError):
    def __init__(self, responses):
        super().__init__('fixture unknown suffix')
        self.responses = responses


class Replies:
    def __init__(self, responses, uncertain=False):
        self.responses, self.uncertain = responses, uncertain
    def call_many(self, ops, *, raise_on_error):
        assert not raise_on_error
        self.ops = ops
        if self.uncertain:
            raise Uncertain(self.responses)
        return self.responses


class Reader:
    def read(self, address, size):
        if size == 8:
            return struct.pack('<2I', 4, address // 0x10000 + 1)
        if size == 4:
            return struct.pack('<I', 1)
        h = bytearray(size)
        struct.pack_into('<I', h, 0x48, 1)
        struct.pack_into('<I', h, 0x4c, 1)
        return bytes(h)


def packet(plan, request, reader, base, slot):
    raw = bytearray(0x10000)
    struct.pack_into('<I', raw, 4, request['request_id'])
    return bytes(raw)


def journal_ids(path):
    raw = path.read_bytes()
    assert len(raw) % (publisher.RECORD.size + 0x10000) == 0
    return [publisher.RECORD.unpack_from(raw, at)[2]
            for at in range(0, len(raw), publisher.RECORD.size + 0x10000)]


def main():
    out = HERE / 'partial-results' / str(time.time_ns())
    out.mkdir(parents=True)
    original_plan, original_verify = publisher.plan_module, publisher.verify_proof
    publisher.plan_module = SimpleNamespace(build_plan=lambda *args: dict(node_count=2))
    publisher.verify_proof = lambda proof, plan, mailbox: dict(
        state=4, adopt_committed=1, consume_post_count=1, reject_reason=0)
    mailbox = SimpleNamespace(SLOT_COUNT=8, MAX_NODES=201, NODES=0xc000,
        slot_address=lambda base, slot: slot * 0x10000, pack_plan=packet)
    results = []
    def make(name):
        folder = out / name
        folder.mkdir()
        return publisher.Publisher(Reader(), dict(allocation_base=0), {(1, 2): object()},
            folder, None, None, mailbox)
    try:
        publish_cases = [
            ('reject_first', [STOP_REJECTION, dict(ok=True)], False, [2], [2]),
            ('reject_last', [dict(ok=True), STOP_REJECTION], False, [1], [1]),
            ('unknown_after_success', [dict(ok=True)], True, [1, 2], [1]),
            ('unknown_before_any', [], True, [1, 2], []),
            ('semantic_reject_first', [dict(ok=False, error='fixture identity'), dict(ok=True)],
                False, [1, 2], [2]),
        ]
        for name, responses, unknown, saved, accepted in publish_cases:
            obj = make(name)
            obj.connection = Replies(responses, unknown)
            requests = {rid: dict(request_id=rid, resource=rid + 100, tree=1, cost_object=2,
                map_generation=1, reply=dict(status='found', polygon_path=[0, 1])) for rid in (1, 2)}
            tracker = SimpleNamespace(replies=[dict(request_id=i) for i in (1, 2)],
                requests=requests, active={r['resource']: r for r in requests.values()})
            failed = False
            try:
                obj.offer(tracker)
            except (Uncertain, RuntimeError):
                failed = True
            assert failed == (unknown or name.startswith('semantic')), name
            assert [p['request_id'] for p in obj.publications] == accepted, name
            assert sorted(e['request_id'] for e in obj.slots.values()) == accepted, name
            assert journal_ids(obj.out / 'PACKETS.bin') == saved, name
            assert len(obj.connection.ops) == 2
            obj.packet_file.close(); obj.proof_file.close()
            results.append(dict(case=name, passed=True, journal=saved, accepted=accepted))
        for name, responses, unknown, accepted in [
            ('harvest_all', [dict(ok=True, proof=bytes(0x10000))] * 2, False, [1, 2]),
            ('harvest_unknown_suffix', [dict(ok=True, proof=bytes(0x10000))], True, [1]),
            ('harvest_reject_first', [dict(ok=False), dict(ok=True, proof=bytes(0x10000))], False, [2]),
        ]:
            obj = make(name); obj.connection = Replies(responses, unknown)
            obj.slots = {i: dict(cookie=i + 1, request_id=i + 1, plan={}) for i in (0, 1)}
            failed = False
            try:
                obj.harvest()
            except (Uncertain, RuntimeError):
                failed = True
            assert failed == (unknown or name.endswith('reject_first')), name
            assert [p['request_id'] for p in obj.proofs] == accepted, name
            assert journal_ids(obj.out / 'PROOFS.bin') == accepted, name
            assert sorted(e['request_id'] for e in obj.slots.values()) == sorted({1, 2} - set(accepted)), name
            obj.packet_file.close(); obj.proof_file.close()
            results.append(dict(case=name, passed=True, harvested=accepted))
        obj = make('harvest_contract_error_first')
        obj.connection = Replies([dict(ok=True, proof=bytes(0x10000))] * 2)
        obj.slots = {i: dict(cookie=i + 1, request_id=i + 1, plan={}) for i in (0, 1)}
        def rejected_proof(*args):
            raise ValueError('fixture consumer contract mismatch')
        publisher.verify_proof = rejected_proof
        try:
            obj.harvest()
        except ValueError:
            pass
        else:
            raise AssertionError('invalid proof accepted')
        assert journal_ids(obj.out / 'PROOFS.bin') == [1, 2]
        assert not obj.proofs and not obj.counters['harvested']
        assert len(obj.slots) == 2
        obj.packet_file.close(); obj.proof_file.close()
        results.append(dict(case='harvest_contract_error_first', passed=True, saved_raw=[1, 2], harvested=[]))
    finally:
        publisher.plan_module, publisher.verify_proof = original_plan, original_verify
    result = dict(passed=True, cases=results,
        scope='Controlled Python local-ledger branches using already-verified reply shapes. No IPC/native/game acceptance.')
    (out / 'RESULT.json').write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(json.dumps(dict(passed=True, cases=len(results), out=str(out))))


if __name__ == '__main__':
    main()
