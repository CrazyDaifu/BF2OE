"""Read-only product resolver. No injection, policy changes, or retirement authority.

The metadata digest is an independently pinned packaging trust input, NOT a hash
of BF2.exe. A caller-selected metadata file and its self-reported digest are not
trusted. WindowsAPI is real; injected APIs are only for portable simulations.
"""
from __future__ import annotations
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
import ntpath
import os
from pathlib import Path
import struct


def path_key(path):
    p = ntpath.normpath(path)
    if p.startswith('\\\\?\\'): p = p[4:]
    return ntpath.normcase(p)


class MODULEENTRY32W(C.Structure):
    _fields_ = [('dwSize', W.DWORD), ('th32ModuleID', W.DWORD),
                ('th32ProcessID', W.DWORD), ('GlblcntUsage', W.DWORD),
                ('ProccntUsage', W.DWORD), ('modBaseAddr', C.c_void_p),
                ('modBaseSize', W.DWORD), ('hModule', W.HMODULE),
                ('szModule', W.WCHAR * 256), ('szExePath', W.WCHAR * 260)]


class MEMORY_BASIC_INFORMATION(C.Structure):
    _fields_ = [('BaseAddress', C.c_void_p), ('AllocationBase', C.c_void_p),
                ('AllocationProtect', W.DWORD), ('RegionSize', C.c_size_t),
                ('State', W.DWORD), ('Protect', W.DWORD), ('Type', W.DWORD)]


class BY_HANDLE_FILE_INFORMATION(C.Structure):
    _fields_ = [('dwFileAttributes', W.DWORD), ('ftCreationTime', W.FILETIME),
                ('ftLastAccessTime', W.FILETIME), ('ftLastWriteTime', W.FILETIME),
                ('dwVolumeSerialNumber', W.DWORD), ('nFileSizeHigh', W.DWORD),
                ('nFileSizeLow', W.DWORD), ('nNumberOfLinks', W.DWORD),
                ('nFileIndexHigh', W.DWORD), ('nFileIndexLow', W.DWORD)]


