"""Exact-identity, relocated live-window gates for a raw diagnostic reader.

Implements the central minimal producer design, not the historical P0 whitelist.
Passing these gates does not establish native lifetime, faction or engine safety.
"""
from __future__ import annotations

import hashlib
from pathlib import Path
import struct

EXE = '2907AED2358F3BA03C05F584927F1D80C7CC191F1B7D8BE74211D935F49FE334'
PROFILES = {
    '4F56FA54A540E91844FA654CF25B09E261463B66DB58BB1498F540DF197DB00B':
        ('BF2-2907+STOCK-4F56', 0x17F000),
    'E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81':
        ('BF2-2907+V022-E896', 0x18E000),
}
GETTER_RVA = 0x31DB10
GETTER = bytes.fromhex('568BF18B460425008008003D00000800751E8B4E288B11FF928000000050'
                       '8B86CC000000508D8E88000000E800BDFBFF806606F78D86B80000005EC3')
AI_WINDOWS = ((0x13EFD0, 0x40), (0x13D1B0, 0x40), (0xE5B30, 0x2A),
              (0xB8910, 0x30), (0xB52D0, 0x318))


class Image:
    def __init__(self, data, loaded_base):
        if len(data) < 0x40 or data[:2] != b'MZ':
            raise ValueError('not a PE image')
        pe = struct.unpack_from('<I', data, 0x3C)[0]
        if data[pe:pe+4] != b'PE\0\0':
            raise ValueError('PE signature mismatch')
        machine, sections = struct.unpack_from('<HH', data, pe+4)
        optional_size = struct.unpack_from('<H', data, pe+20)[0]
        optional = pe+24
        if machine != 0x14C or optional_size < 144 or struct.unpack_from('<H', data, optional)[0] != 0x10B:
            raise ValueError('PE32 x86 required')
        self.preferred_base = struct.unpack_from('<I', data, optional+28)[0]
        self.size = struct.unpack_from('<I', data, optional+56)[0]
        if not 0 < self.size <= 64*1024*1024 or not 0x10000 <= loaded_base <= 0xFFFFFFFF-self.size:
            raise ValueError('invalid image size/base')
        self.memory = bytearray(self.size)
        header_size = struct.unpack_from('<I', data, optional+60)[0]
        if header_size > min(len(data), self.size):
            raise ValueError('bad PE headers')
        self.memory[:header_size] = data[:header_size]
        for i in range(sections):
            off = optional+optional_size+i*40
            virtual_size, rva, raw_size, raw_offset = struct.unpack_from('<IIII', data, off+8)
            if rva+max(virtual_size, raw_size) > self.size or raw_offset+raw_size > len(data):
                raise ValueError('invalid PE section')
            self.memory[rva:rva+raw_size] = data[raw_offset:raw_offset+raw_size]
        delta = loaded_base-self.preferred_base
        if delta:
            reloc_rva, reloc_size = struct.unpack_from('<II', data, optional+96+5*8)
            if not reloc_rva or reloc_rva+reloc_size > self.size:
                raise ValueError('relocation directory unavailable')
            cursor, end = reloc_rva, reloc_rva+reloc_size
            while cursor < end:
                if cursor+8 > end:
                    raise ValueError('truncated reloc block')
                page, size = struct.unpack_from('<II', self.memory, cursor)
                if size < 8 or size % 2 or cursor+size > end:
                    raise ValueError('invalid relocation block')
                # Copy entries before patching any mapped words.
                entries = struct.unpack_from('<'+'H'*((size-8)//2), self.memory, cursor+8)
                for entry in entries:
                    kind, offset = entry >> 12, entry & 0xFFF
                    if kind == 0:
                        continue
                    if kind != 3 or page+offset+4 > self.size:
                        raise ValueError('unsupported relocation')
                    target = page+offset
                    value = struct.unpack_from('<I', self.memory, target)[0]
                    struct.pack_into('<I', self.memory, target, (value+delta) & 0xFFFFFFFF)
                cursor += size

    def window(self, rva, size):
        if not 0 <= rva < rva+size <= self.size:
            raise ValueError('window outside image')
        return bytes(self.memory[rva:rva+size])


def attach(metadata, reader):
    """Only called after read-only process identity discovery. No engine calls."""
    if metadata.get('status') != 'ready' or not reader.alive():
        raise ValueError('process or required module unavailable')
    if reader.process_started_utc != metadata['process_started_utc']:
        raise ValueError('PID creation identity mismatch')
    exe_data = Path(metadata['exe_path']).read_bytes()
    ai_data = Path(metadata['aidll_path']).read_bytes()
    exe_sha, ai_sha = hashlib.sha256(exe_data).hexdigest().upper(), hashlib.sha256(ai_data).hexdigest().upper()
    if exe_sha != EXE or ai_sha not in PROFILES:
        raise ValueError(f'unsupported loaded file identities: EXE={exe_sha}, AIDLL={ai_sha}')
    profile, ai_size = PROFILES[ai_sha]
    exe, ai = Image(exe_data, metadata['exe_base']), Image(ai_data, metadata['aidll_base'])
    if (exe.preferred_base, exe.size, metadata['exe_size']) != (0x400000, 0xF11000, 0xF11000):
        raise ValueError('EXE PE/module extent mismatch')
    if (ai.preferred_base, ai.size, metadata['aidll_size']) != (0x10000000, ai_size, ai_size):
        raise ValueError('AIDLL PE/module extent mismatch')
    if exe.window(GETTER_RVA, len(GETTER)) != GETTER:
        raise ValueError('on-disk position getter mismatch')
    windows = [(metadata['exe_base']+GETTER_RVA, GETTER)] + [
        (metadata['aidll_base']+rva, ai.window(rva, size)) for rva, size in AI_WINDOWS]
    recheck(reader, windows)
    identity = {key: metadata[key] for key in ('pid', 'process_started_utc', 'exe_path',
                'exe_base', 'aidll_path', 'aidll_base')}
    identity.update(profile_id=profile, exe_sha256=exe_sha, aidll_sha256=ai_sha)
    return identity, windows


def recheck(reader, windows):
    if not reader.alive():
        raise ValueError('process exited')
    for address, expected in windows:
        if reader.read(address, len(expected)) != expected:
            raise ValueError(f'loaded signature mismatch at 0x{address:08X}')
