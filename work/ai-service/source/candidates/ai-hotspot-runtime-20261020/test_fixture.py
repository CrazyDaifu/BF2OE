import sys,json,subprocess,time,pathlib,struct
ROOT=pathlib.Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parent/'ai-hotspot-observer-20261021'))
import payload
OUT=ROOT/'fixture-results'/'seven-exits';OUT.mkdir(parents=True,exist_ok=True)
OBS=ROOT/'observer.exe'
def invoke(*args,check=True):
 p=subprocess.run([str(OBS),*map(str,args)],capture_output=True,text=True)
 if check and p.returncode:raise RuntimeError((p.returncode,p.stdout,p.stderr))
 return p
host=subprocess.Popen([str(ROOT/'fixture_host.exe'),str(OUT/'host.json'),'12'],stdout=subprocess.PIPE,text=True)
meta=json.loads(host.stdout.readline());pid,ct,base=meta['pid'],meta['creation_ticks'],meta['module_base']
results={"scope":"SYNTHETIC_EXECUTABLE_FIXTURE","metadata":meta}
try:
 bad=invoke('--allocate',pid,ct+1,hex(payload.SIZE),check=False)
 assert bad.returncode!=0 and 'identity mismatch' in bad.stderr
 results['creation_mismatch_rejected']=True
 alloc=json.loads(invoke('--allocate',pid,ct,hex(payload.SIZE)).stdout)['allocation_base']
 binary=OUT/'payload.bin';binary.write_bytes(payload.build(alloc,base))
 # Wrong exact window must fail without writes, then free the uninstalled observer region.
 bad=invoke('--capture',pid,ct,base,alloc,hex(payload.ENTRY_RVA),payload.EXIT_RVA_ARGUMENT,'90'*9,payload.EXIT_HEX_ARGUMENT,binary,OUT/'wrong-window',0.1,check=False)
 assert bad.returncode==2
 rb=json.loads((OUT/'wrong-window'/'CAPTURE.json').read_text())
 assert rb['restored'] and rb['freed']
 results['window_mismatch_rejected_and_freed']=True
 alloc=json.loads(invoke('--allocate',pid,ct,hex(payload.SIZE)).stdout)['allocation_base']
 binary.write_bytes(payload.build(alloc,base))
 got=invoke('--capture',pid,ct,base,alloc,hex(payload.ENTRY_RVA),payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,OUT/'capture',5)
 cap=json.loads((OUT/'capture'/'CAPTURE.json').read_text());assert cap['restored'] and cap['freed'] and cap['captured']>0
 events=(OUT/'capture'/'events.bin').read_bytes();records=[struct.unpack('<16I',events[i:i+64]) for i in range(0,len(events),64)]
 assert all(r[0]==i+1 for i,r in enumerate(records))
 entries=[r for r in records if r[1]==1];exits=[r for r in records if r[1]==2]
 assert entries and exits
 results['capture']=cap;results['committed_events']=len(records);results['entry_events']=len(entries);results['exit_events']=len(exits)
 assert host.wait(timeout=20)==0
 stats=json.loads((OUT/'host.json').read_text());assert stats['incorrect_returns']==0
 results['host']=stats;results['passed']=True
finally:
 if host.poll() is None:host.terminate();host.wait()
(OUT/'RESULT.json').write_text(json.dumps(results,indent=2))
print(json.dumps(results,indent=2))
