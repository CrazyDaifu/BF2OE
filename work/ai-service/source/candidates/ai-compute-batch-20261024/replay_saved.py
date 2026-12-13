"""Re-encode the 273 saved game replies without opening any process."""
from pathlib import Path
import json
import struct
import time
import run

HERE=Path(__file__).resolve().parent
SAVED=HERE.parents[2]/'temp/runs/ai-joint-address-20261023/1792771969098851500'


class SavedReader:
    def __init__(self,words):self.words=words
    def read(self,address,size):
        if size%4 or address%4:raise ValueError('unaligned saved access')
        return b''.join(struct.pack('<I',self.words[address+i]) for i in range(0,size,4))


def main():
    results=[];total=0;before=after=0;maximum=0
    for index in (1,2,3):
        lane=SAVED/f'round-{index}/cluster';formal=lane/'formal'
        requests={r['request_id']:r for r in run.read(formal/'REQUESTS.json')}
        entries=run.read(lane/'before/SNAPSHOT.json')['maps'];maps={}
        for e in entries:
            maps[e['graph'],e['selector']]=dict(entry=e,raw={k:(lane/'before'/e['files'][k]).read_bytes() for k in ('clusters','portals','weights')})
        alloc=run.read(formal/'ALLOCATED.json')['allocation_base'];n=0;words_total=0
        for publication in run.read(formal/'PUBLICATIONS.json'):
            raw=(formal/f"proof-{publication['cookie']}.bin").read_bytes()
            state,cookie=struct.unpack_from('<II',raw);assert state==4 and cookie==publication['cookie']
            count=struct.unpack_from('<I',raw,56)[0]
            old_words=dict(struct.unpack_from('<II',raw,256+8*i) for i in range(count))
            assert len(old_words)==count
            request=requests[publication['request_id']];answer=request['reply']
            packet=run.mailbox.pack(request,answer,maps[request['graph'],request['selector']&65535],SavedReader(old_words),alloc,publication['slot'],cookie)
            assert dict(run.mailbox.decode_checks(packet))==old_words
            nodes=len(answer['nodes']);assert packet[run.payload.NODES:run.payload.NODES+nodes*28]==raw[0xC000:0xC000+nodes*28]
            expected=list(struct.unpack_from('<'+'I'*nodes,raw,0xE000));assert answer['node_words']==expected
            newsize=struct.unpack_from('<I',packet,88)[0];before+=count*8;after+=newsize;maximum=max(maximum,nodes);n+=1;words_total+=count
        total+=n;results.append(dict(round=index,replies=n,check_words=words_total))
    assert total==273
    out=HERE/'replay-results'/str(time.time_ns());out.mkdir(parents=True)
    report=dict(passed=True,candidate_identity=run.observe.identity(),source=str(SAVED),replies=total,rounds=results,max_nodes=maximum,
        pair_check_bytes=before,compact_check_bytes=after,reduction=1-after/before,
        exact_check_word_sets=True,exact_node_images=True,exact_original_output_words=True,
        scope='Offline re-encoding of saved game packets; no new game adoption, timing, native CPU saving or >201 game coverage.')
    run.save(out/'RESULT.json',report);print(json.dumps(report,ensure_ascii=False))

if __name__=='__main__':main()
