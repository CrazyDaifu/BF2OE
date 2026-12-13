"""Capture an explicitly supplied artificial host, never discovers BF2."""
import json
from pathlib import Path
import subprocess
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'ai-path-expanded-20261023'))
import observe
observe.NATIVE=Path(__file__).resolve().parent.parent/'ai-joint-offload-20261023/local/observer_timed.exe'
import payload


def main():
    out=Path(sys.argv[1]);metadata=json.loads(Path(sys.argv[2]).read_text(encoding='utf-8'))
    seconds=float(sys.argv[3]);out.mkdir(parents=True,exist_ok=True)
    print('Results: '+str(out),flush=True)
    save=observe.save;m=metadata
    save(out/'EXPECTATION.json',dict(identity=dict(aidll_base=m['module_base']),scope='ARTIFICIAL_ONLY'))
    save(out/'CLOCK.json',observe.helper.probe_clock())
    a=observe.invoke('--allocate',m['pid'],m['creation_ticks'],payload.SIZE)
    binary=out/'payload.bin';binary.write_bytes(payload.build(a['allocation_base'],m['module_base']))
    save(out/'ALLOCATED.json',a)
    p=subprocess.run([str(observe.NATIVE),*map(str,('--capture',m['pid'],m['creation_ticks'],m['module_base'],
        a['allocation_base'],payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),
        payload.EXIT_HEX_ARGUMENT,binary,out,seconds))],capture_output=True,text=True)
    (out/'native.stdout.txt').write_text(p.stdout,encoding='utf-8');(out/'native.stderr.txt').write_text(p.stderr,encoding='utf-8')
    if p.returncode:raise RuntimeError(f'artificial capture failed: {p.stdout} {p.stderr}')
    with observe.helper.ProcessReader(m['pid']) as reader:
        matches=all(reader.read(m['module_base']+s['rva'],len(s['original']))==s['original'] for s in payload.SITES.values())
    save(out/'RESTORE_READBACK.json',dict(original_windows_match=matches,hook_windows=len(payload.SITES)))
    if not matches:raise ValueError('artificial hook restore mismatch')
    observe.analyze(out)


if __name__=='__main__':main()
