"""Offline audit of saved cluster capture and every persisted adoption proof."""
from pathlib import Path
import argparse
import struct
from collections import Counter
import run

def audit(out):
    capture=out/'formal' if (out/'formal').exists() else out
    summary=run.read(capture/'SUMMARY.json');identity=run.read(capture/'IDENTITY.json')
    assert identity==run.observe.identity(),'candidate changed since this capture'
    a=run.read(capture/'ALLOCATED.json');m=run.read(capture/'METADATA.json')
    expected=bytearray(run.payload.build(a['allocation_base'],m['aidll_base']))
    policy=run.read(capture/'ASYNC_POLICY.json')
    if policy['enabled']:
        struct.pack_into('<2I',expected,0x60,1,len(policy['allowlist']))
        for i,entry in enumerate(policy['allowlist']):struct.pack_into('<3I',expected,0x68+12*i,*entry)
    assert (capture/'payload.bin').read_bytes()==expected
    cap=run.read(capture/'CAPTURE.json');assert cap['restored'] and cap['freed'] and not cap['error'] and not cap['cleanup_error']
    header=(capture/'header.bin').read_bytes();assert struct.unpack_from('<I',header,40)[0]==0
    events=run.read(capture/'STREAM_EVENTS.json');byseq={e['sequence']:e for e in events}
    assert len(byseq)==len(events) and sorted(byseq)==list(range(1,cap['counter'],2))
    overlap=0
    for words in struct.iter_unpack('<32I',(capture/'events.bin').read_bytes()):
        e=byseq[words[0]];assert words[16]==words[0]+1 and all(words[k]==words[k+16] for k in (1,2,3,4,5,7))
        assert (words[1],words[4],words[7],words[2]+(words[3]<<32),words[22])==(e['kind'],e['tid'],e['rva'],e['tsc'],e['aux'])
        assert list(words[8:16]+words[24:32])==[e[f'w{k}'] for k in range(16)];overlap+=1
    requests={r['request_id']:r for r in run.read(capture/'REQUESTS.json')};ledger=run.read(capture/'PUBLICATIONS.json');saved=run.read(capture/'PROOFS.json');proofs=[];final=(capture/'SLOTS.bin').read_bytes();stopped=[]
    for entry in ledger:
        packet=(capture/f"packet-{entry['cookie']}.bin").read_bytes();d=run.mailbox.decode(packet);r=requests[entry['request_id']]
        assert d['cookie']==entry['cookie'] and d['resource']==r['resource'] and d['ready_sequence']==r['ready_sequence']
        assert d['owner']==r['owner'] and d['manager']==r['manager'] and d['selector']==r['selector']
        answer=r['reply'];assert len(answer['nodes'])==d['node_count']
        actual=[struct.unpack_from('<I',packet,run.payload.NODES+i*28+20)[0] for i in range(d['node_count'])]
        assert actual==answer['node_words']
        proof_file=capture/f"proof-{entry['cookie']}.bin"
        if proof_file.exists():proof=proof_file.read_bytes()
        else:
            proof=final[entry['slot']*run.mailbox.SIZE:(entry['slot']+1)*run.mailbox.SIZE]
            end=run.mailbox.decode(proof);assert end['state']==2 and end['cookie']==entry['cookie'];stopped.append(entry['request_id']);continue
        terminal=run.mailbox.verify(proof,answer);assert terminal['cookie']==entry['cookie']
        proofs.append(dict(request_id=entry['request_id'],slot=entry['slot'],**terminal))
    assert proofs==saved
    assert sum(p['adopted'] for p in proofs)==summary['adopted'] and sum(p['consumed'] for p in proofs)==summary['output_verified']
    report=dict(passed=True,capture_seconds=cap['elapsed_seconds'],live_events=len(events),raw_overlap_identical=overlap,proofs=len(proofs),stopped_unused=len(stopped),
        adopted=summary['adopted'],output_verified=summary['output_verified'],released=summary['released'],payload_reconstructed=True,
        restore_free_readback_recorded=summary['restore_free_readback'],
        worker_statuses=dict(Counter(r['reply']['status'] for r in requests.values() if 'reply' in r)),
        worker_expansions=sum(r['reply']['expansions'] for r in requests.values() if 'reply' in r),
        limits='Saved original-owner output/release proof, not full-epoch/native-strategy/FPS acceptance.')
    run.save(out/'CAPTURE_REVIEW.json',report);return report
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('folder',type=Path);print(audit(p.parse_args().folder))
