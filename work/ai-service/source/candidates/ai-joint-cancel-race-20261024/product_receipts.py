"""Bounded actual native receipts. Never rebuilds a 64KiB proof or actual array.

Normal still relies on the original native current-value freshness comparisons.
These receipts establish their bound outcome and consume/release, not an
independent full-content/output/numeric audit or a whole-map epoch.
"""
from dataclasses import dataclass
import struct
from pathlib import Path
import bridge_support
return_mailbox=bridge_support.load('joint_native_return_mailbox',
    Path(__file__).resolve().parent.parent/'ai-local-return-20261026/return_mailbox.py')

SIZE,MAGIC,VERSION=1024,0x31435241,1


def word(blob,offset): return struct.unpack_from('<I',blob,offset)[0]


def prepare_local(plan,request,packet,mailbox):
    """Small binding descriptor; no full expected-stream rebuild/comparison."""
    if not isinstance(packet,bytes) or len(packet)!=0x10000:raise ValueError('native input packet size')
    d={name:word(packet,offset) for name,offset in mailbox.FIELDS.items()}
    echo=plan['request_echo'];ready=request['ready_event']
    identity=dict(cookie=(echo['request_id']&0xffffffff) or 1,resource=echo['resource'],tid=ready['tid'],
        ready_sequence=ready['sequence'],owner=echo['owner'],manager=echo['manager'],tree=echo['tree'])
    if d['state']!=1 or d['adopt_committed'] or any(d[k]!=v for k,v in identity.items()):
        raise ValueError('compact input request binding')
    if not 1<=d['word_count']<=4096 or not 12<=d['check_bytes']<=0x4000 or d['check_bytes']%4:
        raise ValueError('compact input freshness stream bounds')
    if not 1<=d['cost_count']<=64 or d['cost_end']-d['cost_begin']!=4*d['cost_count']:
        raise ValueError('compact input cost vector bounds')
    descriptor=mailbox._map_descriptor(plan)
    if packet[0xD040:0xD060]!=descriptor:raise ValueError('compact input owned map descriptor')
    return dict(schema='BF2_OWNER_COMPACT_EXPECTED_V1',request_id=echo['request_id'],
        identity=tuple(identity.items()),word_count=d['word_count'],check_bytes=d['check_bytes'],
        stable_header=packet[4:0x80],map_descriptor=descriptor,cost_count=d['cost_count'],
        cost_begin=d['cost_begin'],cost_end=d['cost_end'])


@dataclass(frozen=True)
class Receipt:
    raw: bytes
    variant: int
    slot: int
    cookie: int
    nonce: int

    @property
    def header(self): return self.raw[32:288]


def parse(raw,*,variant,slot,cookie,nonce):
    if not isinstance(raw,bytes) or len(raw)!=SIZE:
        raise ValueError('exact 1024-byte native receipt required')
    magic,version,size,actual_variant,actual_slot,actual_cookie,actual_nonce=struct.unpack_from('<6IQ',raw)
    if (magic,version,size,actual_variant,actual_slot,actual_cookie,actual_nonce)!=(MAGIC,VERSION,SIZE,variant,slot,cookie,nonce):
        raise ValueError('native receipt ABI/lane/slot/cookie/nonce mismatch')
    if variant not in (26,30) or not 0<=slot<8 or word(raw,36)!=cookie:
        raise ValueError('native receipt slot identity mismatch')
    if word(raw,32) not in (4,5):raise ValueError('receipt slot is not retired/rejected')
    used=[(0,544),(736,800)] if variant==26 else [(0,288),(544,736)]
    end=0
    for first,last in used:
        if any(raw[end:first]):raise ValueError('receipt reserved bytes changed')
        end=last
    if any(raw[end:]):raise ValueError('receipt reserved tail changed')
    return Receipt(raw,variant,slot,cookie,nonce)


