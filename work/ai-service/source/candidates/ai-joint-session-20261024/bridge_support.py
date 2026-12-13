"""Static V022 bridge identity and shared mailbox adapters; no EXE hash."""
import hashlib
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time

HERE = Path(__file__).resolve().parent
BRIDGE = HERE.parent/'ai-aidll-bridge-20261024'
SHARED = HERE.parent/'ai-shared-mailbox-20261024'


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def manifest():
    return json.loads((BRIDGE/'output/ABI.json').read_text(encoding='utf-8'))


def expected_window(rva):
    for entry in manifest()['dispatch_entries']:
        if entry['rva'] == rva:
            return bytes.fromhex(entry['patched_hex'])
    raise ValueError('unknown static bridge window: '+hex(rva))


def check_windows(reader, base, sites):
    return all(reader.read(base+s['rva'], len(s['original'])) == expected_window(s['rva'])
               for s in sites.values())


def attach(metadata, reader, shared):
    if metadata.get('status') != 'ready' or not reader.alive():
        raise ValueError('process or required module unavailable')
    if reader.process_started_utc != metadata['process_started_utc']:
        raise ValueError('PID creation identity mismatch')
    abi = manifest()
    data = Path(metadata['aidll_path']).read_bytes()
    digest = hashlib.sha256(data).hexdigest().upper()
    if digest != abi['image_sha256'].upper():
        raise ValueError('load the new AIDLL bridge candidate before this test')
    exe = shared.Image(Path(metadata['exe_path']).read_bytes(), metadata['exe_base'])
    ai = shared.Image(data, metadata['aidll_base'])
    if exe.size != metadata['exe_size'] or ai.size != metadata['aidll_size'] or ai.size != abi['image_size']:
        raise ValueError('PE32 module extent mismatch')
    windows = [(metadata['aidll_base']+s['rva'], bytes.fromhex(s['patched_hex']))
               for s in abi['dispatch_entries']]
    for address, expected in windows:
        if ai.window(address-metadata['aidll_base'], len(expected)) != expected:
            raise ValueError('on-disk bridge window mismatch')
    shared.recheck(reader, windows)
    result = {k:metadata[k] for k in ('pid','process_started_utc','exe_path','exe_base','aidll_path','aidll_base')}
    result.update(profile_id='V022-native-bridge-v1', aidll_sha256=digest,
                  exe_image_size=exe.size, scope='Static AIDLL bridge; EXE checked by PE32/module extent only.')
    return result, windows


def shared_reader(backing, allocation_path):
    module = load('bridge_shared_reader', SHARED/'shared_mapping.py')
    return module.SharedProcessReader(backing, allocation_path=allocation_path)


def prepare_local(native, payload, metadata, reader, seconds, out, save):
    """Observe the same permanent dispatch with offload disabled; no old hooks."""
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    pid, ticks, base = metadata['pid'], reader.creation_ticks, metadata['aidll_base']
    allocation = native.invoke('--allocate', pid, ticks, payload.SIZE, base)
    child = None
    try:
        save(out/'ALLOCATED.json', allocation)
        save(out/'CLOCK.json', native.helper.probe_clock())
        save(out/'EXPECTATION.json', dict(identity=dict(aidll_base=base),
            scope='Observe through permanent bridge with no prepared-map offload.'))
        binary = out/'payload.bin'
        binary.write_bytes(payload.build(allocation['allocation_base'], base))
        command = [str(native.NATIVE), *map(str, ('--capture', pid, ticks, base,
            allocation['allocation_base'], payload.ENTRY_RVA, payload.EXIT_RVA_ARGUMENT,
            payload.ENTRY_ORIGINAL.hex(), payload.EXIT_HEX_ARGUMENT, binary, out, seconds))]
        child = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        acknowledged = False
        with shared_reader(reader, out/'ALLOCATED.json') as view:
            start = time.monotonic()
            while child.poll() is None:
                header = view.read(allocation['allocation_base'], 0x54)
                if (header is not None and header[:8] == b'BF2HSP01' and struct.unpack_from('<I', header, 0x50)[0]
                        and not acknowledged):
                    native.invoke('--publisher-done', pid, ticks, allocation['allocation_base'])
                    acknowledged = True
                if time.monotonic()-start > seconds+35:
                    raise TimeoutError('bridge preparation owner did not retire')
                time.sleep(.005)
        stdout, stderr = child.communicate(timeout=2)
        (out/'native.stdout.txt').write_text(stdout, encoding='utf-8')
        (out/'native.stderr.txt').write_text(stderr, encoding='utf-8')
        cap = json.loads((out/'CAPTURE.json').read_text())
        if child.returncode or not cap.get('restored') or not cap.get('freed'):
            raise RuntimeError('bridge preparation cleanup failed: '+str(out))
        matched = check_windows(reader, base, payload.SITES)
        save(out/'RESTORE_READBACK.json', dict(original_windows_match=matched,
            meaning='Permanent bridge windows remain installed, lane dispatch is inactive.'))
        if not matched:
            raise ValueError('bridge preparation windows changed')
        native.analyze(out)
        return out
    finally:
        if child is None:
            native.invoke('--free', pid, ticks, allocation['allocation_base'])
        elif child.poll() is None:
            # This phase has no worker/publications. Request retirement and
            # acknowledge its observer-only PIN; never replace the first error.
            try:
                native.invoke('--request-stop', pid, ticks, allocation['allocation_base'])
                native.invoke('--publisher-done', pid, ticks, allocation['allocation_base'])
            except (RuntimeError, OSError) as cleanup:
                save(out/'PREPARATION_CLEANUP_ERROR.json', dict(error=str(cleanup)))
