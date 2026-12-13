"""Bounded native updater aggregates. No scheduling or resource-state authority.

Code and counters live in the permanent AIDLL image, never a lane mailbox.
One try-lock, sixteen stack/TID contexts, integer-only observation, no waits.
Counters cover one AIDLL module residency while either lane is active; unloading
the module resets them. Compare only within one native generation. Tick contains
the updaters: their elapsed totals must never be added together as CPU time.
"""
import runpy
import struct
from pathlib import Path

Code = runpy.run_path(str(Path(__file__).resolve().parent.parent /
    'ai-numeric-shadow-20261021/payload.py'))['Code']
MAGIC = b'AIUPD001'
VERSION, HEADER, RECORD, RECORDS, CONTEXTS, CONTEXT_SIZE = 1, 64, 80, 7, 16, 32
SNAPSHOT_SIZE = HEADER + RECORD * RECORDS
CONTEXT_OFFSET = SNAPSHOT_SIZE
SIZE = CONTEXT_OFFSET + CONTEXTS * CONTEXT_SIZE
DATA_OFFSET = 0x100
BUCKETS = ('tick_all', 'local_budget', 'local_sync', 'local_other',
           'cluster_budget', 'cluster_sync', 'cluster_other')
FIELDS = ('calls', 'completed', 'emptyCalls', 'emptyCompleted', 'queueSum',
          'elapsedTsc', 'maxElapsedTsc', 'emptyElapsedTsc', 'crossAux', 'backwards')
FUNCTIONS = (
    dict(name='tick', entry=0x4C5A0, entry_bytes='83ec0c568b35500e1610',
         exit=0x4C610, exit_bytes='5f5e83c40c', bucket=0, budget=(), sync=()),
    dict(name='local', entry=0x4B900, entry_bytes='558bec83e4f8',
         exit=0x4B9FF, exit_bytes='5f5e5b8be5', bucket=1,
         budget=(0x4C610,), sync=(0x4BE05, 0x4C0A6, 0x4C481)),
    dict(name='cluster', entry=0x4BA10, entry_bytes='558bec83e4f8',
         exit=0x4BB0F, exit_bytes='5f5e5b8be5', bucket=4,
         budget=(0x4C5F7,), sync=(0x4BEB6, 0x4C276)),
)


def initial_data():
    data = bytearray(SIZE)
    struct.pack_into('<8sII', data, 0, MAGIC, VERSION, SNAPSHOT_SIZE)
    return data


def _inc64(c, reg, disp):
    c.emit('83' + f'{0x80 | reg:02x}'); c.u32(disp); c.emit('01')
    c.emit('83' + f'{0x90 | reg:02x}'); c.u32(disp + 4); c.emit('00')


