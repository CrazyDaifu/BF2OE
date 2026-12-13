"""Cross-process artificial logger contract test; never discovers BF2.

The host copies raw values instead of implementing SLERP. This tests capture,
window replay, FP preservation and restoration, not the external blend kernel.
"""
import json
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import time
import payload

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'ai-minimal-producer-20261020'))
from windows_reader import ProcessReader
NATIVE=HERE.parent/'ai-hotspot-runtime-20261020'/'observer.exe'


def invoke(*args):
    p=subprocess.run([str(NATIVE),*map(str,args)],capture_output=True,text=True)
    if p.returncode:
        raise RuntimeError(p.stderr or p.stdout or f'owner exit {p.returncode}')
    return json.loads(p.stdout)


def analyze_records(folder,empty):
    header=(folder/'header.bin').read_bytes()
    assert header[:8]==b'BF2HSP01' and struct.unpack_from('<I',header,32)[0]==15
    assert struct.unpack_from('<I',header,36)[0]==0,'FXSAVE scratch was unavailable'
    raw=(folder/'events.bin').read_bytes()
    assert len(raw)==payload.CAPACITY*64
    counts={1:0,2:0,3:0};nodes=set();ordinals=set();base_nodes=set();final_nodes=set()
    for index,event in enumerate(struct.iter_unpack('<32I',raw)):
        assert event[0]==index*2+1 and event[16]==index*2+2
        for word in (1,2,3,4,5,7):assert event[word]==event[word+16]
        kind=event[1];assert kind in counts;counts[kind]+=1
        assert event[7]==payload.SITES[kind]['rva']
        words=event[8:16]+event[24:32]
        node,ordinal=words[10],words[9];count=1+node%3
        assert node<6 and words[11]==0x11223344 and words[15]!=0
        assert words[12]&0x3f==0x3f
        assert words[13]==(0 if empty else 128),(kind,words)
        assert words[14]&0x3800==(0 if empty else 0x3800)
        nodes.add(node)
        factor=0x3f000000 if node&1 else 0
        if kind==1:
            assert ordinal<count
            assert words[:4]==tuple(0x3f000000+node*0x10000+ordinal*0x1000+i for i in range(4))
            assert words[4:7]==tuple(0x40000000+node*0x10000+ordinal*0x1000+i for i in range(3))
            assert words[7:9]==(0x3e800000,factor)
            ordinals.add(ordinal)
        elif kind==2:
            assert node&1 and ordinal==count and words[7:9]==(factor,0)
            assert words[:4]==tuple(0x3f600000+i for i in range(4))
            assert words[4:7]==tuple(0x3f700001+i for i in range(3))
            base_nodes.add(node)
        else:
            assert ordinal==count and words[7:9]==(factor,0)
            expected_q=tuple((0x3f600000+i) if node&1 else 0x3f000000+node*0x10000+(count-1)*0x1000+i for i in range(4))
            expected_p=tuple((0x3f700001+i) if node&1 else 0x40000000+node*0x10000+(count-1)*0x1000+i for i in range(3))
            assert words[:4]==expected_q and words[4:7]==expected_p
            final_nodes.add(node)
    assert nodes==set(range(6)) and ordinals=={0,1,2}
    assert base_nodes=={1,3,5} and final_nodes==set(range(6))
    return dict(logical_events=len(raw)//128,site_counts=counts,nodes=sorted(nodes),ordinals=sorted(ordinals),empty_fp=empty)


def one(out,empty):
    out.mkdir(parents=True)
    mode='empty' if empty else 'sentinel'
    executable=HERE/'fixture_blend.exe'
    subprocess.run([str(executable),str(out/'unhooked.json'),'.05',mode],check=True,capture_output=True)
    baseline=json.loads((out/'unhooked.json').read_text())
    host=subprocess.Popen([str(executable),str(out/'host.json'),'3',mode],stdout=subprocess.PIPE,text=True)
    meta=json.loads(host.stdout.readline())
    pid,ticks,module=meta['pid'],meta['creation_ticks'],meta['module_base']
    folder=out/'capture';folder.mkdir()
    try:
        allocation=invoke('--allocate',pid,ticks,payload.SIZE)
        binary=folder/'payload.bin';binary.write_bytes(payload.build(allocation['allocation_base'],module))
        invoke('--capture',pid,ticks,module,allocation['allocation_base'],payload.ENTRY_RVA,
               payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,folder,2)
        cap=json.loads((folder/'CAPTURE.json').read_text())
        assert cap['restored'] and cap['freed'],cap
        with ProcessReader(pid) as reader:
            for site in payload.SITES.values():
                assert reader.read(module+site['rva'],len(site['original']))==site['original']
        analysis=analyze_records(folder,empty)
        assert host.wait(timeout=8)==0
        stats=json.loads((out/'host.json').read_text())
        assert all(value==0 for key,value in stats.items() if key.startswith('wrong_')),stats
        return dict(baseline=baseline,host=stats,capture=cap,analysis=analysis,restore_readback=True)
    finally:
        if host.poll() is None:host.terminate();host.wait()


def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=dict(scope='SYNTHETIC_RAW_CAPTURE_WINDOW_REPLAY_AND_FP_PRESERVATION_NOT_SLERP',
                empty=one(out/'empty',True),sentinel=one(out/'sentinel',False),passed=True,
                payload_source_sha256=hashlib.sha256((HERE/'payload.py').read_bytes()).hexdigest())
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out),empty=result['empty']['analysis'],sentinel=result['sentinel']['analysis']),indent=2))


if __name__=='__main__':main()
