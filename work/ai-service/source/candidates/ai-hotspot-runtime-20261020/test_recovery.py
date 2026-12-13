import sys,json,subprocess,time,pathlib
ROOT=pathlib.Path(__file__).resolve().parent
sys.path.insert(0,str(ROOT.parent/'ai-hotspot-observer-20261021'))
import payload
sys.path.insert(0,str(ROOT.parent/'ai-minimal-producer-20261020'))
from windows_reader import ProcessReader
OUT=ROOT/'fixture-results'/'seven-exits'/'interrupted';OUT.mkdir(parents=True,exist_ok=True)
OBS=ROOT/'observer.exe'
def cmd(*a):return [str(OBS),*map(str,a)]
def run(*a):return subprocess.run(cmd(*a),capture_output=True,text=True)
host=subprocess.Popen([str(ROOT/'fixture_host.exe'),str(OUT/'host.json'),'6'],stdout=subprocess.PIPE,text=True)
m=json.loads(host.stdout.readline());pid,ct,mod=m['pid'],m['creation_ticks'],m['module_base'];alloc=None;p=None
try:
 alloc=json.loads(run('--allocate',pid,ct,hex(payload.SIZE)).stdout)['allocation_base'];b=OUT/'payload.bin';b.write_bytes(payload.build(alloc,mod))
 args=[pid,ct,mod,alloc,hex(payload.ENTRY_RVA),payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT]
 p=subprocess.Popen(cmd('--capture',*args,b,OUT/'capture',30),stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
 deadline=time.monotonic()+3
 while not (OUT/'capture'/'recovery.json').exists():
  assert time.monotonic()<deadline;time.sleep(.01)
 with ProcessReader(pid) as reader:
  while reader.read(alloc+12,4) != b'\x01\x00\x00\x00':
   assert time.monotonic()<deadline;time.sleep(.001)
 assert p.poll() is None;p.kill();p.wait()
 free=run('--free',pid,ct,alloc);assert free.returncode!=0 and 'use recovery' in free.stderr
 recover=run('--recover',*args,OUT/'recovery');assert recover.returncode==0,(recover.stdout,recover.stderr)
 rec=json.loads((OUT/'recovery'/'RECOVERY.json').read_text());assert rec['restored'] and rec['freed']
 assert host.wait(timeout=10)==0
 stats=json.loads((OUT/'host.json').read_text());assert stats['incorrect_returns']==0
 result={'scope':'SYNTHETIC_EXECUTABLE_FIXTURE','interrupted_installed_observer_recovered':True,'unsafe_free_refused':True,'recovery':rec,'host':stats,'passed':True}
 (OUT/'RESULT.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
finally:
 if p and p.poll() is None:p.kill();p.wait()
 if host.poll() is None:host.terminate();host.wait()
