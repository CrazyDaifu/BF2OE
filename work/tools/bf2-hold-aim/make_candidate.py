"""Append an import-free native payload; never overwrite the source executable."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
import pefile

EXPECTED = '7c0f7bba83bedf3f840f7c9ddc5f5f5c594d31ac65a4bb696d6e392a6859f797'
SLOTS = {'HoldInput': (0x91157c, 0x6a47d0),
         'HoldEvent': (0x8f5980, 0x6070e0),
         'HoldUpdate': (0x8f5910, 0x606ad0)}

def sha(data):
    return hashlib.sha256(data).hexdigest()

def align(value, boundary):
    return (value + boundary - 1) // boundary * boundary

def build(source_path, payload_path, out, expected_sha256=EXPECTED):
    original = source_path.read_bytes()
    if sha(original) != expected_sha256:
        raise ValueError('Source SHA-256 mismatch; no candidate generated')
    src, payload = pefile.PE(data=original), pefile.PE(str(payload_path))
    if src.FILE_HEADER.Machine != 0x14c or payload.FILE_HEADER.Machine != 0x14c:
        raise ValueError('Only the identified x86 build is supported')
    if src.get_overlay_data_start_offset() is not None:
        raise ValueError('Unexpected source overlay')
    if payload.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress:
        raise ValueError('Payload must not import libraries')
    if payload.OPTIONAL_HEADER.DATA_DIRECTORY[9].VirtualAddress:
        raise ValueError('Payload must not require TLS initialization')
    base = src.OPTIONAL_HEADER.ImageBase
    # Windows SEC_IMAGE rejects the virtual gap left by the standalone linker's
    # 64-KiB base alignment. Rebase embedded code/data to follow the original
    # final section immediately; pefile applies the payload HIGHLOW fixups.
    first_payload_rva = min(s.VirtualAddress for s in payload.sections if s.Misc_VirtualSize)
    payload.relocate_image(base + src.OPTIONAL_HEADER.SizeOfImage - first_payload_rva)
    displacement = payload.OPTIONAL_HEADER.ImageBase - base
    symbols = {s.name.decode(): payload.OPTIONAL_HEADER.ImageBase + s.address
               for s in payload.DIRECTORY_ENTRY_EXPORT.symbols}
    data = bytearray(original)
    changes = []
    for name, (va, expected) in SLOTS.items():
        offset = src.get_offset_from_rva(va - base)
        assert struct.unpack_from('<I', data, offset)[0] == expected
        struct.pack_into('<I', data, offset, symbols[name])
        changes.append(dict(symbol=name, va=hex(va), file_offset=hex(offset),
                            old=hex(expected), new=hex(symbols[name])))

    # Payload link-time base equals its eventual VA. Copy initialized data/code;
    # translate HIGHLOW relocation RVAs into the main executable's RVA space.
    added = []
    for s in payload.sections:
        if s.Name.rstrip(b'\0') == b'.reloc':
            continue
        if s.Misc_VirtualSize:
            name = {b'.text': b'.hat', b'.rdata': b'.hac', b'.data': b'.had'}.get(s.Name.rstrip(b'\0'))
            if not name:
                raise ValueError(f'Unexpected payload section {s.Name!r}')
            added.append((name, displacement + s.VirtualAddress,
                          s.Misc_VirtualSize, s.get_data(), s.Characteristics))
    if min(s[1] for s in added) < src.OPTIONAL_HEADER.SizeOfImage:
        raise ValueError('Payload overlaps original virtual sections')
    dd = src.OPTIONAL_HEADER.DATA_DIRECTORY[5]
    reloc = bytearray(src.get_data(dd.VirtualAddress, dd.Size))
    for block in payload.DIRECTORY_ENTRY_BASERELOC:
        entries = []
        for entry in block.entries:
            if entry.type not in (0, 3):
                raise ValueError('Unsupported payload relocation')
            if entry.type:
                entries.append((entry.type << 12) | (entry.rva & 0xfff))
        if len(entries) % 2:
            entries.append(0)
        if entries:
            reloc += struct.pack('<II', displacement + block.struct.VirtualAddress,
                                 8 + 2 * len(entries))
            reloc += struct.pack('<' + 'H' * len(entries), *entries)
    section_align = src.OPTIONAL_HEADER.SectionAlignment
    reloc_rva = align(max(rva + size for _, rva, size, _, _ in added), section_align)
    added.append((b'.har', reloc_rva, len(reloc), reloc, 0x42000040))
    table = src.sections[0].get_file_offset()
    old_count = src.FILE_HEADER.NumberOfSections
    table_end = table + 40 * (old_count + len(added))
    if table_end > src.OPTIONAL_HEADER.SizeOfHeaders or any(original[table + 40 * old_count:table_end]):
        raise ValueError('Insufficient empty PE section-header space')
    fa = src.OPTIONAL_HEADER.FileAlignment
    for i, (name, rva, size, raw, flags) in enumerate(added):
        raw_offset = align(len(data), fa)
        raw_size = align(len(raw), fa)
        data += bytes(raw_offset - len(data)) + raw + bytes(raw_size - len(raw))
        header = struct.pack('<8sIIIIIIHHI', name, size, rva, raw_size,
                             raw_offset, 0, 0, 0, 0, flags)
        offset = table + 40 * (old_count + i)
        data[offset:offset + 40] = header
    def put(field, value):
        struct.pack_into('<I', data, src.OPTIONAL_HEADER.get_field_absolute_offset(field), value)
    struct.pack_into('<H', data, src.FILE_HEADER.get_field_absolute_offset('NumberOfSections'), old_count + len(added))
    put('SizeOfImage', align(reloc_rva + len(reloc), section_align))
    put('SizeOfCode', src.OPTIONAL_HEADER.SizeOfCode + sum(align(len(s[3]), fa) for s in added if s[4] & 0x20))
    put('SizeOfInitializedData', src.OPTIONAL_HEADER.SizeOfInitializedData + sum(align(len(s[3]), fa) for s in added if s[4] & 0x40))
    struct.pack_into('<II', data, dd.get_file_offset(), reloc_rva, len(reloc))
    put('CheckSum', 0)
    put('CheckSum', pefile.PE(data=bytes(data)).generate_checksum())

    # All original section bytes must match, except the three declared slots.
    allowed = {src.get_offset_from_rva(va - base) + i for va, _ in SLOTS.values() for i in range(4)}
    changed_offsets = {i for i in range(src.OPTIONAL_HEADER.SizeOfHeaders, len(original)) if data[i] != original[i]}
    if not changed_offsets <= allowed:
        raise ValueError('Unexpected original-section changes')
    final = pefile.PE(data=bytes(data))
    expected_rva = align(final.OPTIONAL_HEADER.SizeOfHeaders, section_align)
    for section in final.sections:
        assert section.VirtualAddress == expected_rva, 'Non-contiguous PE virtual sections'
        expected_rva = align(section.VirtualAddress + max(section.Misc_VirtualSize, section.SizeOfRawData), section_align)
    assert final.OPTIONAL_HEADER.AddressOfEntryPoint == src.OPTIONAL_HEADER.AddressOfEntryPoint
    assert final.verify_checksum()
    assert not any(s.Characteristics & 0x20000000 and s.Characteristics & 0x80000000 for s in final.sections)
    out.mkdir(parents=True, exist_ok=True)
    dest = out / 'BF2.hold-aim.exe'
    if dest.resolve() == source_path.resolve():
        raise ValueError('Refusing to overwrite source')
    dest.write_bytes(data)
    from verify_windows_image import verify_image
    verify_image(dest)
    manifest = dict(source_sha256=sha(original), candidate_sha256=sha(data),
                    payload_sha256=sha(payload_path.read_bytes()),
                    source_size=len(original), candidate_size=len(data),
                    hooks=changes, source_text_unchanged=True,
                    windows_sec_image='passed; image section only, no code executed',
                    validation='Windows image mapping and static checks passed; gameplay not yet tested')
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    if source_path.read_bytes() != original:
        raise ValueError('Source changed during build')
    print(json.dumps(manifest, indent=2))

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('--source', type=Path, required=True)
    ap.add_argument('--payload', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    build(a.source, a.payload, a.out)
