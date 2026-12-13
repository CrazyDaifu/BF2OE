"""Current-state local negative-goal certificate; no process writes.

This is a separate fail-fast policy. It does not prove that BF2 would remain
blocked during the future time in which its original incremental search ran.
Successful path packets remain owned by the unchanged success packer.
"""
import importlib.util
import math
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
_spec=importlib.util.spec_from_file_location('local_terminal_layout',HERE/'payload.py')
payload=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(payload)
_spec=importlib.util.spec_from_file_location('local_terminal_base_mailbox',HERE.parent/'ai-path-expanded-20261023/mailbox.py')
base=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(base)
FIELDS=dict(base.FIELDS)
FIELDS.update(terminal_tag=payload.TERMINAL_TAG,terminal_protocol=payload.TERMINAL_PROTOCOL,
 goal_material=payload.TERMINAL_DATA,goal_cost_bits=payload.TERMINAL_DATA+4,
 goal_cost_record=payload.TERMINAL_DATA+8,terminal_consumed=payload.TERMINAL_DATA+0xC,
 terminal_result_before=payload.TERMINAL_DATA+0x10,terminal_observed_raw=payload.TERMINAL_DATA+0x14,
 terminal_release_return_pc=payload.TERMINAL_DATA+0x18,terminal_goal_row=payload.TERMINAL_DATA+0x1C,
 terminal_expected_release_pc=payload.TERMINAL_DATA+0x20)


def _read(reader,address,size):
    if not isinstance(address,int) or not 0x10000<=address or address+size>0x100000000:
        raise ValueError('terminal input pointer bounds')
    blob=reader.read(address,size)
    if blob is None or len(blob)!=size:raise RuntimeError('terminal short input read')
    return blob


def _words(reader,address,count):
    return struct.unpack('<'+'I'*count,_read(reader,address,4*count))


def is_terminal(packet):
    return len(packet)==base.SIZE and struct.unpack_from('<I',packet,payload.TERMINAL_TAG)[0]==payload.TERMINAL_MAGIC


_retirement_spec=importlib.util.spec_from_file_location('terminal_retirement_contract',HERE.parent/'ai-path-expanded-20261023/retirement_event.py')
_retirement=importlib.util.module_from_spec(_retirement_spec);_retirement_spec.loader.exec_module(_retirement)
GenerationChanged=_retirement.GenerationChanged


class StaleTerminalState(ValueError):
    """The current owner material/cost no longer matches a valid worker certificate."""
    def __init__(self,reason):
        if reason not in ('goal_material_reopened_or_changed','goal_cost_reopened_or_changed'):
            raise ValueError('unknown stale terminal state reason')
        self.reason=reason
        super().__init__(reason)