class WindowsAPI:
    """Retained read-only Win32 process and deny-write/delete bridge file handles."""
    simulated = False

    def __init__(self):
        if os.name != 'nt': raise OSError('Windows required; no native API executed')
        self.k = C.WinDLL('kernel32', use_last_error=True)
        signatures = {
            'OpenProcess': ([W.DWORD, W.BOOL, W.DWORD], W.HANDLE),
            'CloseHandle': ([W.HANDLE], W.BOOL),
            'GetProcessId': ([W.HANDLE], W.DWORD),
            'GetProcessTimes': ([W.HANDLE]+[C.POINTER(W.FILETIME)]*4, W.BOOL),
            'WaitForSingleObject': ([W.HANDLE, W.DWORD], W.DWORD),
            'IsWow64Process': ([W.HANDLE, C.POINTER(W.BOOL)], W.BOOL),
            'GetProcessDEPPolicy': ([W.HANDLE, C.POINTER(W.DWORD), C.POINTER(W.BOOL)], W.BOOL),
            'QueryFullProcessImageNameW': ([W.HANDLE, W.DWORD, W.LPWSTR, C.POINTER(W.DWORD)], W.BOOL),
            'CreateToolhelp32Snapshot': ([W.DWORD, W.DWORD], W.HANDLE),
            'Module32FirstW': ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
            'Module32NextW': ([W.HANDLE, C.POINTER(MODULEENTRY32W)], W.BOOL),
            'VirtualQueryEx': ([W.HANDLE, C.c_void_p, C.POINTER(MEMORY_BASIC_INFORMATION), C.c_size_t], C.c_size_t),
            'ReadProcessMemory': ([W.HANDLE, C.c_void_p, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)], W.BOOL),
            'CreateFileW': ([W.LPCWSTR, W.DWORD, W.DWORD, C.c_void_p, W.DWORD, W.DWORD, W.HANDLE], W.HANDLE),
            'ReadFile': ([W.HANDLE, C.c_void_p, W.DWORD, C.POINTER(W.DWORD), C.c_void_p], W.BOOL),
            'GetFileInformationByHandle': ([W.HANDLE, C.POINTER(BY_HANDLE_FILE_INFORMATION)], W.BOOL),
            'GetFinalPathNameByHandleW': ([W.HANDLE,W.LPWSTR,W.DWORD,W.DWORD],W.DWORD),
        }
        for name, (args, result) in signatures.items():
            fn = getattr(self.k, name) # Missing DEP API fails closed.
            fn.argtypes, fn.restype = args, result

    def _ok(self, result):
        if not result: raise C.WinError(C.get_last_error())
        return result

    def open(self, pid):
        return self._ok(self.k.OpenProcess(0x100410, False, pid))

    def close(self, handle):
        self._ok(self.k.CloseHandle(handle))

    def identity(self, handle):
        t = [W.FILETIME() for _ in range(4)]
        self._ok(self.k.GetProcessTimes(handle, *[C.byref(x) for x in t]))
        pid = self._ok(self.k.GetProcessId(handle))
        return pid, t[0].dwLowDateTime | t[0].dwHighDateTime << 32, self.k.WaitForSingleObject(handle, 0) == 0x102

    def policy(self, handle):
        wow, flags, permanent = W.BOOL(), W.DWORD(), W.BOOL()
        self._ok(self.k.IsWow64Process(handle, C.byref(wow)))
        self._ok(self.k.GetProcessDEPPolicy(handle, C.byref(flags), C.byref(permanent)))
        return bool(wow.value), flags.value

    def image_path(self, handle):
        buf, n = C.create_unicode_buffer(32768), W.DWORD(32768)
        self._ok(self.k.QueryFullProcessImageNameW(handle, 0, buf, C.byref(n)))
        return buf.value

    def modules(self, pid):
        invalid = C.c_void_p(-1).value
        for _ in range(4):
            snap = self.k.CreateToolhelp32Snapshot(0x18, pid)
            if snap not in (None, invalid): break
            if C.get_last_error() != 24: raise C.WinError(C.get_last_error())
        else: raise RuntimeError('module snapshot did not settle')
        result = []
        try:
            item = MODULEENTRY32W(); item.dwSize = C.sizeof(item)
            ok = self.k.Module32FirstW(snap, C.byref(item))
            while ok:
                result.append(dict(path=item.szExePath, base=int(item.modBaseAddr or 0), size=int(item.modBaseSize)))
                item.dwSize = C.sizeof(item)
                ok = self.k.Module32NextW(snap, C.byref(item))
            if C.get_last_error() != 18: raise C.WinError(C.get_last_error())
            return result
        finally: self.close(snap)

    def read(self, handle, base, image_bytes, rva, size):
        if not (type(rva) is int and type(size) is int and 0 <= rva < image_bytes
                and 0 < size <= image_bytes-rva and 0 < base <= 0x100000000-image_bytes):
            raise ValueError('out-of-bounds image read')
        address, end = base+rva, base+rva+size
        cursor = address
        while cursor < end:
            m = MEMORY_BASIC_INFORMATION()
            if self.k.VirtualQueryEx(handle, cursor, C.byref(m), C.sizeof(m)) != C.sizeof(m):
                raise RuntimeError('VirtualQueryEx failed or short structure')
            limit = int(m.BaseAddress or 0)+m.RegionSize
            if (m.AllocationBase != base or m.Type != 0x1000000 or m.State != 0x1000
                    or m.Protect & 0x101 or (m.Protect & 0xff) not in (2,4,8,0x20,0x40,0x80)
                    or not int(m.BaseAddress or 0) <= cursor < limit):
                raise RuntimeError('image page not committed/readable or wrong allocation')
            cursor = min(limit, end)
        output = bytearray()
        for offset in range(0, size, 4096):
            n = min(4096, size-offset); buf = C.create_string_buffer(n); got = C.c_size_t()
            self._ok(self.k.ReadProcessMemory(handle, address+offset, buf, n, C.byref(got)))
            if got.value != n: raise RuntimeError('short loaded image read')
            output.extend(buf.raw)
        return bytes(output)

    def final_path(self, handle):
        buf = C.create_unicode_buffer(32768)
        length = self._ok(self.k.GetFinalPathNameByHandleW(handle,buf,len(buf),0))
        if length >= len(buf): raise RuntimeError('canonical file path too long')
        return buf.value

    def canonical_path(self, path):
        # Metadata access only; executable content is never hashed/read here.
        h = self.k.CreateFileW(path,0,7,None,3,0x80,None)
        if h in (None,C.c_void_p(-1).value): raise C.WinError(C.get_last_error())
        try: return self.final_path(h)
        finally: self.close(h)

    def file_identity(self, handle):
        value = BY_HANDLE_FILE_INFORMATION()
        self._ok(self.k.GetFileInformationByHandle(handle, C.byref(value)))
        return (value.dwVolumeSerialNumber, value.nFileIndexHigh, value.nFileIndexLow,
                value.nFileSizeHigh << 32 | value.nFileSizeLow)

    def open_bridge(self, path, expected_size, expected_sha256):
        # FILE_SHARE_READ only: the held exact file cannot be replaced/written.
        handle = self.k.CreateFileW(path, 0x80000000, 1, None, 3, 0x80, None)
        if handle in (None, C.c_void_p(-1).value): raise C.WinError(C.get_last_error())
        try:
            before = self.file_identity(handle)
            if before[3] != expected_size: raise ValueError('private bridge file length mismatch')
            digest = hashlib.sha256(); total = 0
            while True:
                b, got = C.create_string_buffer(65536), W.DWORD()
                self._ok(self.k.ReadFile(handle, b, len(b), C.byref(got), None))
                if not got.value: break
                total += got.value
                if total > expected_size: raise ValueError('private bridge length changed')
                digest.update(b.raw[:got.value])
            _validate_private_bridge_identity(total,digest.hexdigest(),expected_size,expected_sha256)
            if self.file_identity(handle) != before:
                raise ValueError('private bridge file identity mismatch')
            return handle, before
        except BaseException:
            self.close(handle); raise

    def path_identity(self, path):
        h = self.k.CreateFileW(path, 0x80000000, 1, None, 3, 0x80, None)
        if h in (None, C.c_void_p(-1).value): raise C.WinError(C.get_last_error())
        try: return self.file_identity(h)
        finally: self.close(h)


