"""B420 complete soldier sphere-probe batch measurement, opt-in at capture time."""
import struct

SITES = (
    (0x2EE818, bytes.fromhex('eb068d9b00000000'), 'CollisionBatchMetricsBeginHook'),
    (0x2EE9B1, bytes.fromhex('c745f800000000'), 'CollisionBatchMetricsEndHook'),
    (0x30C402, bytes.fromhex('8b4f0485c9'), 'CollisionCandidateMetricsExitHook'),
    (0x30C3AE, bytes.fromhex('e87d21fdff'), 'OrderedBotRoot'),
)


def apply(data, pe, symbols):
    staged = []
    for rva, before, name in SITES:
        offset = pe.get_offset_from_rva(rva)
        if bytes(data[offset:offset+len(before)]) != before:
            raise ValueError('B420 collision batch seam changed: '+name)
        target = symbols[name]
        source = pe.OPTIONAL_HEADER.ImageBase+rva
        # Preserve CALL at collectAll's root test, including its native return address.
        opcode = b'\xe8' if name=='OrderedBotRoot' else b'\xe9'
        after = opcode+struct.pack('<i', target-source-5)+b'\x90'*(len(before)-5)
        staged.append((offset, before, after))
    # Validate all original sites before mutating any of them. The displaced
    # instructions have no absolute operand/HIGHLOW relocation ownership.
    for offset, before, after in staged:
        data[offset:offset+len(before)] = after
    return [dict(Group='ai-enhancement', Offset=offset, Before=before.hex(), After=after.hex())
            for offset, before, after in staged]
