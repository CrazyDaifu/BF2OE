"""B420: private boolean player query without the temporary std::list."""
import struct

RVA = 0x2020C0
BEFORE = bytes.fromhex('558bec83ec0c')
PREDICATE_BYTES = bytes.fromhex(
    '558bec83ec0c568d4df4e8a1e1e5ff8b4d088d55f48945f8c745fc00000000'
    'e86cffffff8b75fc8d4df4e811e2e5ff85f60f95c05e8be55dc20400')
SHARED_RVA = 0x202050
SHARED_BYTES = bytes.fromhex(
    '558bec51568bf18b0d10c491008b0657518bce8bfaff500c85c074248b108bc8'
    'ff521085c08945fc74168b108bc8ff526884c0740b8d45fc508bcfe86099ecff'
    '8b168bceff92ec0000008bf085f674108bd78bcee8a7ffffff8b762c85f675f0'
    '5f5e8be55dc3')


def apply(data,pe,symbols):
    offset=pe.get_offset_from_rva(RVA)
    if bytes(data[offset:offset+len(PREDICATE_BYTES)])!=PREDICATE_BYTES:
        raise ValueError('B420 player presence predicate changed')
    shared=pe.get_offset_from_rva(SHARED_RVA)
    if bytes(data[shared:shared+len(SHARED_BYTES)])!=SHARED_BYTES:
        raise ValueError('B420 shared player collector changed')
    target=symbols['PlayerPresencePredicate']
    source=pe.OPTIONAL_HEADER.ImageBase+RVA
    after=b'\xe9'+struct.pack('<i',target-source-5)+b'\x90'
    data[offset:offset+len(BEFORE)]=after
    return [dict(Group='ai-enhancement',Offset=offset,
                 Before=BEFORE.hex(),After=after.hex())]
