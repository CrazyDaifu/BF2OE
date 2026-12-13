"""Two-window synthetic producer fixture; only opens its own child process."""
import importlib.util
import json
from pathlib import Path
import struct
import subprocess
import time
import payload

HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location('boundary_fixture_tools',HERE.parent/'ai-boundary-cost-20261021'/'observe.py')
tools=importlib.util.module_from_spec(spec);spec.loader.exec_module(tools)

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    baseline_run=subprocess.run([str(HERE/'fixture_numeric.exe'),str(out/'baseline.json'),'.15'],capture_output=True,text=True)
    assert baseline_run.returncode==0,baseline_run
    baseline=json.loads((out/'baseline.json').read_text())
    assert baseline['leaf_calls']==baseline['calls'] and baseline['filtered_calls']>0,baseline
    clock=tools.probe_clock()
    host=subprocess.Popen([str(HERE/'fixture_numeric.exe'),str(out/'host.json'),'4'],stdout=subprocess.PIPE,text=True)
    meta=json.loads(host.stdout.readline());pid,ticks,module=meta['pid'],meta['creation_ticks'],meta['module_base']
    folder=out/'capture';folder.mkdir();tools.save(folder/'CLOCK.json',clock)
    try:
        allocation=tools.invoke('--allocate',pid,ticks,payload.SIZE)
        binary=folder/'payload.bin';binary.write_bytes(payload.build(allocation['allocation_base'],module))
        tools.invoke('--capture',pid,ticks,module,allocation['allocation_base'],payload.ENTRY_RVA,
                     payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,folder,2)
        cap=json.loads((folder/'CAPTURE.json').read_text());assert cap['restored'] and cap['freed'],cap
        with tools.ProcessReader(pid) as reader:
            for site in payload.SITES.values():assert reader.read(module+site['rva'],len(site['original']))==site['original']
        tools.save(folder/'RESTORE_READBACK.json',{'original_windows_match':True,'windows':2})
        header=(folder/'header.bin').read_bytes();assert struct.unpack_from('<I',header,32)[0]==9
        assert struct.unpack_from('<I',header,36)[0]==0
        raw=(folder/'events.bin').read_bytes();assert len(raw)%128==0
        pending={};pairs=success=failure=0;control_words=set();full_eax=set()
        for index,r in enumerate(struct.iter_unpack('<32I',raw)):
            assert r[0]==index*2+1 and r[16]==index*2+2,r
            assert r[1] in (1,2) and r[7]==payload.SITES[r[1]]['rva'],r
            words=r[8:16]+r[24:32]
            assert words[10]==module+0x3271ca and words[11]==module+0x418b1f,words
            assert words[12]>r[5],words
            key=(r[4],r[5])
            if r[1]==1:
                assert key not in pending
                assert words[:6]==(0x3f800000,0x40000000,0x40400000,0x40800000,0x40a00000,0x40c00000),words
                assert words[6] in (0,1) and words[7:9]==(0x3f000000,0xbf000000),words
                assert words[9]==(0x027f if words[6] else 0x037f),words
                pending[key]=words
            else:
                before=pending.pop(key);mode=before[6]
                assert words[:3]==((0x41000000 if mode else 0x3f000000),0x40e00000,(0xaabbcc01 if mode else 0xaabbcc00)),words
                assert words[3]==before[9] and words[14]==before[14],(before,words)
                control_words.add(words[3]);full_eax.add(words[2]);pairs+=1;success+=mode;failure+=not mode
        assert not pending and pairs>100 and success>0 and failure>0,(pairs,pending)
        assert control_words=={0x027f,0x037f} and full_eax=={0xaabbcc00,0xaabbcc01}
        assert host.wait(timeout=10)==0
        stats=json.loads((out/'host.json').read_text());assert stats['leaf_calls']==stats['calls'] and stats['filtered_calls']>0,stats
        assert all(value==0 for key,value in stats.items() if key.startswith('wrong_')),stats
        result={'passed':True,'scope':'SYNTHETIC_TARGET_PRODUCER_ONLY_NOT_NATIVE_NUMERICAL_EQUIVALENCE','baseline':baseline,'host':stats,
                'pairs':pairs,'success_pairs':success,'failure_partial_write_pairs':failure,'control_words':sorted(control_words),
                'unmatched_lineage_executed_without_records':True,'restore_windows':2,'restored':True,'freed':True}
        tools.save(out/'RESULT.json',result);print(json.dumps({'out':str(out),**result},indent=2))
    finally:
        if host.poll() is None:host.terminate();host.wait()

if __name__=='__main__':main()
