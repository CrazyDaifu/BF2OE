"""Injected-reader diagnostic core. No process access or runtime profile selection.

The caller must establish loaded identity and profile gates before runtime use.
Source keys represent observed pointer chains, never native generations/lifetimes.
"""
from dataclasses import dataclass
import math
import struct
import time


@dataclass(frozen=True)
class Layout:
    exe_base: int
    exe_size: int
    aidll_base: int
    manager_global_rva: int = 0x160F0C
    manager_vtable_rva: int = 0x13EFD0
    botmain_vtable_rva: int = 0x13D1B0
    player_vtable_rva: int = 0x4AC530
    position_getter_rva: int = 0x31DB10


def _read_frame(reader, layout, *, epoch, sequence, scope='fixture', identity=None,
                profile_gates_passed=False, clock=time.monotonic_ns, raw_mode=False):
    """Read one bounded observation. Bad rows are rejected; roster changes abort.

    Layout is supplied by a trusted upper layer, not a supported-profile claim.
    This module does not open processes or approve any binary, including EXE2907.
    """
    allowed = ('runtime_raw_spatial_observation',) if raw_mode else ('fixture', 'runtime_external_observation')
    if scope not in allowed:
        raise ValueError('unsupported observation scope')
    if scope != 'fixture' and (not profile_gates_passed or not identity):
        raise ValueError('runtime requires upper-layer identity/profile gates')
    if any(type(v) is not int or not 1 <= v <= 0xFFFFFFFF for v in (epoch, sequence)):
        raise ValueError('invalid batch identity')

    def read(address, size):
        if (type(address) is not int or type(size) is not int or
                not 0 < size <= 4096 or not 0x10000 <= address <= 0xFFFFFFFF-size):
            raise ValueError('invalid bounded read')
        data = reader.read(address, size)
        if not isinstance(data, bytes) or len(data) != size:
            raise ValueError('unreadable field')
        return data

    def u32(address):
        return struct.unpack('<I', read(address, 4))[0]

    started = clock()
    global_address = layout.aidll_base + layout.manager_global_rva
    manager = u32(global_address)
    if not manager or u32(manager) != layout.aidll_base + layout.manager_vtable_rva:
        raise ValueError('manager unavailable or mismatched')
    bounds = read(manager + 0x24, 8)
    begin, end = struct.unpack('<II', bounds)
    if not begin or end < begin or (end-begin) % 4 or begin % 4:
        raise ValueError('invalid roster bounds')
    count = (end-begin)//4
    if not 1 <= count <= 256:
        raise ValueError('roster count outside capacity')
    slots = read(begin, count*4)
    entities, rejected = [], {}
    for slot in range(count):
        holder = struct.unpack_from('<I', slots, slot*4)[0]
        if not holder:
            continue
        try:
            bot = u32(holder)
            bot_vptr = layout.aidll_base + layout.botmain_vtable_rva
            if u32(bot) != bot_vptr:
                raise ValueError('botmain mismatch')
            adapter = u32(bot+0xB0)
            player = u32(adapter+4)
            player_vptr = layout.exe_base + layout.player_vtable_rva
            if u32(player) != player_vptr:
                raise ValueError('player mismatch')
            index, team = u32(player+0xB8), u32(player+0xD8)
            if not raw_mode and team not in (1, 2):
                raise ValueError('unsupported team')
            controlled = u32(player+0x80)
            owner = u32(controlled+4)
            entity_head = read(owner, 8)
            vptr, flags = struct.unpack('<II', entity_head)
            if (not layout.exe_base <= vptr < layout.exe_base+layout.exe_size
                    or vptr % 4 or flags & 0x20 or flags & 0x00088000 == 0x00080000):
                raise ValueError('position cache unavailable')
            getter = struct.pack('<I', layout.exe_base+layout.position_getter_rva)
            if read(vptr+0x68, 4) != getter:
                raise ValueError('position getter mismatch')
            position = read(owner+0xB8, 12)
            xyz = struct.unpack('<fff', position)
            if any(not math.isfinite(v) or abs(v) > 1e6 for v in xyz):
                raise ValueError('invalid position')
            # Recheck only this minimal chain, not plan/order/Fire/A0 state.
            stable = (u32(global_address) == manager and read(manager+0x24, 8) == bounds
                      and u32(begin+slot*4) == holder
                      and u32(holder) == bot and u32(bot) == bot_vptr
                      and u32(bot+0xB0) == adapter and u32(adapter+4) == player
                      and u32(player) == player_vptr and u32(player+0xB8) == index
                      and u32(player+0xD8) == team and u32(player+0x80) == controlled
                      and u32(controlled+4) == owner and read(owner, 8) == entity_head
                      and read(vptr+0x68, 4) == getter and read(owner+0xB8, 12) == position)
            if not stable:
                raise ValueError('identity or position changed')
            key = f'{bot:08X}|{adapter:08X}|{player:08X}|{index}|{controlled:08X}|{owner:08X}'
            row = {'source_key': key, 'sample_valid': True, 'position_xyz': list(xyz)}
            if raw_mode:
                row.update(player_index_raw=index, team_raw=team,
                           host_chain={'roster_ordinal': slot, 'roster_holder': holder,
                                       'botmain': bot, 'adapter': adapter, 'player': player,
                                       'controlled_holder': controlled, 'controlled_owner': owner})
            else:
                row['team'] = team
            entities.append(row)
        except ValueError as error:
            reason = str(error)
            rejected[reason] = rejected.get(reason, 0)+1
    if (u32(global_address) != manager or
            u32(manager) != layout.aidll_base+layout.manager_vtable_rva or
            read(manager+0x24, 8) != bounds or read(begin, count*4) != slots):
        raise ValueError('roster changed during capture')
    ended = clock()
    if type(started) is not int or type(ended) is not int or not 0 <= started <= ended <= 2**63-1:
        raise ValueError('invalid capture clock')
    return {'scope': scope, 'capture_epoch': epoch, 'sequence': sequence,
            'capture_start_ns': started, 'capture_end_ns': ended,
            'roster_stable': True, 'identity': identity,
            'profile_gates_passed': profile_gates_passed,
            'entities': entities, 'producer_rejected': rejected,
            'native_lifetime_confirmed': False, 'engine_apply_allowed': False}


def read_frame(reader, layout, *, epoch, sequence, scope='fixture', identity=None,
               profile_gates_passed=False, clock=time.monotonic_ns):
    """Legacy fixture/historical-profile API; does not approve a current profile."""
    return _read_frame(reader, layout, epoch=epoch, sequence=sequence, scope=scope,
                       identity=identity, profile_gates_passed=profile_gates_passed, clock=clock)


def read_raw_frame(reader, layout, *, epoch, sequence, identity,
                   profile_gates_passed=False, clock=time.monotonic_ns):
    """Current-profile raw offsets; upper layer must verify exact/live identity.

    No team/index meaning is inferred. Roster and controlled holders are separate.
    """
    return _read_frame(reader, layout, epoch=epoch, sequence=sequence,
                       scope='runtime_raw_spatial_observation', identity=identity,
                       profile_gates_passed=profile_gates_passed, clock=clock, raw_mode=True)
