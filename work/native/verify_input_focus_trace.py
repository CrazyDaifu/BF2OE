"""Fail-closed trace storage check for the actual linked/integrated x86 image."""
import struct

MAGIC, VERSION, HEADER_BYTES, ROW_BYTES, CAPACITY = 0x31444649, 1, 64, 188, 4096
TRACE_BYTES = HEADER_BYTES + ROW_BYTES * CAPACITY


def verify_trace_storage(data, symbol_va):
    def require(condition, message):
        if not condition:
            raise ValueError('InputFocusTrace: ' + message)
    require(len(data) >= 64 and data[:2] == b'MZ', 'missing DOS header')
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    require(pe + 24 <= len(data) and data[pe:pe+4] == b'PE\0\0', 'missing PE header')
    machine, count = struct.unpack_from('<HH', data, pe+4)
    optional_bytes = struct.unpack_from('<H', data, pe+20)[0]
    optional = pe+24
    require(machine == 0x14c and optional_bytes >= 96 and optional+optional_bytes <= len(data), 'not x86 PE32')
    require(struct.unpack_from('<H', data, optional)[0] == 0x10b, 'not PE32')
    image_base = struct.unpack_from('<I', data, optional+28)[0]
    image_size = struct.unpack_from('<I', data, optional+56)[0]
    rva = symbol_va-image_base
    require(0 <= rva and rva+TRACE_BYTES <= image_size, 'buffer exceeds image')
    table = optional+optional_bytes
    require(table+count*40 <= len(data), 'truncated sections')
    sections = []
    for i in range(count):
        at = table+i*40
        name = data[at:at+8].rstrip(b'\0').decode('ascii', errors='replace')
        virtual_size, start, raw_size, raw = struct.unpack_from('<IIII', data, at+8)
        flags = struct.unpack_from('<I', data, at+36)[0]
        require(raw+raw_size <= len(data), 'section raw bytes exceed file')
        sections.append((start, max(virtual_size, raw_size), raw, raw_size, virtual_size, flags, name))
    ordered = sorted(sections)
    for before, after in zip(ordered, ordered[1:]):
        require(before[0]+before[1] <= after[0], 'overlapping virtual sections')
    raw_sections = sorted((s[2], s[3]) for s in sections if s[3])
    for before, after in zip(raw_sections, raw_sections[1:]):
        require(before[0]+before[1] <= after[0], 'overlapping raw sections')
    owners = [s for s in sections if s[0] <= rva and rva+TRACE_BYTES <= s[0]+s[4]]
    require(len(owners) == 1, 'buffer crosses section/virtual bounds')
    start, _, raw, raw_size, _, flags, name = owners[0]
    require(flags & 0xc0000000 == 0xc0000000 and not flags & 0x20000000, 'buffer section must be readable/writable and non-executable')
    relative = rva-start
    require(relative+TRACE_BYTES <= raw_size, 'BSS buffer was not fully materialized')
    offset = raw+relative
    expected = (MAGIC, VERSION, HEADER_BYTES, ROW_BYTES, CAPACITY)+(0,)*11
    require(struct.unpack_from('<16I', data, offset) == expected, 'invalid ABI/default enabled/header')
    require(not any(data[offset+HEADER_BYTES:offset+TRACE_BYTES]), 'rows must start zeroed')
    return dict(version=VERSION, magic=MAGIC, rva=rva, preferredVA=symbol_va,
                headerBytes=HEADER_BYTES, rowBytes=ROW_BYTES, capacity=CAPACITY,
                bytes=TRACE_BYTES, fileOffset=offset, section=name,
                enabledByDefault=False, storageVerified=True)
