"""B420: stop the ranked-player membership scan at the first match."""

RVA = 0x000D8D24
BEFORE = bytes.fromhex('3970087502b2018b003bc175f384d20f85e0000000')
# The original hit path changes only DL, then scans the remaining links.
# Keep DL=1 and enter its existing outer-loop tail. That tail overwrites EAX
# and arithmetic flags before using them; the no-match and empty paths stay native.
AFTER = bytes.fromhex('39700874088b003bc175f5eb08b201e9e100000090')


def apply(data, pe):
    offset = pe.get_offset_from_rva(RVA)
    if bytes(data[offset:offset + len(BEFORE)]) != BEFORE:
        raise ValueError('B420 ranked-player membership instructions changed')
    data[offset:offset + len(BEFORE)] = AFTER
    return [dict(Group='ai-enhancement', Offset=offset,
                 Before=BEFORE.hex(), After=AFTER.hex())]
