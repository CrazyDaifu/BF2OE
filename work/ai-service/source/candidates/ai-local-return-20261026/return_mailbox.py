"""RNT1 command and shared full/compact header verification. No process writes.

A disconnected result or measured packet-capacity failure is eligible. This transfers
ownership; it makes no claim about native path existence or material freshness.
"""
import math
import struct
import runpy
from pathlib import Path
ABI=runpy.run_path(str(Path(__file__).with_name('return_codegen.py')))
# Same selected mailbox capacity contract; no separate return-cause whitelist.
_COMPONENTS=runpy.run_path(str(Path(__file__).resolve().parent.parent/'ai-joint-cancel-race-20261024/runtime_components.py'))
_CAPACITY=runpy.run_path(str(_COMPONENTS['path']('local','mailbox')))
IDENTITY=dict(cookie=4,resource=8,tid=12,ready_sequence=16,owner=20,manager=24,
              start_pointer=0x54,goal_pointer=0x58)
REASONS={ABI['ACCEPTED']:'native_returned',ABI['DUPLICATE']:'native_return_already_done',
         ABI['REJECTED']:'native_return_rejected',10:'released_before_return',11:'generation_retired'}
STALE_TERMINAL_REASONS=frozenset(('goal_material_reopened_or_changed','goal_cost_reopened_or_changed'))

def pack(request,answer,*,capacity=None):
    if not isinstance(request,dict) or not isinstance(answer,dict):
        raise ValueError('native return request/reply must be records')
    try:return _pack(request,answer,capacity)
    except (KeyError,TypeError,AttributeError,OverflowError) as exc:
        raise ValueError('native return incomplete or invalid request binding') from exc

def pack_stale_terminal(request,answer,reason):
    """Return a stale negative-goal certificate to the owner for native recomputation."""
    if reason not in STALE_TERMINAL_REASONS:
        raise ValueError('native return stale-terminal reason is not recognized')
    if (answer.get('status')!='negative_goal' or answer.get('terminal_reason')!='negative_goal'
            or answer.get('terminal_polygon')!=request.get('goal')
            or answer.get('polygon_path')!=[] or answer.get('portal_steps')!=[]):
        raise ValueError('stale-terminal native return requires a pathless negative-goal certificate')
    if request.get('start')==request.get('goal') or request.get('config2c') or request.get('config30'):
        raise ValueError('stale-terminal native return is outside the terminal request domain')
    for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
        if key not in answer or answer[key]!=request.get(key):
            raise ValueError('stale-terminal worker echo mismatch: '+key)
    bits=answer.get('goal_cost_bits');material=answer.get('goal_material')
    if (type(bits) is not int or not 0<=bits<=0xFFFFFFFF
            or type(material) is not int or not 0<=material<=255):
        raise ValueError('stale-terminal certificate material/cost bounds')
    value=struct.unpack('<f',struct.pack('<I',bits))[0]
    if not math.isfinite(value) or not value<0 or answer.get('cost')!=value:
        raise ValueError('stale-terminal certificate cost is not finite and negative')
    # The existing RNT1 ABI only accepts a disconnected return or a measured
    # path-capacity failure. This checked translation reuses that ABI while
    # keeping stale terminal eligibility explicit at the host boundary.
    fallback=dict(answer,status='disconnected')
    return pack(request,fallback)

def _pack(request,answer,capacity):
    if type(request['request_id']) is not int or request['request_id']<=0:
        raise ValueError('native return request id')
    if capacity is None:
        if answer.get('status')!='disconnected' or answer.get('polygon_path') or answer.get('portal_steps'):
            raise ValueError('native return requires disconnected with no path')
    elif (answer.get('status')!='found' or len(answer.get('polygon_path',()))<2
            or not _CAPACITY['validate_capacity_evidence'](capacity,len(answer['polygon_path']))):
        raise ValueError('native return requires measured packet-capacity failure')
    if not request.get('async_held') or request.get('canceled') or request.get('retired'):
        raise ValueError('native return requires active held generation')
    for key in ('request_id','generation','start','goal'):
        if key in answer and answer[key]!=request[key]:raise ValueError('native return worker echo '+key)
    registration=request['pending_registration'];g=registration['generation'];ready=request['ready_event']
    if registration.get('held') is not True or g['eligible']!=1:
        raise ValueError('native return registration is not held eligible')
    expected=dict(resource=request['resource'],tid=ready['tid'],ready_sequence=ready['sequence'],
                  owner=request['input_event']['w1'],manager=request['input_event']['w2'])
    if any(g[k]!=v for k,v in expected.items()):raise ValueError('native return generation binding')
    values={k:g[k] for k in IDENTITY if k!='cookie'}
    values['cookie']=(request['request_id']&0xffffffff) or 1
    packet=bytearray(65536);struct.pack_into('<I',packet,0,1)
    for key,offset in IDENTITY.items():
        value=values[key]
        if type(value) is not int or not 0<value<=0xffffffff:raise ValueError('native return identity '+key)
        struct.pack_into('<I',packet,offset,value)
    struct.pack_into('<II',packet,0xC4,ABI['TAG'],1)
    return bytes(packet)

def verify_header(header,packet):
    # Both native full proof[:256] and validated compact Receipt.header use
    # this exact function. Compact caller must first verify session nonce.
    if len(header)!=256 or len(packet)!=65536:raise ValueError('native return proof size')
    word=lambda off:struct.unpack_from('<I',header,off)[0]
    if header[4:0x80]!=packet[4:0x80] or header[0xC4:0xCC]!=packet[0xC4:0xCC]:
        raise ValueError('native return immutable command changed')
    if struct.unpack_from('<II',packet,0xC4)!=(ABI['TAG'],1):raise ValueError('native return command tag/version')
    if word(0)!=5 or word(0x9C) not in REASONS:raise ValueError('native return outcome')
    # No path adoption, skip, consume, release or output witness is legal.
    for off in (v for v in range(0x80,0x100,4) if v not in (0x9C,0xC4,0xC8)):
        if word(off):raise ValueError('native return unexpected adoption witness')
    reason=word(0x9C)
    return dict(state=5,reject_reason=reason,reject_name=REASONS[reason],
        native_returned=reason in (ABI['ACCEPTED'],ABI['DUPLICATE']),
        native_return_duplicate=reason==ABI['DUPLICATE'],adopt_committed=0,
        skip_count=0,consume_post_count=0,release_count=0,proof_error=0,adoption_attempts=0)