def _integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise ValueError('invalid '+name)
    return value


def _validate_private_bridge_identity(actual_size, actual_sha256, expected_size, expected_sha256):
    if actual_size != expected_size:
        raise ValueError('private bridge file length mismatch')
    if not isinstance(actual_sha256,str) or actual_sha256 != expected_sha256:
        raise ValueError('private bridge file identity mismatch')


def validate_metadata(raw, trusted_digest):
    if (not isinstance(trusted_digest, str) or len(trusted_digest) != 64
            or hashlib.sha256(raw).hexdigest() != trusted_digest):
        raise ValueError('metadata differs from independently pinned packaging digest')
    def pairs(items):
        result = {}
        for k, v in items:
            if k in result: raise ValueError('duplicate metadata key')
            result[k] = v
        return result
    m = json.loads(raw, object_pairs_hook=pairs)
    if set(m) != {'schema','config','sessionApi','product','bridge'} or m['schema'] != 'BF2OE_AI_LIVE_BINDING_V4':
        raise ValueError('unsupported live metadata schema')
    session_api = m['sessionApi']
    if (set(session_api) != {'version','policy','snapshotBytes','queryRva','anchorRva','bindRva','snapshotRva'}
            or (session_api['version'],session_api['policy'],session_api['snapshotBytes']) != (2,2,96)):
        raise ValueError('unsupported AIL2 session API metadata')
    cfg = m['config']
    if set(cfg) != {'rva','bytes','version','magic','parentOffset','childOffset','debugOffset'}:
        raise ValueError('unsupported config metadata')
    _integer(cfg['bytes'], 12, 65536, 'config bytes')
    if ((cfg['version'],cfg['bytes']) not in ((136,704),(137,708),(138,756),(139,760),(140,764),(141,768),(142,772)) or
            (cfg['parentOffset'],cfg['childOffset'],cfg['debugOffset']) != (468,664,668)):
        raise ValueError('unsupported config ABI; regenerate consumer for new version')
    if cfg['magic'] != 0x32434642: raise ValueError('wrong config magic')
    offsets = [cfg[x] for x in ('parentOffset','childOffset','debugOffset')]
    for offset in offsets:
        _integer(offset, 8, cfg['bytes']-4, 'config flag offset')
        if offset % 4: raise ValueError('unaligned config flag')
    if len(set(offsets)) != 3: raise ValueError('overlapping config flags')
    for label in ('product', 'bridge'):
        module = m[label]
        required = {'imageBytes','preferredBase','windows','timestamp','entryRva','sectionCount','headerBytes','optionalHeaderBytes','finalBuildRva'}
        if label == 'product':
            required |= {'moduleName'}
        else:
            # The packager pins the complete live_binding.json digest. These
            # versioned ABI2 fields bind the file hash to the mapping contract.
            required |= {'relativePath','sha256','fileBytes','abiVersion','formalSizes','mappingOffset','mappingSize'}
        if set(module) != required: raise ValueError('unsupported '+label+' metadata')
        _integer(module['imageBytes'], 4096, 0x20000000, 'image bytes')
        _integer(module['preferredBase'], 65536, 0xffffffff-module['imageBytes'], 'preferred base')
        _integer(module['timestamp'], 1, 0xffffffff, 'PE timestamp')
        _integer(module['entryRva'], 1, module['imageBytes']-1, 'PE entry RVA')
        _integer(module['sectionCount'], 1, 96, 'PE section count')
        _integer(module['headerBytes'], 256, module['imageBytes'], 'PE header bytes')
        _integer(module['optionalHeaderBytes'], 224, 224, 'PE optional header bytes')
        if label == 'product': _integer(module['finalBuildRva'], 1, module['imageBytes']-96, 'final build record RVA')
        elif module['finalBuildRva'] != 0: raise ValueError('private bridge cannot carry product final identity')
        if label == 'bridge':
            _integer(module['fileBytes'],1,module['imageBytes'],'private bridge file bytes')
            _integer(module['abiVersion'],2,2,'private bridge ABI version')
            digest=module['sha256']
            if (not isinstance(digest,str) or len(digest)!=64 or any(c not in '0123456789abcdef' for c in digest)):
                raise ValueError('invalid private bridge SHA256')
            mapping_offset=_integer(module['mappingOffset'],4096,4096,'private bridge mapping offset')
            mapping_size=_integer(module['mappingSize'],mapping_offset+1,0x20000000,'private bridge mapping size')
            if mapping_size%4096: raise ValueError('unaligned private bridge mapping size')
            formal_sizes=module['formalSizes']
            if not isinstance(formal_sizes,dict) or not formal_sizes or len(formal_sizes)>32:
                raise ValueError('invalid private bridge formal sizes')
            sizes=[]
            for variant,size in formal_sizes.items():
                if (not isinstance(variant,str) or not variant.isascii() or not variant.isdigit() or str(int(variant))!=variant):
                    raise ValueError('invalid private bridge formal size variant')
                sizes.append(_integer(size,1,mapping_size-mapping_offset,'private bridge formal size'))
            if max(sizes)!=mapping_size-mapping_offset:
                raise ValueError('private bridge mapping size does not cover formal sizes')
        if not isinstance(module['windows'], list) or not 1 <= len(module['windows']) <= 128:
            raise ValueError('missing or excessive identity windows')
        spans = []
        for window in module['windows']:
            if set(window) != {'rva','hex','relocations'}: raise ValueError('unsupported identity window')
            data = bytes.fromhex(window['hex'])
            _integer(len(data), 1, 4096, 'identity window bytes')
            _integer(window['rva'], 0, module['imageBytes']-len(data), 'identity window RVA')
            relocs = window['relocations']
            if not isinstance(relocs, list) or len(set(relocs)) != len(relocs): raise ValueError('invalid relocations')
            for r in relocs: _integer(r, 0, len(data)-4, 'relocation offset')
            if any(b < a+4 for a,b in zip(sorted(relocs),sorted(relocs)[1:])): raise ValueError('overlapping relocations')
            spans.append((window['rva'],window['rva']+len(data)))
        spans.sort()
        if any(b[0] < a[1] for a,b in zip(spans,spans[1:])): raise ValueError('overlapping identity windows')
    if m['product']['moduleName'] != 'BF2.exe': raise ValueError('wrong product module')
    if m['bridge']['relativePath'] != 'BF2OE/bin/ai-async/AIDLL.dll': raise ValueError('wrong private bridge route')
    _integer(cfg['rva'], 0, m['product']['imageBytes']-cfg['bytes'], 'config RVA')
    if cfg['rva'] % 4: raise ValueError('unaligned config RVA')
    api_rvas = [session_api[x] for x in ('queryRva','bindRva','snapshotRva')]
    for rva in api_rvas: _integer(rva,0,m['product']['imageBytes']-1,'AIL2 host export RVA')
    if len(set(api_rvas)) != 3: raise ValueError('AIL2 host export RVAs overlap')
    _integer(session_api['anchorRva'],0,m['bridge']['imageBytes']-1,'verified module anchor RVA')
    for w in m['product']['windows']:
        if w['rva'] == session_api['queryRva']:
            query_targets={m['product']['preferredBase']+cfg['rva']+off for off in
                           (0,4,cfg['parentOffset'],cfg['childOffset'],cfg['debugOffset'])}
            previous=-4
            for offset in w['relocations']:
                if offset<previous+4:raise ValueError('overlapping query relocations')
                target=struct.unpack_from('<I',bytes.fromhex(w['hex']),offset)[0]
                if target not in query_targets:raise ValueError('unexpected query relocation target')
                previous=offset
        if w['rva'] < cfg['rva']+cfg['bytes'] and cfg['rva'] < w['rva']+len(bytes.fromhex(w['hex'])):
            raise ValueError('identity window overlaps mutable config')
    if {w['rva'] for w in m['product']['windows']} != set(api_rvas):
        raise ValueError('same-build query/session export windows do not match metadata')
    return m


