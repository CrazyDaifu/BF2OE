"""Execute our private x86 synthetic path/terminal consumer without BF2 access."""
import json
from pathlib import Path
import subprocess
import time
import qualification
HERE=Path(__file__).resolve().parent

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    result=subprocess.run([str(HERE/'fixture_joint.exe'),str(out/'host.json'),'1.2','cut_terminal'],
        capture_output=True,text=True,timeout=15)
    (out/'stdout.txt').write_text(result.stdout,encoding='utf-8')
    (out/'stderr.txt').write_text(result.stderr,encoding='utf-8')
    assert result.returncode==0,result.stderr
    cluster=json.loads((out/'host.json.cluster.json').read_text())
    local=json.loads((out/'host.json.local.json').read_text())
    assert cluster['cut_native']>0 and cluster['cut_consumed']>0,cluster
    assert cluster['terminal_no_output'] and cluster['terminal_result_preserved'],cluster
    assert not any(v[k] for v in (cluster,local) for k in ('wrong_gp','wrong_fp'))
    (out/'RESULT.json').write_text(json.dumps(dict(passed=True,identity=qualification.identity(),
        scope='Synthetic normal/disabled/intermediate-disabled outcomes; not real native search equivalence.',
        cluster=cluster,local=local),indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out))))

if __name__=='__main__':main()
