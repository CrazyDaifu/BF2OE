"""Real 32-bit native artificial preparation, ring wrap and cleanup checks."""
from pathlib import Path
import json
import os
import subprocess
import time
import sys
import run
import preparation

HERE = Path(__file__).resolve().parent


def main():
    mode = sys.argv[1] if len(sys.argv)>1 else 'normal'
    if mode not in ('normal','grow','empty'):
        raise ValueError(mode)
    out = HERE/'fixture-results'/f'{time.time_ns()}-{os.getpid()}'
    out.mkdir(parents=True)
    host = subprocess.Popen([str(HERE/'fixture_cluster.exe'), str(out/'host.json'), '8', mode],
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        metadata = json.loads(host.stdout.readline())
        metadata['aidll_base'] = metadata['module_base']
        with run.observe.helper.ProcessReader(metadata['pid']) as reader:
            tracker, report = preparation.phase(metadata, reader, 6, out/'preparation')
            assert run.read(out/'preparation'/'ALLOCATED.json')['allocation_base']>=0x80000000
            assert tracker.requests and any('ready_event' in r for r in tracker.requests.values())
            assert report['passed'] and report['adopted']==0 and report['held_requests']==0
            assert report['restore_free_readback'] and not report['reader_state'].get('missed')
            cap = report['capture']
            assert cap['restored'] and cap['freed'] and cap['overwritten_slots']>0, cap
            assert report['raw_overlap_identical']==4096
            for site in run.payload.SITES.values():
                assert reader.read(metadata['module_base']+site['rva'],len(site['original']))==site['original']
        stdout, stderr = host.communicate(timeout=7)
        assert host.returncode==0, (stdout,stderr)
        host_report = run.read(out/'host.json')
        assert host_report['wrong_fp']==0 and host_report['fp_config_mask']==63
        assert host_report['adopted_cycles']==0
        run.save(out/'RESULT.json',dict(passed=True,case=mode,candidate_identity=run.observe.identity(),
                                      summary=report,host=host_report,
                                      scope='Actual native artificial target; no BF2. Preparation-only, zero AI offload.'))
        print(json.dumps(dict(passed=True,case=mode,out=str(out),counter=cap['counter'])))
    finally:
        if host.poll() is None:
            host.terminate();host.wait(timeout=3)


if __name__=='__main__':
    main()
