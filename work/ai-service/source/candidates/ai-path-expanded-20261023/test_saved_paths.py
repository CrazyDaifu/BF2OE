"""Replay saved owned routes through the new packet builder; never opens BF2."""
import json
from pathlib import Path
import struct
import sys
import time
from collections import Counter
import mailbox
from publisher import plan_module


class OwnedReader:
    def __init__(self):self.words={};self.read_calls=0;self.read_bytes=0
    def put(self,address,blob):
        assert address%4==0 and len(blob)%4==0
        for i in range(0,len(blob),4):self.words[address+i]=blob[i:i+4]
    def read(self,address,size):
        self.read_calls+=1;self.read_bytes+=size
        # Artificial mapped pages: unspecified gap bytes are zero. Production
        # reads real gaps but checks only the original required word addresses.
        return b''.join(self.words.get(x,bytes(4)) for x in range(address,address+size,4))


def main():
    source=Path(sys.argv[1]).resolve()
    out=Path(__file__).resolve().parent/'replay-results'/str(time.time_ns())
    out.mkdir(parents=True)
    requests=json.loads((source/'STREAM_REQUESTS.json').read_text(encoding='utf-8-sig'))
    geometry=plan_module.load_geometry(source/'before')
    groups=Counter();rejected=[];long_count=0;maxwords=maxnodes=maxcheckbytes=0
    read_calls=old_read_calls=0;check_bytes=old_check_bytes=0
    base=0x40000000
    for r in requests:
        a=r.get('reply',{})
        if a.get('status')!='found':continue
        slot=r['request_id']%mailbox.SLOT_COUNT
        plan=plan_module.build_plan(r,a,geometry,mailbox.slot_address(base,slot)+mailbox.NODES,r['map_generation'])
        reader=OwnedReader()
        for span in plan_module.validation_spans(plan)['spans']:
            reader.put(span['address'],bytes.fromhex(span['expected_hex']))
        startptr,goalptr,costbegin=0x71000000,0x71000100,0x72000000
        reader.put(base+mailbox.GENERATION,bytes(mailbox.GEN_COUNT*mailbox.GEN_STRIDE))
        reader.put(base+mailbox.GENERATION,struct.pack('<8I',r['resource'],r['ready_event']['tid'],
            r['ready_event']['sequence'],plan['request_echo']['owner'],startptr,goalptr,plan['request_echo']['manager'],0))
        for pointer,poly,xyz in ((startptr,r['start'],r['xyz_bits'][:3]),(goalptr,r['goal'],r['xyz_bits'][3:])):
            reader.put(pointer+16,struct.pack('<I',poly));reader.put(pointer+32,struct.pack('<3I',*xyz))
        costs=plan['full_cost_bits'];records=[0x73000000+i*4 for i in range(len(costs))]
        reader.put(r['cost_object'],struct.pack('<4I',0,costbegin,costbegin+4*len(costs),costbegin+4*len(costs)))
        reader.put(costbegin,struct.pack('<'+'I'*len(costs),*records))
        for address,bits in zip(records,costs):reader.put(address,struct.pack('<I',bits))
        try:packet=mailbox.pack_plan(plan,r,reader,base,slot)
        except ValueError as exc:
            assert str(exc)=='path validation word capacity',str(exc)
            rejected.append(dict(request_id=r['request_id'],nodes=plan['node_count'],reason=str(exc)))
            continue
        d=mailbox.decode(packet)
        decoded=mailbox.decode_checks(packet)
        assert mailbox.encode_checks(dict(decoded))==packet[mailbox.WORDCHECKS:mailbox.WORDCHECKS+d['check_bytes']]
        assert len(decoded)==d['word_count']
        assert len(packet)==mailbox.SIZE and d['node_count']==len(a['polygon_path'])
        image=bytes.fromhex(plan['node_bytes_hex'])
        assert packet[mailbox.NODES:mailbox.NODES+len(image)]==image
        assert packet[mailbox.OUTPUT_ROWS:mailbox.ALT_KEYS]==bytes(mailbox.ALT_KEYS-mailbox.OUTPUT_ROWS)
        maxwords=max(maxwords,d['word_count']);maxnodes=max(maxnodes,d['node_count'])
        maxcheckbytes=max(maxcheckbytes,d['check_bytes'])
        read_calls+=reader.read_calls
        old_read_calls+=len(plan_module.validation_spans(plan)['spans'])+4+3+len(costs)
        check_bytes+=d['check_bytes'];old_check_bytes+=8*d['word_count']
        n=d['node_count'];groups['2-32' if n<=32 else '33-64' if n<=64 else '65-128' if n<=128 else '129-201']+=1
        long_count+=n>32
    assert long_count>0 and maxnodes>128
    result=dict(passed=True,source=str(source),packed=sum(groups.values()),new_long_paths_packed=long_count,
        node_groups=dict(groups),maximum_packed_nodes=maxnodes,maximum_packed_words=maxwords,rejected=rejected,
        compact_max_check_bytes=maxcheckbytes,compact_total_check_bytes=check_bytes,old_tuple_total_check_bytes=old_check_bytes,
        merged_reader_calls=read_calls,old_span_reader_calls_for_same_inputs=old_read_calls,
        reader_call_reduction_fraction=1-read_calls/old_read_calls,
        scope='Saved real-game owned inputs + synthetic point/cost/generation reader. Packet/layout validation only; no new game adoption or performance claim.')
    (out/'RESULT.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(results=str(out),**result),ensure_ascii=False,indent=2))


if __name__=='__main__':main()
