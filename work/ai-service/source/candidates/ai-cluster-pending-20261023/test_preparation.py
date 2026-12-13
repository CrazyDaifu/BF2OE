"""Actual cluster warmup -> owned snapshot -> formal external window in one host."""
from pathlib import Path
import json
import os
import subprocess
import time
import run

HERE=Path(__file__).resolve().parent
def main():
    out=HERE/'preparation-results'/f'{time.time_ns()}-{os.getpid()}';out.mkdir(parents=True)
    host=subprocess.Popen([str(HERE/'fixture_cluster.exe'),str(out/'host.json'),'10','grow'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    services={}
    try:
        m=json.loads(host.stdout.readline());m['aidll_base']=m['module_base']
        with run.observe.helper.ProcessReader(m['pid']) as reader:
            prep,baseline=run.phase(m,reader,1,out/'preparation');specs={}
            for r in prep.requests.values():
                if 'ready_event' in r:
                    e=r['ready_event'];specs[r['graph'],r['selector']&65535]=(r['tree'],r['graph'],r['selector']&65535,e['w2'],e['w3'],e['w4'],e['w5'],0)
            assert specs and baseline['adopted']==0
            snap=run.snapshot(m['pid'],reader.creation_ticks,list(specs.values()),out/'before');maps=run.prepare_graphs(out/'before',snap);clock=run.Clock()
            for key,g in maps.items():services[key]=run.Service(HERE/'worker.exe',g['graph_file'],4,g['generation'],clock)
            tracker,formal=run.phase(m,reader,2,out/'formal',maps,services)
            assert formal['adopted']>=20 and formal['adopted']==formal['output_verified']==formal['released']
            assert formal['counters']['dispatched']==formal['counters']['replies']
        stdout,stderr=host.communicate(timeout=12);assert host.returncode==0,(stdout,stderr)
        report=run.read(out/'host.json');assert report['wrong_fp']==0 and report['fp_config_mask']==63
        run.save(out/'RESULT.json',dict(passed=True,candidate_identity=run.observe.identity(),baseline=baseline,formal=formal,host=report,scope='Artificial sequential phases; no BF2'))
        print(json.dumps(dict(passed=True,out=str(out),adopted=formal['adopted'])))
    finally:
        for s in services.values():s.finish()
        if host.poll() is None:host.terminate();host.wait(timeout=3)
if __name__=='__main__':main()
