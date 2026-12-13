"""Isolated bulk read-only producer. No process access or profile selection.

The caller must establish loaded identity and profile gates before runtime use.
Source keys represent observed pointer chains, never native generations/lifetimes.
"""
import math
import struct
import time
from minimal_producer import Layout

# These spans include opaque padding; only the original requested fields are decoded.
PLAYER_SPAN = (0, 0xDC)
OWNER_SPAN = (0, 0xC4)
PLAYER_FIELDS = ((0, 4), (0xB8, 4), (0xD8, 4), (0x80, 4))
OWNER_FIELDS = ((0, 8), (0xB8, 12))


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

    metrics = dict(calls=0, requested_bytes=0, returned_bytes=0,
                   bulk_attempts=0, bulk_successes=0, fallback_groups=0)

    def read(address, size):
        if (type(address) is not int or type(size) is not int or
                not 0 < size <= 4096 or not 0x10000 <= address <= 0xFFFFFFFF-size):
            raise ValueError('invalid bounded read')
        metrics['calls'] += 1
        metrics['requested_bytes'] += size
        data = reader.read(address, size)
        if not isinstance(data, bytes) or len(data) != size:
            raise ValueError('unreadable field')
        metrics['returned_bytes'] += size
        return data

    def u32(address):
        return struct.unpack('<I', read(address, 4))[0]

    def fields(address, span, requested):
        metrics['bulk_attempts'] += 1
        try:
            block = read(address+span[0], span[1]-span[0])
        except ValueError as error:
            if str(error) != 'unreadable field':
                raise
            # A wider span can encounter an unreadable opaque gap. Do not turn
            # that into a missing row if every original field is still readable.
            metrics['fallback_groups'] += 1
            return tuple(read(address+offset, size) for offset, size in requested)
        metrics['bulk_successes'] += 1
        return tuple(block[offset-span[0]:offset-span[0]+size]
                     for offset, size in requested)

    def player_fields(address):
        return tuple(struct.unpack('<I', data)[0]
                     for data in fields(address, PLAYER_SPAN, PLAYER_FIELDS))

    def owner_fields(address):
        return fields(address, OWNER_SPAN, OWNER_FIELDS)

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
            observed_player_vptr, index, team, controlled = player_fields(player)
            if observed_player_vptr != player_vptr:
                raise ValueError('player mismatch')
            if not raw_mode and team not in (1, 2):
                raise ValueError('unsupported team')
            owner = u32(controlled+4)
            entity_head, position = owner_fields(owner)
            vptr, flags = struct.unpack('<II', entity_head)
            if (not layout.exe_base <= vptr < layout.exe_base+layout.exe_size
                    or vptr % 4 or flags & 0x20 or flags & 0x00088000 == 0x00080000):
                raise ValueError('position cache unavailable')
            getter = struct.pack('<I', layout.exe_base+layout.position_getter_rva)
            if read(vptr+0x68, 4) != getter:
                raise ValueError('position getter mismatch')
            xyz = struct.unpack('<fff', position)
            if any(not math.isfinite(v) or abs(v) > 1e6 for v in xyz):
                raise ValueError('invalid position')
            # Recheck only this minimal chain, not plan/order/Fire/A0 state.
            def recheck():
                if not (u32(global_address) == manager and read(manager+0x24, 8) == bounds
                        and u32(begin+slot*4) == holder and u32(holder) == bot
                        and u32(bot) == bot_vptr and u32(bot+0xB0) == adapter
                        and u32(adapter+4) == player):
                    return False
                if player_fields(player) != (player_vptr, index, team, controlled):
                    return False
                if u32(controlled+4) != owner:
                    return False
                current_head, current_position = owner_fields(owner)
                return (current_head == entity_head
                        and read(vptr+0x68, 4) == getter
                        and current_position == position)
            stable = recheck()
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
            'native_lifetime_confirmed': False, 'engine_apply_allowed': False,
            'bulk_read_metrics': metrics}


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
