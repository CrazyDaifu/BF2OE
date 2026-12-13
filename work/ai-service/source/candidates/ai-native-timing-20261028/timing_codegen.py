"""Additive timing in the existing advance events; never work/retirement proof.

kind3 w13 is TAG | path(1 native, 2 pending, 3 adopted) | MIGRATED.
kind3 w14/15 is dispatch TSC. kind3/4 timestamp/AUX is sampled after the
existing active/stack gates and before FXSAVE. The native continuation span
includes fixed bridge instructions and descheduling; it is not CPU cycles.
"""
TAG, MIGRATED = 0xA17E0100, 0x80
HELPER, HELPER_LIMIT = 0x1900, 0x1A00
CAPACITY, EVENTS = 32768, 0x10000


def start(c):
    # Stack probe already succeeded. FXSAVE ends at/below ESI-17; the 16B
    # above it are private scratch. ESI-4 remains the unchanged skip flag.
    c.emit('0f01f90faee88946f48956f0894ef8')


def timestamp(c):
    c.emit('8b46f48943088b46f089430c8b46f8894358')


def begin(c):
    # The existing reservation is not committed until finish, so no reader
    # can observe an incomplete path or dispatch timestamp.
    c.emit('c74374');c.u32(TAG|1)


def mark_adopt(c):
    # EDI is the raw ticket; only EAX was masked by the original logger.
    c.emit('5089f825');c.u32(CAPACITY-1)
    c.emit('c1e00601e805');c.u32(EVENTS)
    c.emit('c74074');c.u32(TAG|3);c.emit('58')


def finish(c,allocation):
    c.branch('e8',allocation+HELPER)


def _helper(c):
    c.emit('89fb81e3');c.u32(CAPACITY-1)
    c.emit('c1e30601eb81c3');c.u32(EVENTS)
    c.emit('837efc01');c.branch('0f85','timing_native')
    c.emit('817b74');c.u32(TAG|3);c.branch('0f84','timing_classified')
    c.emit('c74374');c.u32(TAG|2);c.branch('e9','timing_classified')
    c.label('timing_native');c.emit('c74374');c.u32(TAG|1)
    c.label('timing_classified');c.emit('0f01f90faee889437889537c3b4ef8')
    c.branch('0f84','timing_same_aux');c.emit('834b7480')
    c.label('timing_same_aux');c.emit('8d470189038d4702894340c3')


def write(out,allocation,Code,*,mode_offset,capacity,events):
    assert capacity==CAPACITY and events==EVENTS
    assert mode_offset+32<=HELPER and HELPER_LIMIT<=0x2000
    assert out[HELPER:HELPER_LIMIT]==bytes(HELPER_LIMIT-HELPER)
    c=Code(HELPER);_helper(c);blob=c.finish(allocation)
    assert len(blob)<=HELPER_LIMIT-HELPER
    out[HELPER:HELPER+len(blob)]=blob
