"""DLL-only dependency gate; patched BF2 hosts need no hash allowlist."""
import hashlib
from pathlib import Path
import payload
AIDLL = 'E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81'


def attach(metadata, reader, shared):
    if metadata.get('status') != 'ready' or not reader.alive():
        raise ValueError('process or required module unavailable')
    if reader.process_started_utc != metadata['process_started_utc']:
        raise ValueError('PID creation identity mismatch')
    exe_data=Path(metadata['exe_path']).read_bytes()
    ai_data=Path(metadata['aidll_path']).read_bytes()
    ai_sha=hashlib.sha256(ai_data).hexdigest().upper()
    if ai_sha != AIDLL:
        raise ValueError(f'unsupported lifecycle AIDLL identity: {ai_sha}')
    exe=shared.Image(exe_data,metadata['exe_base'])
    ai=shared.Image(ai_data,metadata['aidll_base'])
    if exe.size != metadata['exe_size']:
        raise ValueError('EXE PE/module extent mismatch')
    if (ai.preferred_base,ai.size,metadata['aidll_size']) != (0x10000000,0x18E000,0x18E000):
        raise ValueError('AIDLL PE/module extent mismatch')
    # This observer never reads EXE objects, calls its getter or installs EXE hooks.
    # EXE has no hash check or hash recording. Check PE32/i386 and mapped extent.
    windows=[(metadata['aidll_base']+site['rva'],site['original']) for site in payload.SITES.values()]
    for site in payload.SITES.values():
        if ai.window(site['rva'],len(site['original'])) != site['original']:
            raise ValueError('on-disk AIDLL hook signature mismatch')
    shared.recheck(reader,windows)
    identity={k:metadata[k] for k in ('pid','process_started_utc','exe_path','exe_base','aidll_path','aidll_base')}
    identity.update(profile_id='BF2-PE32+V022-E896',aidll_sha256=ai_sha,
        exe_image_size=exe.size,
        scope='AIDLL-only hook and field dependencies. EXE changes accepted by PE32/module checks, not an EXE ABI or gameplay acceptance.')
    return identity,windows