def local(receipt,entry,mailbox,terminal_mailbox):
    h=receipt.header
    if entry['kind']=='native_return':
        # parse() has already bound this header to lane, slot and session nonce.
        return return_mailbox.verify_header(h,entry['return_packet']),None
    if h[4:0x80]!=entry['stable_header']:raise ValueError('compact immutable local request changed')
    d={name:word(h,offset) for name,offset in mailbox.FIELDS.items()}
    d.update(skip_count=d['original_call_skips'],reject_name=mailbox.REASONS.get(d['reject_reason'],'unknown'),
             output_rows=None,full_output_audit=False)
    if any(d[k] not in (0,1) for k in ('adopt_committed','skip_count','consume_post_count','release_count','proof_error')):
        raise ValueError('local native lifecycle counter bounds')
    terminal=entry['kind']=='negative_goal'
    if terminal:
        for name,offset in terminal_mailbox.FIELDS.items():
            if name.startswith(('terminal_','goal_')):
                d[name]=word(h,offset) if offset<256 else word(receipt.raw,736+offset-0x4400)
        if d['terminal_tag']!=0x3154474E or d['terminal_protocol']!=1:
            raise ValueError('compact NGT1 protocol')
        if (entry['answer']['status']!='negative_goal' or d['goal_material']!=entry['answer']['goal_material']
                or d['goal_cost_bits']!=entry['answer']['goal_cost_bits']
                or any(d[k] for k in ('node_count','result_node','consume_post_count','output_row_count'))):
            raise ValueError('compact terminal request/cost binding')
    if d['adopt_committed']:
        if d['state']!=4 or d['skip_count']!=1 or d['release_count']!=1 or d['proof_error']:
            raise ValueError('compact local adoption/release proof')
        if d['release_owner']!=entry['plan']['request_echo']['owner']:
            raise ValueError('compact original release owner changed')
        if terminal:
            if (d['terminal_consumed']!=1 or d['terminal_observed_raw']!=3 or d['adoption_iteration']!=0
                    or not d['terminal_expected_release_pc']
                    or d['terminal_release_return_pc']!=d['terminal_expected_release_pc']
                    or d['result_after_release']!=d['terminal_result_before']):
                raise ValueError('compact original terminal consume/release')
        elif (d['result_after_release'] or d['scratch_begin_after_release']!=d['scratch_end_after_release']
                or (d['consume_post_count'] and (d['output_row_count']!=entry['plan']['node_count']
                    or d['output_cost_bits']!=entry['plan']['nodes'][-1]['f_bits']))):
            raise ValueError('compact original result/scratch/consume lifecycle')
    elif d['state']!=5 or d['skip_count'] or d['consume_post_count'] or d['release_count']:
        raise ValueError('compact rejected local packet has native effects')
    if terminal:return d,None
    prepared=entry['snapshot'];g=struct.unpack_from('<16I',receipt.raw,288)
    geom=dict(zip(mailbox.SNAPSHOT_FIELDS,g))
    cost=dict(zip(mailbox.COST_FIELDS,struct.unpack_from('<26I',receipt.raw,416)))
    captured=word(receipt.raw,288+0x6C);seh=word(receipt.raw,288+0x70)
    if geom['magic']:
        if (geom['magic'],geom['version'])!=(mailbox.SNAPSHOT_MAGIC,mailbox.SNAPSHOT_VERSION):raise ValueError('compact ORS1 identity')
        for key,value in prepared['identity']:
            if geom[key]!=value:raise ValueError('compact ORS1 binding '+key)
        if receipt.raw[352:384]!=prepared['map_descriptor']:raise ValueError('compact geometry descriptor changed')
        if geom['word_count']!=prepared['word_count'] or geom['check_bytes']!=prepared['check_bytes'] or captured>prepared['word_count']:
            raise ValueError('compact geometry count bounds')
    cost_count=prepared['cost_count'] if 'cost_count' in prepared else len(prepared['cost_pairs'])
    if cost['magic']:
        if (cost['magic'],cost['version'])!=(0x31545343,1):raise ValueError('compact CST1 identity')
        for key in ('cookie','resource','tid','ready_sequence','owner','manager','cost_object'):
            if cost[key]!=d[key]:raise ValueError('compact CST1 request binding '+key)
        if cost['count']!=cost_count or cost['captured']>cost['count']:
            raise ValueError('compact cost count bounds')
    if d['adopt_committed']:
        if ((geom['complete'],geom['status'],captured,seh)!=(1,1,prepared['word_count'],0)
                or any(geom[k] for k in ('fault_code','fault_address','fault_eip'))
                or (cost['complete'],cost['status'],cost['phase'],cost['captured'],cost['seh_active'])!=(1,1,4,cost_count,0)
                or any(cost[k] for k in ('fault_code','fault_address','fault_eip'))):
            raise ValueError('compact mandatory original-owner freshness gates incomplete')
    elif geom['complete'] or cost['complete']:
        raise ValueError('rejected packet claims committed freshness')
    return d,dict(verified=bool(d['adopt_committed']),cost_verified=bool(d['adopt_committed']),
        word_count=0,cost_count=0,fault_code=geom['fault_code'],cost_fault_code=cost['fault_code'],
        status=local_status(geom['status']),cost_status=cost_status(cost['status']),
        fault_address=geom['fault_address'],cost_fault_address=cost['fault_address'],
        cost_phase=cost['phase'],cost_bad_index=cost['bad_index'],
        freshness_words_checked=captured,freshness_costs_checked=cost['captured'],
        full_content_audit=False,scope='bound native gate outcome; actual arrays not generated or copied')


