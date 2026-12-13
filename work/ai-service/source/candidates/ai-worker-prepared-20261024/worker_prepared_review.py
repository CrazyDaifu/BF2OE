"""Post-stop saved-packet numeric oracle; never attaches to a game process.

The live publisher uses worker preparation. This separate review intentionally
repeats the old host-native numeric calculation only after owner cleanup.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
RECORD=struct.Struct('<IIQ')
SLOT_BYTES,SLOTS,NODES,NODE_STRIDE,MAX_NODES=0x10000,0x410000,0x4400,44,201
WORDS=('opaque0','opaque4','parent','previous','polygon','g_bits','f_bits','depth','x_bits','y_bits','z_bits')


class ReviewError(ValueError):
    def __init__(self,message,report):
        super().__init__(message)
        self.report=report


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def reference_module():
    path=HERE.parent/'ai-native-plan-20261024/plan.py'
    spec=importlib.util.spec_from_file_location('_poststop_original_native_plan',path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module


def review(local_dir):
    folder=Path(local_dir).resolve()
    report=dict(schema=1,passed=False,local_dir=str(folder),scope='POST_STOP_SAVED_PACKET_NUMERIC_ORACLE_NO_GAME_ACCESS',
        checked_found=0,checked_nodes=0,skipped_non_found=0,wrong=0,packet_records=0,
        packet_header_bytes=0,packet_node_bytes=0,worker_numeric_recomputed_live=False)
    def fail(message):
        report['wrong']+=1;report['error']=message
        raise ReviewError(message,dict(report))
    capture=read(folder/'capture/CAPTURE.json')
    if capture.get('restored') is not True or capture.get('freed') is not True:
        fail('numeric oracle requires completed owner cleanup (restored=true/freed=true); not a live publisher operation')
    allocation=read(folder/'capture/ALLOCATED.json')
    allocation_base=allocation['allocation_base']
    publications=read(folder/'PUBLISHER.json')['publications']
    expected={p['request_id']:p for p in publications}
    if len(expected)!=len(publications):fail('duplicate published request identity')
    requests=read(folder/'STREAM_REQUESTS.json')
    by_id={r['request_id']:r for r in requests}
    if len(by_id)!=len(requests):fail('duplicate saved request identity')
    snapshot=read(folder/'before/SNAPSHOT.json')
    module=reference_module();geometry={}
    try:
        for index,entry in enumerate(snapshot['maps']):
            key=entry['tree'],entry['cost_object']
            if key in geometry:fail('ambiguous owned map identity: '+str(key))
            geometry[key]=module.load_geometry(folder/'before',index)
        journal=folder/'PACKETS.bin'
        stride=RECORD.size+SLOT_BYTES
        if journal.stat().st_size%stride:fail('partial packet journal record')
        count=journal.stat().st_size//stride
        if count!=len(expected):fail(f'packet/published count mismatch: {count}/{len(expected)}')
        seen=set()
        with journal.open('rb') as stream:
            for index in range(count):
                at=index*stride;stream.seek(at)
                header=stream.read(RECORD.size)
                if len(header)!=RECORD.size:fail('short packet journal header')
                slot,cookie,rid=RECORD.unpack(header)
                if rid in seen or rid not in expected:fail(f'duplicate/unpublished packet request {rid}')
                seen.add(rid);report['packet_records']+=1
                publication=expected[rid]
                if (slot,cookie)!=(publication['slot'],publication['cookie']) or not 0<=slot<8 or cookie==0:
                    fail(f'packet slot/cookie differs from published ledger: request {rid}')
                head=stream.read(256);report['packet_header_bytes']+=len(head)
                if len(head)!=256:fail(f'short saved packet header: request {rid}')
                values=struct.unpack('<64I',head)
                if values[1]!=cookie:fail(f'packet cookie differs from journal: request {rid}')
                r=by_id.get(rid)
                if r is None or 'reply' not in r:fail(f'published request/reply absent: {rid}')
                answer=r['reply']
                if answer['status']!='found':
                    if publication.get('kind','found')=='found':fail(f'published found ledger has non-found worker status: request {rid}')
                    report['skipped_non_found']+=1
                    continue
                if publication.get('kind','found')!='found':fail(f'published non-found ledger has found worker status: request {rid}')
                node_count=values[0x30//4]
                if not 1<=node_count<=MAX_NODES or node_count!=len(answer['polygon_path']):
                    fail(f'found packet node count outside worker/path contract: request {rid}')
                base=allocation_base+SLOTS+slot*SLOT_BYTES+NODES
                if values[0x48//4]!=base+(node_count-1)*NODE_STRIDE:
                    fail(f'found packet result pointer is not actual slot tail: request {rid}')
                if values[2]!=r['resource'] or values[4]!=r['ready_event']['sequence'] or values[3]!=r['ready_event']['tid']:
                    fail(f'found packet request/ready binding differs: request {rid}')
                key=r['tree'],r['cost_object']
                if key not in geometry:fail(f'published request has no matching owned map: request {rid}, map {key}')
                try:plan=module.build_plan(r,answer,geometry[key],base,r['map_generation'])
                except Exception as exc:fail(f'old host numeric plan rejected published request {rid}: {type(exc).__name__}: {exc}')
                expected_nodes=bytes.fromhex(plan['node_bytes_hex'])
                if len(expected_nodes)!=node_count*NODE_STRIDE:fail(f'old host plan byte count differs: request {rid}')
                stream.seek(at+RECORD.size+NODES)
                nodes=stream.read(node_count*NODE_STRIDE);report['packet_node_bytes']+=len(nodes)
                if nodes!=expected_nodes:
                    detail=None
                    for offset in range(0,min(len(nodes),len(expected_nodes)),4):
                        actual=struct.unpack_from('<I',nodes,offset)[0];expected_word=struct.unpack_from('<I',expected_nodes,offset)[0]
                        if actual!=expected_word:
                            detail=dict(node=offset//NODE_STRIDE,field=WORDS[(offset%NODE_STRIDE)//4],expected=f'{expected_word:08X}',actual=f'{actual:08X}')
                            break
                    report['first_difference']=detail
                    fail(f'worker-prepared numeric/structural node differs from old host oracle: request {rid}, slot {slot}, {detail or "short node read"}')
                report['checked_found']+=1;report['checked_nodes']+=node_count
        if seen!=set(expected):fail('published request missing from packet journal')
        report['published']=len(publications)
        report['owned_maps']=len(geometry)
        report['passed']=True
        return report
    finally:module.close(geometry)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('local_dir',type=Path)
    args=parser.parse_args()
    try:result=review(args.local_dir)
    except ReviewError as exc:
        print(json.dumps(exc.report,ensure_ascii=False,indent=2))
        raise SystemExit(str(exc))
    print(json.dumps(result,ensure_ascii=False,indent=2))


if __name__=='__main__':main()