def pack_terminal(request,answer,reader,allocation_base,slot_index=0):
    if answer.get('status')!='negative_goal' or answer.get('terminal_reason')!='negative_goal':
        raise ValueError('terminal requires explicit negative_goal worker certificate')
    if request['start']==request['goal'] or request['config2c'] or request['config30']:
        raise ValueError('terminal endpoint/configuration domain')
    for key in ('request_id','generation','start','goal','xyz_bits','config2c','config30','flag34','slope_mode'):
        if key in answer and answer[key]!=request[key]:raise ValueError('terminal worker echo: '+key)
    if answer.get('terminal_polygon')!=request['goal'] or answer.get('polygon_path') or answer.get('portal_steps'):
        raise ValueError('terminal must have no successful path')
    bits=answer['goal_cost_bits'];material=answer['goal_material']
    if type(bits) is not int or not 0<=bits<=0xFFFFFFFF or type(material) is not int or not 0<=material<=255:
        raise ValueError('terminal material/cost certificate')
    value=struct.unpack('<f',struct.pack('<I',bits))[0]
    if not math.isfinite(value) or not value<0:raise ValueError('terminal cost must be finite strictly negative')
    if 'cost' in answer and answer['cost']!=value:raise ValueError('terminal worker cost differs from bits')
    table=_read(reader,allocation_base+base.GENERATION,base.GEN_COUNT*base.GEN_STRIDE)
    rows=[struct.unpack_from('<8I',table,i*32) for i in range(base.GEN_COUNT)
          if struct.unpack_from('<I',table,i*32)[0]==request['resource']]
    if len(rows)!=1:raise ValueError('terminal generation slot missing or ambiguous')
    resource,tid,sequence,owner,startptr,goalptr,manager,eligible=rows[0]
    ready=request['ready_event']
    if (tid,sequence,owner,manager)!=(ready['tid'],ready['sequence'],request['owner'],request['manager']):
        raise GenerationChanged((ready['tid'],ready['sequence'],request['owner'],request['manager']),
                                (tid,sequence,owner,manager))
    if eligible!=1:raise ValueError('terminal requires the proven B4150 request caller')
    state,iteration=_words(reader,resource,5)[0::4]
    if state!=1 or iteration!=0:raise ValueError('terminal requires unadvanced original request')
    m=_words(reader,manager,15)
    if (m[0],m[1],m[14],m[11],m[12],m[13])!=(request['tree'],goalptr,request['cost_object'],0,0,request['flag34']):
        raise ValueError('terminal live manager/configuration differs')
    for pointer,poly,xyz in ((startptr,request['start'],request['xyz_bits'][:3]),(goalptr,request['goal'],request['xyz_bits'][3:])):
        node=_words(reader,pointer,11)
        if node[4]!=poly or list(node[8:11])!=xyz:raise ValueError('terminal live endpoint differs')
    count=_words(reader,request['tree']+0x68,1)[0]
    polygons=_words(reader,request['tree']+0x80,1)[0]
    if not 0<=request['start']<count or not 0<=request['goal']<count:raise ValueError('terminal polygon bounds')
    row=polygons+20*request['goal']
    current_material=_read(reader,row,4)[1]
    if current_material!=material:
        raise StaleTerminalState('goal_material_reopened_or_changed')
    _,begin,end,capacity=_words(reader,request['cost_object'],4)
    if begin%4 or not 0x10000<=begin<end<=capacity<=0xFFFFFFFF or not 4<=end-begin<=256 or (end-begin)%4 or material>=(end-begin)//4:
        raise ValueError('terminal current selected cost bounds')
    record=_words(reader,begin+material*4,1)[0]
    if _words(reader,record,1)[0]!=bits:
        raise StaleTerminalState('goal_cost_reopened_or_changed')
    packet=bytearray(base.SIZE)
    values=dict(state=1,cookie=(request['request_id']&0xFFFFFFFF) or 1,resource=resource,tid=tid,
      ready_sequence=sequence,owner=owner,manager=manager,tree=request['tree'],cost_object=request['cost_object'],
      polygon_count=count,polygon_pointer=polygons,node_count=0,result_node=0,flag34=request['flag34'],
      config2c=0,config30=0,cost_begin=begin,cost_end=end,cost_count=(end-begin)//4,
      start_pointer=startptr,goal_pointer=goalptr,start=request['start'],goal=request['goal'],
      terminal_tag=payload.TERMINAL_MAGIC,terminal_protocol=payload.TERMINAL_VERSION,
      goal_material=material,goal_cost_bits=bits,goal_cost_record=record,terminal_goal_row=row)
    for key,value in values.items():struct.pack_into('<I',packet,FIELDS[key],value)
    struct.pack_into('<6I',packet,0x64,*request['xyz_bits'])
    return bytes(packet)


def decode_terminal(data):
    if not is_terminal(data):raise ValueError('not a local terminal packet')
    d=base.decode(data)
    d.update({key:struct.unpack_from('<I',data,off)[0] for key,off in FIELDS.items() if key.startswith('terminal_') or key.startswith('goal_')})
    d['reject_name']={12:'goal_changed_or_reopened',13:'terminal_certificate',14:'caller_ineligible'}.get(d['reject_reason'],d['reject_name'])
    return d


def verify_terminal(proof,answer=None):
    d=decode_terminal(proof)
    assert d['terminal_protocol']==payload.TERMINAL_VERSION,d
    assert d['node_count']==d['result_node']==d['consume_post_count']==d['output_row_count']==0,d
    if answer is not None:
        assert answer['status']=='negative_goal' and d['goal_material']==answer['goal_material'] and d['goal_cost_bits']==answer['goal_cost_bits'],d
    if d['adopt_committed']:
        assert d['state']==4 and d['skip_count']==d['release_count']==d['terminal_consumed']==1,d
        assert d['terminal_observed_raw']==3 and d['adoption_iteration']==0 and not d['proof_error'],d
        assert d['terminal_expected_release_pc'] and d['terminal_release_return_pc']==d['terminal_expected_release_pc'],d
        assert d['result_after_release']==d['terminal_result_before'],d
    else:assert d['state']==5 and d['skip_count']==d['terminal_consumed']==0,d
    return d