def local_status(value):
    values={0:'incomplete',1:'complete',2:'word_mismatch',3:'guarded_read_fault',4:'unsafe_range',5:'descriptor_mismatch'}
    if value not in values:raise ValueError('compact geometry status bounds')
    return values[value]


def cost_status(value):
    values={0:'incomplete',1:'complete',2:'mismatch',3:'guarded_read_fault',4:'bounds'}
    if value not in values:raise ValueError('compact cost status bounds')
    return values[value]


def cluster(receipt,entry,mailbox):
    h=receipt.header
    if entry.get('native_return_packet') is not None:
        return mailbox.verify_return_header(h,entry['native_return_packet'])
    if h[4:0x48]!=entry['stable_header']:raise ValueError('compact cluster request changed')
    d={name:word(h,offset) for name,offset in mailbox.FIELDS.items()}
    d.update(output_words=None,full_output_audit=False)
    answer=entry['answer']
    if d['check_format']!=3 or d['input_revision']!=answer['input_revision']:
        raise ValueError('compact cluster format/revision mismatch')
    if any(d[k] not in (0,1) for k in ('adopted','consumed','released','proof_error','terminal_consumed')):
        raise ValueError('compact cluster lifecycle bounds')
    if d['adopted']:
        if d['state']!=4 or d['released']!=1 or d['proof_error']:raise ValueError('compact cluster adoption/release')
        if d['result_kind']==0:
            if (answer['status']!='found' or d['terminal_status']!=2 or d['result_after']
                    or (d['consumed'] and d['output_count']!=len(answer['nodes']))):raise ValueError('compact cluster consume/result')
        elif d['result_kind'] in (1,2):
            expected='disabled_goal' if d['result_kind']==1 else 'unreachable_cut'
            if (answer['status']!=expected or d['terminal_status']!=3 or d['terminal_consumed']!=1
                    or d['terminal_observed_raw']!=3 or d['result_after']!=d['result_before']
                    or any(d[k] for k in ('node_count','tail','consumed','output_count'))):raise ValueError('compact cluster terminal consume')
        else:raise ValueError('unknown compact cluster result kind')
    elif d['state']!=5 or d['consumed'] or d['released'] or d['terminal_consumed']:
        raise ValueError('rejected compact cluster packet has effects')
    if d['result_kind']==2:
        if receipt.raw[672:736]!=entry['cut_descriptor']:raise ValueError('compact CUT1 descriptor changed')
        raw=struct.unpack_from('<32I',receipt.raw,544)
        w=dict(zip(mailbox.layout.WITNESS_FIELDS,raw[:27]))
        if any(raw[27:]) or w['seh_active']:raise ValueError('compact CUT1 reserved/SEH')
        if w['magic']:
            if (w['magic'],w['version'])!=(0x31545543,1):raise ValueError('compact CUT1 protocol')
            for name in ('cookie','resource','tid','ready_sequence','owner','manager','graph','tree','input_revision'):
                if w[name]!=d[name]:raise ValueError('compact CUT1 binding '+name)
        if d['adopted']:
            desc=dict(zip(mailbox.layout.DESCRIPTOR_FIELDS,struct.unpack_from('<10I',receipt.raw,672)))
            if ((w['complete'],w['status'],w['phase'],w['rows_checked'],w['edges_checked'],w['enabled_pre'],w['enabled_post'])
                    !=(1,1,4,desc['member_count'],desc['edge_count'],desc['total_nodes'],desc['total_nodes'])
                    or any(w[k] for k in ('fault_code','fault_address','fault_eip','bad_cluster','bad_portal','bad_destination','actual_enabled'))):
                raise ValueError('compact CUT1 mandatory native closure witness incomplete')
        elif w['complete'] or w['status']==1:raise ValueError('rejected CUT1 claims completion')
        d['cut_witness']=w
    return d
