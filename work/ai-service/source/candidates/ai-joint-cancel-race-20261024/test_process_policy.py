"""Real read-only DEP gate against two owned x86 fixtures; never BF2."""
import json
from pathlib import Path
import subprocess
import time

from process_policy import require_owner_read_policy

HERE=Path(__file__).resolve().parent


def main():
    out=HERE/'policy-fixture-results'/str(time.time_ns())
    out.mkdir(parents=True)
    results=[]
    for enabled,exe in ((False,HERE.parent/'ai-material-fixture-20261024/fixture_joint.exe'),
            (True,HERE.parent/'ai-joint-structured-20261024/fixture_joint.exe')):
        child=subprocess.Popen([str(exe),str(out/f'host-{enabled}.json'),'3','normal'],
            stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
        try:
            metadata=json.loads(child.stdout.readline())['local']
            pid,ticks=metadata['pid'],metadata['creation_ticks']
            caught=None;policy=None
            try:policy=require_owner_read_policy(pid,ticks)
            except RuntimeError as exc:caught=str(exc)
            assert bool(caught)==enabled,(enabled,caught,policy)
            try:require_owner_read_policy(pid,ticks+1)
            except ValueError:pass
            else:raise AssertionError('PID creation mismatch was not rejected')
            stdout,stderr=child.communicate(timeout=8)
            assert child.returncode==0,(stdout,stderr)
            results.append(dict(depEnabled=enabled,accepted=not bool(caught),error=caught,policy=policy))
        finally:
            if child.poll() is None:
                child.terminate()  # Owned artificial target only.
                child.communicate(timeout=5)
    (out/'RESULT.json').write_text(json.dumps(dict(passed=True,cases=results,
        scope='Read-only real DEP query and process creation binding; no process-policy changes.'),
        ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,out=str(out),cases=results),ensure_ascii=False))


if __name__=='__main__':main()