def hook(offset, function, ending, image_base, data_rva):
    """PUSHAD layout is EDI,ESI,EBP,ESP,EBX,EDX,ECX,EAX,flags.

    The original native ESP is the context key; native EBP reconstructs it at
    updater exit. Every path balances its own stack before replaying bytes.
    """
    c = Code(offset)
    c.emit('9c6089e5e8000000005e81ee'); c.u32(offset + 9)  # ESI=image base
    c.emit('8d9e'); c.u32(data_rva + DATA_OFFSET)  # EBX=permanent statistics
    # Any omitted boundary invalidates live spans before another boundary may
    # consume them. Otherwise a missed entry could adopt a prior same-stack
    # context. This flag is independent of the try-lock: a losing thread must
    # still publish the omission while another observer owns the records.
    c.emit('83be'); c.u32(data_rva + 20); c.emit('00')
    c.branch('0f85', 'enabled')
    c.emit('83be'); c.u32(data_rva + 24); c.emit('00')
    c.branch('0f84', 'invalidate')
    c.label('enabled')
    # Try once; contention is visible, never a game-thread spin.
    c.emit('31c0ba01000000f00fb15314'); c.branch('0f84', 'locked')
    c.emit('f0ff4318'); c.branch('e9', 'invalidate')
    c.label('locked'); c.emit('ff4310')
    # One atomic exchange claims pending invalidation. A concurrent omission
    # after this exchange remains pending for the next boundary; never erase
    # it with a plain store after clearing contexts. No waiting or retry.
    c.emit('837b2800'); c.branch('0f84', 'contexts_current')
    c.emit('31c087432885c0'); c.branch('0f84', 'contexts_current')
    c.emit('8d83'); c.u32(CONTEXT_OFFSET)
    c.emit('b9'); c.u32(CONTEXTS)
    c.label('invalidate_context'); c.emit('833800'); c.branch('0f84', 'invalid_context_empty')
    c.emit('ff432cc70000000000')
    c.label('invalid_context_empty'); c.emit('83c02049'); c.branch('0f85', 'invalidate_context')
    c.label('contexts_current')
    if ending and function['name'] != 'tick':
        c.emit('8b7d0883c704')  # saved native EBP + return DWORD
    else:
        c.emit('8d7d' + ('38' if ending else '24'))  # tick exit ESP+20
    if not ending:
        c.emit('8b0789c229f2')  # EDX=caller RVA
        if function['name'] == 'tick':
            c.emit('31c9')
        else:
            c.emit('b9'); c.u32(function['bucket'] + 2)
            for target in function['budget']:
                c.emit('81fa'); c.u32(target); c.branch('0f84', 'budget')
            for target in function['sync']:
                c.emit('81fa'); c.u32(target); c.branch('0f84', 'sync')
            c.branch('e9', 'classified')
            c.label('budget'); c.emit('b9'); c.u32(function['bucket']); c.branch('e9', 'classified')
            c.label('sync'); c.emit('b9'); c.u32(function['bucket'] + 1)
            c.label('classified')
        c.emit('6bc9508d740b40')  # ESI=&record[bucket]
        c.emit('8b4518')  # EAX=original ECX
        if function['name'] == 'tick':
            c.emit('8b50348b52248b4038035024')
        else:
            c.emit('8b5024')
        _inc64(c, 6, 0)
        c.emit('01562083562400')  # queueSum += unsigned queue count
        c.emit('85d2'); c.branch('0f85', 'not_empty')
        _inc64(c, 6, 16)
        c.label('not_empty')
        c.emit('52')  # retain this single native queue-count observation
        # Context allocation/replacement: an exception may have abandoned an
        # older call at the same TID/stack/function. Reuse only that exact key.
        c.emit('8d83'); c.u32(CONTEXT_OFFSET)
        c.emit('b9'); c.u32(CONTEXTS)
        c.label('find_context'); c.emit('833800'); c.branch('0f84', 'context')
        c.emit('3938'); c.branch('0f85', 'next_context')
        c.emit('83781c'); c.emit(f'{function["bucket"]:02x}')
        c.branch('0f85', 'next_context')
        c.emit('648b1524000000395004'); c.branch('0f84', 'replace')
        c.label('next_context'); c.emit('83c02049'); c.branch('0f85', 'find_context')
        c.emit('5aff431c'); c.branch('e9', 'unlock')
        c.label('replace'); c.emit('ff4324')
        c.label('context'); c.emit('8938648b1524000000895004')
        c.emit('89f229da895008')  # record offset, no external pointers
        c.emit('5a85d20f94c20fb6d289500c')
        c.emit('c7401c'); c.u32(function['bucket'])
        c.emit('89c70f01f90faee8894710895714894f18')
    else:
        c.emit('8db3'); c.u32(CONTEXT_OFFSET)
        c.emit('b9'); c.u32(CONTEXTS)
        c.label('find_context'); c.emit('393e'); c.branch('0f85', 'next_context')
        c.emit('837e1c'); c.emit(f'{function["bucket"]:02x}')
        c.branch('0f85', 'next_context')
        c.emit('64a124000000394604'); c.branch('0f84', 'context')
        c.label('next_context'); c.emit('83c62049'); c.branch('0f85', 'find_context')
        c.emit('ff4320'); c.branch('e9', 'unlock')
        c.label('context'); c.emit('89f78b770801de')  # EDI=context, ESI=record
        _inc64(c, 6, 8)
        c.emit('837f0c00'); c.branch('0f84', 'nonempty_completed')
        _inc64(c, 6, 24)
        c.label('nonempty_completed')
        c.emit('0f01f90faee83b4f18'); c.branch('0f85', 'cross_aux')
        c.emit('2b47101b5714'); c.branch('0f82', 'backwards')
        c.emit('01462811562c3b5634'); c.branch('0f87', 'new_max')
        c.branch('0f82', 'after_max'); c.emit('3b4630'); c.branch('0f86', 'after_max')
        c.label('new_max'); c.emit('894630895634')
        c.label('after_max'); c.emit('837f0c00'); c.branch('0f84', 'finished')
        c.emit('01463811563c'); c.branch('e9', 'finished')
        c.label('cross_aux'); _inc64(c, 6, 64); c.branch('e9', 'finished')
        c.label('backwards'); _inc64(c, 6, 72)
        c.label('finished'); c.emit('c70700000000')
    c.label('unlock'); c.emit('ff4310c7431400000000')
    c.branch('e9', 'restore')
    c.label('invalidate'); c.emit('f0834b2801')  # LOCK OR invalidationPending,1
    c.label('restore'); c.emit('619d')
    replay_at = offset + len(c.data)
    original = bytes.fromhex(function['exit_bytes' if ending else 'entry_bytes'])
    c.data.extend(original)
    rva = function['exit' if ending else 'entry']
    c.branch('e9', image_base + rva + len(original))
    relocations = [replay_at + 6] if function['name'] == 'tick' and not ending else []
    return bytes(c.finish(image_base)), relocations