def _validate_bridge_control(control, bridge_base, *, admission, admitted):
    # The shipped private bridge writes ABI_VERSION=2 into BF2BRG01 Control.
    # Match that exact wire version; do not admit legacy or unknown tables.
    if not isinstance(control,bytes) or len(control)!=176:
        raise RuntimeError('private004E loaded Control identity mismatch')
    words=struct.unpack_from('<42I',control,8)
    inactive=tuple(bridge_base+0x190010+0x40*i for i in range(17))
    if (control[:8] != b'BF2BRG01' or words[:2] != (2,176)
            or any(v not in (0,1) for v in words[2:5]) or words[7] != 17
            or words[25:42] != inactive):
        raise RuntimeError('private004E loaded Control identity mismatch')
    if admission and not admitted and (any(words[2:7]) or words[8:25] != inactive):
        raise RuntimeError('RecoveryRequired: bridge is not initially retired/idle')
    return words


def _validate_runtime_config(data, cfg, *, requested_debug=None, mode_guard=None):
    """Validate mutable runtime flags from one bounded product-config read."""
    if not isinstance(data,bytes) or len(data)!=cfg['bytes']:
        raise RuntimeError('short loaded RuntimeConfig read')
    magic,version=struct.unpack_from('<II',data)
    flags=tuple(struct.unpack_from('<I',data,cfg[x])[0]
                for x in ('parentOffset','childOffset','debugOffset'))
    if (magic,version)!=(cfg['magic'],cfg['version']) or any(x not in (0,1) for x in flags):
        raise RuntimeError('loaded RuntimeConfig identity/boolean mismatch')
    if flags[:2]!=(1,1): raise RuntimeError('loaded AI parent or child is OFF; cooperative STOP required')
    if requested_debug is not None and flags[2]!=requested_debug:
        raise RuntimeError('debug mode changed; drain/restart required')
    if mode_guard is not None: mode_guard(bool(flags[2]))
    return bool(flags[2])


