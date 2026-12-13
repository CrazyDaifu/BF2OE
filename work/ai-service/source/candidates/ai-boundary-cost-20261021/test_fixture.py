"""Test paired clocks and copied stack vectors without touching BF2."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import time
import observe
import payload

HERE=Path(__file__).resolve().parent
out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
clock=observe.probe_clock();observe.save(out/'CLOCK.json',clock)
mutate='--mutate' in sys.argv
host=subprocess.Popen([str(HERE/'fixture_boundary.exe'),str(out/'host.json'),'4']+(['mutate'] if mutate else []),stdout=subprocess.PIPE,text=True)
meta=json.loads(host.stdout.readline());pid,ticks,module=meta['pid'],meta['creation_ticks'],meta['module_base']


def capture(folder,expected,seconds):
    folder.mkdir(exist_ok=True);observe.save(folder/'CLOCK.json',clock)
    allocation=observe.invoke('--allocate',pid,ticks,payload.SIZE)
    binary=folder/'payload.bin';binary.write_bytes(payload.build(allocation['allocation_base'],module,expected_targets=expected))
    observe.invoke('--capture',pid,ticks,module,allocation['allocation_base'],payload.ENTRY_RVA,
                   payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,folder,seconds)
    cap=json.loads((folder/'CAPTURE.json').read_text());assert cap['restored'] and cap['freed']
    return observe.analyze(folder)


try:
    targets={1:module+0x1000,3:module+0x2000,4:module+0x3000}
    # A mismatching target must reject attribution while executing the real call.
    mismatch={'target_mismatches':None}
    if not mutate:
        mismatch=capture(out/'mismatch',{**targets,1:module+0x1001},.1)
        assert mismatch['target_mismatches']>0
    result=capture(out/'capture',targets,2)
    assert result['paired_calls']>=2046 and not result['invalid_records'] and not result['target_mismatches'],result
    assert result['snapshot_pairs']==result['paired_calls'],result
    assert result['input_changed_pairs']==(result['by_path']['grid_begin']['pairs'] if mutate else 0),result
    assert len(result['by_path'])==3,result
    expected=struct.unpack('<6I',struct.pack('<6f',1,2,3,4,5,6))
    for r in struct.iter_unpack('<16I',(out/'capture'/'events.bin').read_bytes()):
        words=expected
        if mutate and r[1]==2:
            words=(struct.unpack('<I',struct.pack('<f',1.5))[0],*expected[1:])
        assert r[15]&1 and r[8:14]==words
    assert host.wait(timeout=10)==0
    stats=json.loads((out/'host.json').read_text())
    assert all(stats[k]==0 for k in ('wrong_returns','wrong_return_pc','wrong_inputs','wrong_stack','wrong_output','wrong_x87')),stats
    assert stats.get('wrong_mutation',0)==0,stats
    observe.save(out/'RESULT.json',{'scope':'SYNTHETIC_PAIRED_STACK_INPUT_AND_CLOCK_FIXTURE','passed':True,
                                   'mutation_mode':mutate,'analysis':result,'mismatch_target_count':mismatch['target_mismatches'],'host':stats})
    print(json.dumps({'passed':True,'pairs':result['paired_calls'],'snapshot_pairs':result['snapshot_pairs'],
                     'input_changed_pairs':result['input_changed_pairs'],'by_path':result['by_path'],'mismatch_count':mismatch['target_mismatches'],
                     'host':stats,'out':str(out)},indent=2))
finally:
    if host.poll() is None:host.terminate();host.wait()