def build(code_rva, data_rva, image_base):
    code = bytearray()
    windows, relocations = [], []
    for function in FUNCTIONS:
        for ending in (False, True):
            offset = code_rva + len(code)
            body, relocs = hook(offset, function, ending, image_base, data_rva)
            relocations.extend(relocs)
            original = bytes.fromhex(function['exit_bytes' if ending else 'entry_bytes'])
            rva = function['exit' if ending else 'entry']
            windows.append(dict(name=function['name'] + ('_exit' if ending else '_entry'),
                rva=rva, original_hex=original.hex(), target_rva=offset,
                original_relocations=[rva + 6] if function['name'] == 'tick' and not ending else []))
            code.extend(body)
            code.extend(bytes((-len(code)) % 16))
    return bytes(code), initial_data(), windows, relocations


def decode(data):
    if len(data) != SNAPSHOT_SIZE or struct.unpack_from('<8sII', data) != (MAGIC, VERSION, SNAPSHOT_SIZE):
        raise ValueError('native updater aggregate identity/size')
    sequence, locked = struct.unpack_from('<II', data, 16)
    if sequence & 1 or locked:
        raise ValueError('native updater aggregate is being updated')
    result = dict(schema='native-updater-aggregate-v1', sequence=sequence,
        scope='module-residency while either async lane is active; reset on unload; compare only within one native generation; overlapping elapsed TSC, not CPU',
        lockDrops=struct.unpack_from('<I', data, 24)[0],
        contextDrops=struct.unpack_from('<I', data, 28)[0],
        orphanExits=struct.unpack_from('<I', data, 32)[0],
        replacedContexts=struct.unpack_from('<I', data, 36)[0])
    result['invalidationPending'] = bool(struct.unpack_from('<I', data, 40)[0])
    result['invalidatedContexts'] = struct.unpack_from('<I', data, 44)[0]
    result['buckets'] = {name: dict(zip(FIELDS, struct.unpack_from('<10Q', data, HEADER + i * RECORD)))
                         for i, name in enumerate(BUCKETS)}
    return result


class UpdaterTiming:
    """Only called by the existing low-frequency telemetry producer."""
    def __init__(self, reader, module, metadata):
        if metadata.get('schema') != 'native-updater-aggregate-v1' or metadata.get('snapshot_size') != SNAPSHOT_SIZE:
            raise ValueError('native updater manifest')
        self.reader, self.address = reader, module + metadata['data_rva']
        self.module = module
        self.last = None

    def sample(self):
        # At most two reads; no retries/spin and no effect on original runtime.
        try:
            data = self.reader.read(self.address, SNAPSHOT_SIZE)
            value = decode(data)
            value['moduleBase'] = self.module
            if self.reader.read(self.address + 16, 8) != data[16:24]:
                return dict(schema='native-updater-aggregate-v1', moduleBase=self.module,
                            unavailable='concurrent_update', last=self.last)
            self.last = value
            return value
        except Exception as error:
            return dict(schema='native-updater-aggregate-v1', moduleBase=self.module,
                        unavailable=type(error).__name__, last=self.last)
