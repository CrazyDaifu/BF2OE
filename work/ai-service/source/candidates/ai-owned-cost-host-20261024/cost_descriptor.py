"""Owned preparation descriptor; never a live cache or request epoch."""
import math
import struct

SCHEMA='BF2_OWNED_COST_V1'
FIELDS={'schema','object','begin','end','capacity','record_pointers'}


def freeze(descriptor,cost_object,cost_bits):
    if not isinstance(descriptor,dict) or set(descriptor)!=FIELDS or descriptor['schema']!=SCHEMA:
        raise ValueError('missing or invalid owned cost descriptor')
    words=tuple(cost_bits);pointers=tuple(descriptor['record_pointers'])
    if not 1<=len(words)<=64 or len(pointers)!=len(words):raise ValueError('owned cost count')
    values=[descriptor[k] for k in ('object','begin','end','capacity')]+list(pointers)
    if any(type(v) is not int or v%4 or not 0x10000<=v<=0xfffffffc for v in values):
        raise ValueError('owned cost address bounds/alignment')
    obj,begin,end,cap=(descriptor[k] for k in ('object','begin','end','capacity'))
    if obj!=cost_object or obj>0xfffffff0 or begin+len(words)*4!=end or end>cap or cap-begin>1024*1024:
        raise ValueError('owned cost vector bounds/identity')
    seen={}
    for pointer,bits in zip(pointers,words):
        if type(bits) is not int or not 0<=bits<=0xffffffff or not math.isfinite(struct.unpack('<f',struct.pack('<I',bits))[0]):
            raise ValueError('owned cost value bits')
        if pointer in seen and seen[pointer]!=bits:raise ValueError('conflicting owned cost pointer values')
        seen[pointer]=bits
    return dict(schema=SCHEMA,object=obj,begin=begin,end=end,capacity=cap,record_pointers=pointers)


def seed_descriptor(descriptor,cost_object,cost_bits):
    """Check Python shape/encoding; pack_mailbox validates native meaning once.

    Address alignment/ranges, vector layout, finite costs and pointer conflicts
    are checked in the existing codec before any packet can be published.
    This does not cache or replace the owner's fresh CST1 validation.
    """
    if not isinstance(descriptor,dict) or set(descriptor)!=FIELDS or descriptor['schema']!=SCHEMA:
        raise ValueError('missing or invalid owned cost descriptor')
    pointers=tuple(descriptor['record_pointers'])
    if not 1<=len(cost_bits)<=64 or len(pointers)!=len(cost_bits):raise ValueError('owned cost count')
    if descriptor['object']!=cost_object:raise ValueError('owned cost vector bounds/identity')
    if any(type(v) is not int for v in (descriptor['object'],descriptor['begin'],descriptor['end'],descriptor['capacity'],*pointers,*cost_bits)):
        raise ValueError('owned cost seed integer type')
    return dict(descriptor,record_pointers=pointers)


def bind(plan,geometry,*,validate=True):
    entry=geometry['entry'];costs=geometry['raw']['costs']
    if not isinstance(costs,bytes) or len(costs)%4:raise ValueError('owned cost raw bytes')
    bits=struct.unpack('<'+'I'*(len(costs)//4),costs)
    if list(bits)!=plan['full_cost_bits'] or entry['cost_count']!=len(bits):raise ValueError('owned cost map/plan differs')
    if (entry['tree'],entry['cost_object'])!=(plan['request_echo']['tree'],plan['request_echo']['cost_object']):
        raise ValueError('owned cost map identity')
    # Compact preparation is followed by the native codec's full descriptor
    # checks. Python keeps shape/encoding checks at the seed boundary; rich
    # public plans retain their standalone fully validated descriptor.
    descriptor=entry.get('owned_cost_descriptor')
    return freeze(descriptor,entry['cost_object'],bits) if validate else descriptor