class ProductAdapter:
    """Real source binding for run.execute(product_adapter=...).

    Metadata digest and recovery_root come from the trusted product bootstrap,
    not service config. Recovery marker is deliberately NOT auto-cleared: only
    the existing owner retirement/recovery verifier may authorize its removal.
    Python never treats AIL1/PIN as a readiness proof. It checks the AIL2
    MapReady event identity plus immutable code/config admission inputs; the
    native owner must independently obtain a completed host-RPC AIL2 snapshot
    and lease/execution ticket under its admission gate before any work.
    """
    def __init__(self, metadata_path, *, trusted_digest, pid, creation_ticks,
                 recovery_root, api=None, mode_guard=None):
        self.metadata = validate_metadata(Path(metadata_path).read_bytes(), trusted_digest)
        self.pid = _integer(pid, 1, 0xffffffff, 'PID')
        self.creation_ticks = _integer(creation_ticks, 1, 0xffffffffffffffff, 'creation ticks')
        self.api = api if api is not None else WindowsAPI()
        self.handle = None; self.bridge_file = None; self.bridge_identity = None
        self.recovery_root = Path(recovery_root)
        self.reconciled = False; self.admitted = False; self.requested_debug = None
        self.module_binding = None
        self.native_config_key = None
        self.admission_record = None
        self.mode_guard = mode_guard
        self.handle = self.api.open(self.pid)
        try: self._identity()
        except BaseException: self.close(); raise

    def _identity(self):
        if self.handle is None or self.api.identity(self.handle) != (self.pid,self.creation_ticks,True):
            raise RuntimeError('retained process PID/creation/liveness mismatch')

    def _config_identity(self, config):
        if config.get('pid') != self.pid or int(config.get('creation_ticks', 0)) != self.creation_ticks:
            raise ValueError('service config does not name retained process')

    def reconcile_previous(self, config):
        self._config_identity(config); self._identity()
        if self.reconciled: raise RuntimeError('adapter cannot be reused across service sessions')
        self.recovery_root.mkdir(parents=True, exist_ok=True)
        # No filename supplied by run config and no caller bool can bypass debt.
        if any(self.recovery_root.iterdir()):
            raise RuntimeError('RecoveryRequired: retained evidence needs original owner reconciliation')
        self.reconciled = True

    def _modules(self):
        image_path = self.api.image_path(self.handle)
        canonical_image = self.api.canonical_path(image_path)
        bridge_path = ntpath.join(ntpath.dirname(canonical_image), *self.metadata['bridge']['relativePath'].split('/'))
        loaded = self.api.modules(self.pid)
        result = []
        for label, path in (('product',canonical_image),('bridge',bridge_path)):
            matches = {(x['base'],x['size'],path_key(x['path'])):x for x in loaded if ntpath.basename(x['path']).lower() == ntpath.basename(path).lower()
                       and path_key(self.api.canonical_path(x['path'])) == path_key(path)}
            if len(matches) != 1: raise RuntimeError('missing or ambiguous loaded '+label+' image')
            module = next(iter(matches.values())); meta = self.metadata[label]
            if label == 'bridge' and module['size'] != meta['imageBytes']:
                raise RuntimeError(
                    'loaded image bounds mismatch: label={} process_image_path={} module_path={} '
                    'module_base=0x{:08X} loaded_modBaseSize={} expected_imageBytes={} '
                    'expected_preferredBase=0x{:08X} size_source=Toolhelp32 MODULEENTRY32W.modBaseSize '
                    'versus trusted live_binding.json metadata. Raw PE SizeOfImage was not read before admission.'
                    .format(label, image_path, module['path'], module['base'], module['size'],
                            meta['imageBytes'], meta['preferredBase']))
            if label == 'product' and (ntpath.basename(image_path).lower() != 'bf2.exe' or module['base'] != meta['preferredBase']):
                raise RuntimeError('product image is not expected fixed-base process image')
            result.append(module)
        return tuple(result)

    def _read(self, module, rva, size):
        value = self.api.read(self.handle,module['base'],module['size'],rva,size)
        if not isinstance(value, bytes) or len(value) != size: raise RuntimeError('short loaded image read')
        return value

    def _check_image(self, module, meta):
        size = module['size']
        if type(size) is not int or not 4096 <= size <= 0x40000000:
            raise RuntimeError('loaded mapped image extent is invalid')
        dos = self._read(module,0,64)
        if dos[:2] != b'MZ': raise RuntimeError('loaded DOS identity mismatch')
        pe_rva = struct.unpack_from('<I',dos,60)[0]
        if pe_rva < 64 or pe_rva > size-248: raise RuntimeError('loaded PE header out of bounds')
        nt = self._read(module,pe_rva,248)
        if nt[:4] != b'PE\0\0' or struct.unpack_from('<H',nt,4)[0] != 0x14c:
            raise RuntimeError('loaded PE32 machine identity mismatch')
        count=struct.unpack_from('<H',nt,6)[0]
        timestamp=struct.unpack_from('<I',nt,8)[0]
        opt_bytes=struct.unpack_from('<H',nt,20)[0]
        optional=nt[24:24+opt_bytes]
        if (struct.unpack_from('<H',optional,0)[0] != 0x10b or opt_bytes != 224 or
                count != meta['sectionCount'] or timestamp != meta['timestamp']):
            raise RuntimeError('loaded PE build version/layout mismatch')
        entry,image_base,section_alignment = struct.unpack_from('<III',optional,16)[0],struct.unpack_from('<I',optional,28)[0],struct.unpack_from('<I',optional,32)[0]
        image_bytes,headers = struct.unpack_from('<II',optional,56)
        if image_bytes != size: raise RuntimeError('Toolhelp module extent differs from mapped PE SizeOfImage')
        if (image_base != meta['preferredBase'] or entry != meta['entryRva'] or headers != meta['headerBytes'] or
                not section_alignment or section_alignment & (section_alignment-1) or image_bytes % section_alignment or
                headers < 256 or headers > image_bytes):
            raise RuntimeError('loaded PE final image identity mismatch')
        table = pe_rva+24+opt_bytes; table_bytes=count*40
        if table+table_bytes > headers or table+table_bytes > image_bytes:
            raise RuntimeError('loaded PE section table out of bounds')
        raw_sections=self._read(module,table,table_bytes); sections=[]
        for i in range(count):
            section=raw_sections[i*40:(i+1)*40]
            virtual_size,rva,raw_size=struct.unpack_from('<III',section,8)
            span=max(virtual_size,raw_size); flags=struct.unpack_from('<I',section,36)[0]
            if not span or rva < headers or rva % section_alignment or rva+span > image_bytes:
                raise RuntimeError('loaded PE section extent is invalid')
            if any(rva < old_end and old_start < rva+span for old_start,old_end,_ in sections):
                raise RuntimeError('loaded PE sections overlap')
            sections.append((rva,rva+span,flags))
        def in_section(rva,n,executable=False):
            found=[flags for start,end,flags in sections if start <= rva and rva+n <= end]
            return len(found)==1 and found[0]&0x40000000 and (not executable or found[0]&0x20000000)
        # Only BF2.exe carries the package seal. The ABI2 private bridge declares RVA 0;
        # any nonzero RVA still takes the complete seal check below.
        is_product = meta is self.metadata['product']
        final_build_rva = meta['finalBuildRva']
        if is_product and not final_build_rva:
            raise RuntimeError('BF2OE product final build record RVA is missing')
        if final_build_rva:
            if not in_section(final_build_rva,96):
                raise RuntimeError('BF2OE final build record is outside a readable mapped section')
            record=self._read(module,final_build_rva,96)
            expected=(0x31484941,1,80,image_base,image_bytes,timestamp,entry,0,count,headers,opt_bytes,final_build_rva)
            if record[:16] != b'BF2OEAIHOOKMETA1' or struct.unpack_from('<12I',record,16) != expected:
                raise RuntimeError('BF2OE sealed final identity disagrees with mapped PE headers')
            if not any(record[64:96]): raise RuntimeError('BF2OE final build tag is unsealed')
        cfg=self.metadata['config'] if is_product else None
        if cfg and not in_section(cfg['rva'],cfg['bytes']):
            raise RuntimeError('RuntimeConfig is outside a readable mapped section')
        for window in meta['windows']:
            expected_bytes=bytearray.fromhex(window['hex']); rva=window['rva']
            if not in_section(rva,len(expected_bytes),meta is self.metadata['product']):
                raise RuntimeError('loaded identity RVA is outside a valid mapped section')
            delta=module['base']-meta['preferredBase']
            for relocation in window['relocations']:
                struct.pack_into('<I',expected_bytes,relocation,(struct.unpack_from('<I',expected_bytes,relocation)[0]+delta)&0xffffffff)
            if self._read(module,rva,len(expected_bytes)) != expected_bytes:
                raise RuntimeError('loaded same-build identity window mismatch')
    def check_live(self, config, *, admission):
        self._config_identity(config); self._identity()
        if not self.reconciled: raise RuntimeError('recovery reconciliation required')
        from ail2_command_pipe import synchronized_lifetime
        native_snapshot = synchronized_lifetime(config, admission=admission,
            client=getattr(self, 'native_lifecycle', None))
        modules = self._modules()
        binding = tuple((x['base'],x['size'],path_key(x['path'])) for x in modules)
        if self.module_binding is not None and binding != self.module_binding:
            raise RuntimeError('loaded image binding changed')
        product, bridge = modules
        if (bridge['base'],bridge['size']) != (native_snapshot.words[4],native_snapshot.words[5]):
            raise RuntimeError('loaded bridge differs from synchronized native session')
        if self.bridge_file is None:
            self.bridge_file,self.bridge_identity = self.api.open_bridge(bridge['path'],self.metadata['bridge']['fileBytes'],self.metadata['bridge']['sha256'])
        expected_bridge_path = ntpath.join(ntpath.dirname(self.api.canonical_path(self.api.image_path(self.handle))),*self.metadata['bridge']['relativePath'].split('/'))
        if path_key(self.api.final_path(self.bridge_file)) != path_key(expected_bridge_path):
            raise RuntimeError('canonical private bridge path escapes expected product route')
        if (self.api.file_identity(self.bridge_file) != self.bridge_identity
                or self.api.path_identity(bridge['path']) != self.bridge_identity):
            raise RuntimeError('loaded private file identity changed')
        for module,label in zip(modules,('product','bridge')):
            self._check_image(module,self.metadata[label])
        # AIL2/bridge ABI2 metadata does not waive the existing Control wire ABI.
        control = self._read(bridge,0x191000,176)
        words = _validate_bridge_control(control,bridge['base'],admission=admission,admitted=self.admitted)
        self._validate_native_session(config)
        cfg = self.metadata['config']; first = self._read(product,cfg['rva'],cfg['bytes'])
        debug = _validate_runtime_config(first,cfg,requested_debug=self.requested_debug,
                                         mode_guard=self.mode_guard)
        if admission:
            wow, dep = self.api.policy(self.handle)
            if wow is not True or type(dep) is not int or dep != 0:
                raise RuntimeError('fresh WOW64/successful DEP flags==0 admission required')
        if self._read(product,cfg['rva'],cfg['bytes']) != first or self._modules() != modules:
            raise RuntimeError('loaded configuration/module snapshot changed')
        self._identity()
        if admission and not self.admitted:
            # Durable before allocations. No auto-delete on exception, OFF, or exit.
            marker = self.recovery_root/'admission.pending'
            with marker.open('x',encoding='utf-8') as f:
                self.admission_record = dict(pid=self.pid,creation_ticks=str(self.creation_ticks),module_binding=binding)
                json.dump(self.admission_record,f)
                f.flush(); os.fsync(f.fileno())
            self.admitted = True
        self.module_binding = binding; self.requested_debug = int(debug)
        self.native_config_key = self._native_config_identity(config)
        return dict(parent=True,child=True,debug=debug,simulated=bool(getattr(self.api,'simulated',False)),
                    policyChanged=False,scope='read-only module/config observation; AIL2 lease/execution proof belongs to native owner RPC')

    def confirm_native_retired(self, config, native_lifecycle):
        # No AIDLL reads here: native has already released its ordinary ref.
        # Remove only the exact marker this adapter instance durably created.
        self._config_identity(config)
        if ((native_lifecycle.pid,native_lifecycle.creation_ticks)!=(self.pid,self.creation_ticks) or
                not native_lifecycle.released or native_lifecycle.retired!=set(native_lifecycle.owners) or
                config.get('native_lifecycle')!={'session':list(native_lifecycle.session),'lease':list(native_lifecycle.lease)}):
            raise RuntimeError('exact native owner retirement/release remains unconfirmed')
        marker=self.recovery_root/'admission.pending'
        if not self.admitted:
            if marker.exists():raise RuntimeError('unowned admission marker must not be removed')
            return
        if (not isinstance(self.admission_record,dict) or
                json.loads(marker.read_text(encoding='utf-8'))!=json.loads(json.dumps(self.admission_record))):
            raise RuntimeError('admission marker differs from the original owner record')
        if {p.name for p in self.recovery_root.iterdir()}!={'admission.pending'}:
            raise RuntimeError('additional recovery evidence exists; debt retained')
        marker.unlink()
        self.admitted=False
        self.admission_record=None

    @staticmethod
    def _native_config_identity(config):
        ProductAdapter._validate_native_session(config)
        pair=lambda value:(value['low'],value['high'])
        session=pair(config['native_module_token'])+pair(config['native_session_nonce'])
        lease=pair(config['native_lease_id'])
        return config['native_generation'],session,lease

    def check_runtime_liveness(self, config):
        """Low-cost active-loop check; full image/bridge identity stays at boundaries.

        Native STOP/release events update the retained LifecycleClient receipt;
        native owners independently recheck their synchronized AIL2 proof before
        operations. This path samples process identity, mutable mode flags, and
        the cached generation/session/lease without a pipe RPC or module walk.
        """
        self._config_identity(config)
        self._identity()
        if not self.reconciled or not self.admitted or self.module_binding is None:
            raise RuntimeError('full product admission has not completed')
        native_key=self._native_config_identity(config)
        if self.native_config_key is None or native_key!=self.native_config_key:
            raise RuntimeError('AIL2 generation/session/lease identity changed')
        client=getattr(self,'native_lifecycle',None)
        if (client is None or (client.pid,client.creation_ticks)!=(self.pid,self.creation_ticks)
                or client.session!=native_key[1] or client.lease!=native_key[2]
                or not client.acquire_confirmed or client.preflight_open
                or set(client.owners)!={'local','cluster'}):
            raise RuntimeError('cached native lease/owner identity is invalid')
        if client.retired and not (client.released and client.retired==set(client.owners)):
            raise RuntimeError('partial native retirement requires cooperative drain')
        if client.released and client.stop_token is None:
            raise RuntimeError('native release lacks its exact STOP token')
        stop_requested=client.stop_token is not None or client.released
        expected={'session':list(client.session),'lease':list(client.lease)}
        if config.get('native_lifecycle')!=expected:
            raise RuntimeError('service config native session/lease changed')
        product=self.module_binding[0]
        cfg=self.metadata['config']
        raw=self.api.read(self.handle,product[0],product[1],cfg['rva'],cfg['bytes'])
        debug=_validate_runtime_config(raw,cfg,requested_debug=self.requested_debug,
                                       mode_guard=self.mode_guard)
        return dict(parent=True,child=True,debug=debug,stopRequested=stop_requested,
                    simulated=bool(getattr(self.api,'simulated',False)),
                    scope='light runtime liveness; full loaded identity checked at admission boundaries')

    @staticmethod
    def _validate_native_session(config):
        if config.get('native_lifecycle_abi') != 2:
            raise RuntimeError('AIL2 MapReady event required; legacy lifetime metadata is not accepted')
        if type(config.get('native_generation')) is not int or config['native_generation'] <= 0:
            raise RuntimeError('AIL2 generation missing')
        for key in ('native_module_token','native_session_nonce','native_lease_id'):
            value=config.get(key)
            if (not isinstance(value,dict) or set(value)!={'low','high'} or
                    any(type(value[k]) is not int or not 0<=value[k]<=0xffffffff for k in ('low','high')) or
                    value['low']==0 and value['high']==0):
                raise RuntimeError('AIL2 '+key+' missing or invalid')
        if not isinstance(config.get('native_receipt'),str) or not config['native_receipt']:
            raise RuntimeError('AIL2 native receipt missing')

    def confirm_retired(self, config, receipts):
        """Clear only this admission's marker after both original owners retired.

        OFF/target exit/timeout does not discharge debt. No native release is
        performed here. Unknown mappings remain the original owner's concern.
        """
        self._config_identity(config)
        if not self.admitted or self.admission_record is None:
            raise RuntimeError('no owned admission to reconcile')
        if set(receipts) != {'local','cluster'}:
            raise RuntimeError('both lane retirement receipts required')
        for lane, receipt in receipts.items():
            c,d,w = (receipt.get(key,{}) for key in ('capture','done','worker'))
            if (receipt.get('lane_exit') != 0 or c.get('pid') != self.pid
                    or str(c.get('creation_ticks')) != str(self.creation_ticks)
                    or not all(c.get(key) is True for key in
                        ('restored','freed','static_dispatch_inactive','mapping_unmapped'))
                    or c.get('error') or c.get('cleanup_error') or d.get('passed') is not True
                    or not isinstance(w.get('exit_codes'),list) or not w['exit_codes']
                    or any(type(code) is not int or code != 0 for code in w['exit_codes'])
                    or w.get('errors')):
                raise RuntimeError(lane+' retirement/worker exit is not confirmed')
        marker=self.recovery_root/'admission.pending'
        expected=json.loads(json.dumps(self.admission_record))
        if json.loads(marker.read_text(encoding='utf-8')) != expected:
            raise RuntimeError('admission marker identity changed; debt retained')
        if {p.name for p in self.recovery_root.iterdir()} != {'admission.pending'}:
            raise RuntimeError('additional recovery evidence exists; debt retained')
        marker.unlink()
        self.admitted=False
        self.admission_record=None

    def close(self):
        # Explicit lifecycle only; a failed check/OFF does NOT close cleanup handles.
        for name in ('bridge_file','handle'):
            handle = getattr(self,name,None)
            if handle is not None:
                self.api.close(handle); setattr(self,name,None)

    def __enter__(self): return self
    def __exit__(self,*_): self.close()
