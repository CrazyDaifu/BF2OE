"""Four independent canonical weapon-action patches; no file IO/build on import."""
import struct

THUNK_SYMBOL = 'PersistentWeaponCrosshairSetter'
THUNK_BYTES = bytes.fromhex('c6810401000000c20400')
STATIC_PATCHES = (
    ('force-recoil-return', 0x5171AF, '8a00', 'b001'),
)
# Keep these dispatchers linked with either global setting; an individual
# weapon INI can select the other path when the game loads that weapon.
FIRE_GATES = (
    ('sprint-fire', 0x5A79AC, '0f8413feffff', 'SprintFireGateHook', 0xe9),
    ('jump-fire', 0x5AEA8F, '8983d4030000', 'JumpFireWeaponHook', 0xe8),
)
HUD_GROUP = 'persistent-weapon-crosshair'
HUD_SLOT = 0x9064C8
HUD_ORIGINAL = 0x4B19F0

def apply_weapon_action_patches(data, pe, symbols, owned_sites):
    """Validate every site before any write; reuse the existing slot relocation.

    Called by assemble.py after payload placement. The normal template hash and
    catalog projection remain authoritative; this does not admit unknown EXEs.
    """
    base = pe.OPTIONAL_HEADER.ImageBase
    if base != 0x400000:
        raise ValueError('Weapon action canonical ImageBase mismatch')
    def raw(va, size, executable=False):
        rva = va-base
        sections = [s for s in pe.sections if s.VirtualAddress <= rva and
                    rva+size <= s.VirtualAddress+s.SizeOfRawData]
        if len(sections) != 1:
            raise ValueError('Weapon action site has no complete raw section')
        section = sections[0]
        if executable and not section.Characteristics & 0x20000000:
            raise ValueError('Weapon HUD thunk must be executable')
        off = section.PointerToRawData+rva-section.VirtualAddress
        if off < 0 or off+size > len(data) or pe.get_offset_from_rva(rva) != off or pe.get_offset_from_rva(rva+size-1) != off+size-1:
            raise ValueError('Weapon action raw mapping mismatch')
        return off
    target = symbols.get(THUNK_SYMBOL)
    if type(target) is not int:
        raise ValueError('Missing weapon HUD thunk export')
    thunk = raw(target, len(THUNK_BYTES), executable=True)
    if bytes(data[thunk:thunk+len(THUNK_BYTES)]) != THUNK_BYTES:
        raise ValueError('Weapon HUD thunk must match the exact 10-byte ABI leaf')
    entries = list(STATIC_PATCHES)
    for group, va, before, symbol, opcode in FIRE_GATES:
        destination = symbols.get(symbol)
        if type(destination) is not int:
            raise ValueError('Missing weapon fire dispatcher: ' + symbol)
        size = len(bytes.fromhex(before))
        raw(va, size, executable=True)
        raw(destination, 1, executable=True)
        rva = va-base
        if any(rva <= e.rva < rva+size and e.type
               for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries):
            raise ValueError('Weapon fire dispatch would overwrite a relocation: ' + group)
        redirected = bytes([opcode])+struct.pack('<i', destination-va-5)+b'\x90'*(size-5)
        entries.append((group, va, before, redirected.hex()))
    entries.append((HUD_GROUP, HUD_SLOT, struct.pack('<I', HUD_ORIGINAL).hex(),
                    struct.pack('<I', target).hex()))
    patches = []
    for group, va, before_hex, after_hex in entries:
        before, after = bytes.fromhex(before_hex), bytes.fromhex(after_hex)
        off = raw(va, len(before))
        if bytes(data[off:off+len(before)]) != before:
            raise ValueError('Weapon action original window mismatch: '+group)
        for site in owned_sites:
            if max(off, site['Offset']) < min(off+len(before), site['Offset']+site['Length']):
                if (site['Group'], site['Offset'], site['Length']) != (group, off, len(before)):
                    raise ValueError('Weapon action ownership collision: '+group)
        patches.append(dict(Group=group, Offset=off, Before=before.hex(), After=after.hex()))
    relocations = [e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries
                   if e.rva == HUD_SLOT-base and e.type == 3]
    if len(relocations) != 1:
        raise ValueError('Weapon HUD setter slot needs its one existing HIGHLOW relocation')
    for patch in patches:
        off = patch['Offset']; after = bytes.fromhex(patch['After'])
        data[off:off+len(after)] = after
    return patches
