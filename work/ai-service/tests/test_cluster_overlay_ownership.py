"""Execute the selected cluster x86 ready/adopt/release code in its own fixture.

No BF2 access. The optional baseline source is only for reproducing the old
256-ticket overwrite before applying this regression test.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import sys
import types

ROOT = Path(__file__).resolve().parents[1]
HERE = ROOT/'source/candidates/ai-cluster-cut-20261024'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(out, baseline=None):
    out.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(HERE))
    payload = types.ModuleType('payload')
    payload.__file__ = str(HERE/'payload.py')
    source = baseline or HERE/'payload.py'
    exec(compile(source.read_text(encoding='utf-8'), payload.__file__, 'exec'), payload.__dict__)
    sys.modules['payload'] = payload
    fixture = load('cluster_overlay_native_fixture', HERE/'test_native.py')
    b, data, module = fixture.BASE, fixture.DATA, fixture.MODULE
    image = bytearray(payload.build(b, module))
    struct.pack_into('<5I', image, payload.HOLD_ACTIVE, 1, 1, fixture.TREE, fixture.GRAPH, 0)
    for offset, emit, args in ((0x9000, payload.generation, (b, module)),
                               (0x1A00, payload.release, (b, module))):
        code = payload.Code(offset)
        emit(code, *args)
        code.emit('c3')
        raw = code.finish(b)
        assert len(raw) <= 2048
        image[offset:offset+len(raw)] = raw
    (out/'payload.bin').write_bytes(image)
    (out/'data.bin').write_bytes(fixture.assets()[:0x10000])
    process = subprocess.Popen([str(HERE/'fixture_owner.exe'), str(out/'payload.bin'),
                                str(out/'data.bin')], stdin=subprocess.PIPE,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        creationflags=subprocess.CREATE_NO_WINDOW)
    reader = None
    cases = {}
    ready_requests = 0
    def command(value):
        process.stdin.write(value+'\n')
        process.stdin.flush()
        return response()
    def response():
        line = process.stdout.readline()
        if not line:
            raise RuntimeError(f'fixture exit {process.poll()}: '+process.stderr.read())
        return json.loads(line)
    def setword(address, value):
        command(f'SET {address} {value}')
    def word(address):
        return struct.unpack('<I', reader.read(address, 4))[0]
    def select(resource):
        setword(fixture.FRAME+4, resource)
        setword(fixture.FRAME+0x18, resource)
    def ready(resource, ticket):
        nonlocal ready_requests
        ready_requests += 1
        for offset, value in ((0, 1), (8, 0), (12, 0xFFFFFFFF), (0x10, 0),
                              (0x1C, 13), (0x20, fixture.MANAGER), (0x44, 0)):
            setword(resource+offset, value)
        select(resource)
        # The real outer logger initializes every event word before generation.
        setword(data+0xA00+116, 0)
        command(f'READY {ticket}')
        return word(data+0xA00+116)
    def overlay(ticket):
        return b+payload.OVERLAYS+((ticket >> 1) & (payload.OVERLAY_COUNT-1))*payload.OVERLAY_STRIDE
    def packet(resource, ticket):
        gen = reader.read(b+payload.GEN, payload.GEN_COUNT*payload.GEN_STRIDE)
        rows = [struct.unpack_from('<8I', gen, n*32) for n in range(payload.GEN_COUNT)]
        resource, tid, seq, owner, sp, gp, manager, held = next(row for row in rows if row[0] == resource)
        assert held == 1 and seq == ticket
        graph = struct.unpack('<12I', reader.read(fixture.GRAPH, 48))
        n, cp, pp, portals = graph[3], graph[2], graph[5], graph[4]
        raw = bytearray(payload.SLOT_STRIDE)
        values = dict(cookie=seq, resource=resource, tid=tid, ready_sequence=seq,
            owner=owner, manager=manager, graph=fixture.GRAPH, tree=fixture.TREE,
            selector=0, node_count=0, start=word(sp+20)&65535, goal=word(gp+20)&65535,
            tail=0, start_pointer=sp, goal_pointer=gp,
            input_revision=word(overlay(seq)+0x28), check_format=payload.CHECK_FORMAT,
            overlay_address=overlay(seq), overlay_pointer=cp, overlay_size=n,
            result_kind=2, terminal_status=3)
        checks = {fixture.GRAPH+off:graph[off//4] for off in (0,4,8,12,16,20,40,44)}
        for address, count in ((manager+8,6), (resource+8,2), (sp+20,1), (gp+20,1)):
            checks.update({address+4*i:word(address+4*i) for i in range(count)})
        check_bytes = fixture.encode(checks)
        values.update(check_count=len(checks), check_bytes=len(check_bytes))
        for key, value in values.items():
            fixture.put(raw, fixture.F[key], value)
        raw[256:256+len(check_bytes)] = check_bytes
        raw[fixture.layout.BITMAP] = 1
        struct.pack_into('<16I', raw, fixture.layout.DESC, fixture.layout.MAGIC,
            fixture.layout.VERSION, n, 1, 1, (n+7)//8, cp, pp, portals, 0, *([0]*6))
        return raw
    def adopt(raw, resource, expected, reason=0):
        select(resource)
        (out/'packet.bin').write_bytes(raw)
        command('PACKET '+str(out/'packet.bin'))
        result = command('ADOPT')
        proof = reader.read(b+payload.SLOTS, payload.SLOT_STRIDE)
        assert result['adopted'] == expected, result
        assert result['gp_errors'] == 0 and result['fp_same'] and result['fs_same'] and result['esp_same'], result
        assert fixture.word(proof, 84) == reason
        return proof
    def install_image(raw):
        (out/'current-image.bin').write_bytes(raw)
        command('IMAGE '+str(out/'current-image.bin'))
    def edit_generation(offset, value):
        raw = bytearray(reader.read(b, payload.SIZE))
        struct.pack_into('<I', raw, payload.GEN+offset, value)
        install_image(raw)
    def reset():
        install_image(image)
        (out/'current-data.bin').write_bytes(fixture.assets())
        command('LOAD '+str(out/'current-data.bin'))
    def pending(resource, expected):
        # Reuse only the private fixture's call wrapper for the unchanged real
        # pending helper, retaining all current GEN/overlay bytes across IMAGE.
        raw = bytearray(reader.read(b, payload.SIZE))
        code = payload.Code(payload.ADOPT_HELPER)
        payload.pending(code, b)
        code.emit('c3')
        helper = code.finish(b)
        raw[payload.ADOPT_HELPER:payload.ADOPT_HELPER+len(helper)] = helper
        install_image(raw)
        select(resource)
        assert command('ADOPT')['adopted'] == expected
        raw = bytearray(reader.read(b, payload.SIZE))
        raw[payload.ADOPT_HELPER:payload.GEN] = image[payload.ADOPT_HELPER:payload.GEN]
        install_image(raw)
    try:
        metadata = response()
        reader = fixture.Reader(metadata['pid'])
        first, next_resource = data, data+0x18000
        assert ready(first, 3) == 1
        old_packet = packet(first, 3)
        old_overlay = reader.read(overlay(3), payload.OVERLAY_HEADER+3)
        for index in range(1, 128):
            assert ready(data+0x10000+index*128, 3+index*2) == 1
        assert word(b+payload.HOLD_READY_COUNT) == 128
        assert ready(next_resource, 259) == 0, '129th ready overwrote a live overlay'
        assert reader.read(overlay(3), len(old_overlay)) == old_overlay
        assert word(b+payload.HOLD_READY_COUNT) == 128
        assert word(b+payload.HOLD_FAULT) == 0
        cases['129th_ready_backpressures_without_overwrite_or_fault'] = True
        pending(next_resource, 0)
        pending(first, 1)
        cases['new_request_runs_native_while_original_remains_pending'] = True
        proof = adopt(old_packet, first, 1)
        assert word(first) == 3 and fixture.word(proof, 72) == 1
        cases['original_result_adopts_after_ticket_wrap'] = True
        command('RELEASE 12')
        assert fixture.word(reader.read(b+payload.SLOTS, 256), 0) == 3
        assert ready(next_resource, 515) == 0
        assert reader.read(overlay(3), len(old_overlay)) == old_overlay
        cases['wrong_owner_release_keeps_slot_owned'] = True
        command('RELEASE 13')
        assert word(b+payload.GEN+8) == word(b+payload.GEN+28) == 0
        assert fixture.word(reader.read(b+payload.SLOTS, 256), 0) == 4
        setword(first, 1)
        adopt(old_packet, first, 0, 1)
        cases['released_old_result_remains_rejected'] = True
        assert ready(next_resource, 771) == 1
        assert word(overlay(771)) == 771
        assert word(b+payload.HOLD_READY_COUNT) == 129
        new_packet = packet(next_resource, 771)
        adopt(new_packet, next_resource, 1)
        assert word(next_resource) == 3
        cases['matched_release_allows_wrapped_slot_reuse'] = True
        reset()
        assert ready(first, 3) == 1
        stale_packet = packet(first, 3)
        assert ready(first, 259) == 1
        assert word(overlay(259)) == 259
        adopt(stale_packet, first, 0, 1)
        adopt(packet(first, 259), first, 1)
        cases['same_resource_new_ticket_replaces_only_old_generation'] = True
        reset()
        assert ready(first, 3) == 1
        edit_generation(28, 0)
        assert ready(next_resource, 259) == 1
        assert word(overlay(259)) == 259
        cases['nonheld_old_generation_does_not_block_slot_reuse'] = True
        reset()
        assert ready(first, 3) == 1
        edit_generation(8, 5)
        assert ready(next_resource, 259) == 1
        assert word(overlay(259)) == 259
        cases['old_commit_not_matching_live_generation_does_not_block'] = True
        reset()
        assert ready(first, 3) == 1
        raw = bytearray(reader.read(b, payload.SIZE))
        for index in range(1, payload.GEN_COUNT):
            struct.pack_into('<I', raw, payload.GEN+index*32, data+0x10000+index*128)
        install_image(raw)
        old_overlay = reader.read(overlay(3), payload.OVERLAY_HEADER+3)
        assert ready(data+0x60000, 259) == 0
        pending(data+0x60000, 0)
        assert reader.read(overlay(3), len(old_overlay)) == old_overlay
        assert word(b+payload.HOLD_FAULT) == 0
        cases['full_generation_table_keeps_new_request_native_and_old_overlay'] = True
        process.stdin.write('QUIT\n')
        process.stdin.flush()
        process.wait(timeout=5)
        assert process.returncode == 0
        cases['fixture_exits_with_pending_other_owners'] = True
        result = dict(passed=True, cases=cases, case_count=len(cases),
            ready_requests=ready_requests, scope='Own x86 fixture; selected generated code; no BF2 access or game-performance claim')
        (out/'RESULT.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
        return result
    finally:
        if reader:
            reader.close()
        if process.poll() is None:
            try:
                process.stdin.write('QUIT\n')
                process.stdin.flush()
                process.wait(timeout=5)
            except BaseException:
                process.terminate()
                process.wait(timeout=5)
        for stream in (process.stdin, process.stdout, process.stderr):
            stream.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    print(json.dumps(run(args.out, args.baseline), ensure_ascii=False))
