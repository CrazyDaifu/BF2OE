"""Artificial process only: lifecycle original-byte, GP/flags/stack/FP differential."""
import hashlib,json,struct,subprocess,sys,time
from collections import Counter
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'ai-minimal-producer-20261020'))
from windows_reader import ProcessReader
import payload
NATIVE=HERE/'observer_timed.exe'
def invoke(*args):
 p=subprocess.run([str(NATIVE),*map(str,args)],capture_output=True,text=True)
 if p.returncode:raise RuntimeError(p.stderr or p.stdout)
 return json.loads(p.stdout)
def analyze(folder,m):
 header=(folder/'header.bin').read_bytes()
 assert struct.unpack_from('<I',header,32)[0]==21
 bad_rows,fx_unavailable=struct.unpack_from('<2I',header,36);assert bad_rows>0 and fx_unavailable==0
 raw=(folder/'events.bin').read_bytes();assert raw and len(raw)%128==0
 cap=json.loads((folder/'CAPTURE.json').read_text());first_seq=struct.unpack_from('<I',raw)[0]
 assert first_seq==max(0,cap['counter']-cap['capacity'])+1
 counts=Counter();cw=set();tags=set();tokens=set();valid_rows=invalid_rows=0
 for i,e in enumerate(struct.iter_unpack('<32I',raw)):
  assert e[0]==first_seq+i*2 and e[16]==first_seq+i*2+1
  for j in (1,2,3,4,5,7):assert e[j]==e[j+16]
  k=e[1];counts[k]+=1;assert e[7]==payload.SITES[k]['rva']
  w=e[8:16]+e[24:32];expected=[0]*16
  expected[0]=m['nav' if k==8 else 'resource']
  if k==1:
   assert w[5] in (1,3)
   expected[1:]=[m['reservation'],m['manager'],m['tree'],0,w[5],0x3f800000,0x40000000,0x40400000,0x40800000,0x40a00000,0x40c00000,m['costobject'],0x11112222,0x33334444,0x55556666]
  else:
   cw.add(w[14]);tag=w[15]&255;tags.add((k,tag));assert w[14] in (0x7f,0x27f,0x37f)
   expected[14:]=[w[14],(0x3800<<8|128) if tag==128 else (0x3000<<8|192) if tag==192 else 0]
   if k==2:
    assert w[6] in (1,3)
    expected[1:7]=[m['tree'],2,m['rows'],m['neighbors'],0,w[6]];expected[13]=m['costobject']
    if w[6]==1:
     expected[7:13]=[0x12340205,0,0xabcd0302,5,0x3f400000,0x3fc00000];valid_rows+=1
    else:invalid_rows+=1
   elif k==8:
    expected[1:7]=[1,0x33333333,m['primary'],0x22222222,0x11111111,5]
    expected[10]=0x99aabbcc;expected[12]=m['native_sp']
   else:
    state,iteration=(2,18) if k==4 and w[1]==2 else (0,17)
    expected[1:9]=[state,iteration,m['reservation'],0x12345678,0,0xffffffff,m['manager'],m['tree']]
    expected[12]=m['native_sp'];expected[13]=0x87654321 if k==4 and state==2 else m['resource']
    if k in (3,4):expected[9:12]=[1,m['engine'],m['list']]
    elif k==5:
     assert w[4] in m['roots'];expected[4]=w[4];expected[9:11]=[1,m['nav']]
    elif k in (6,7):
     expected[9]=m['list']
     if k==6:
      assert w[10] in (m['reservation'],m['reservation']+4);tokens.add(w[10]);expected[10:12]=[w[10],0x11223344]
     else:
      assert w[11] in (m['reservation'],m['reservation']+4);expected[10:12]=[m['reservation'],w[11]]
  assert list(w)==expected,(k,list(map(hex,w)),list(map(hex,expected)))
 assert set(counts)==set(range(1,9)) and cw=={0x7f,0x27f,0x37f}
 assert tokens=={m['reservation'],m['reservation']+4} and valid_rows and invalid_rows
 assert bad_rows>=invalid_rows if cap['overwritten_slots'] else bad_rows==invalid_rows,(bad_rows,invalid_rows)
 for k in range(2,9):assert {t for q,t in tags if q==k}==({128,192} if k==3 else {0,128})
 return dict(logical_events=len(raw)//128,site_counts=dict(counts),controls=sorted(cw),bad_rows=bad_rows,valid_rows=valid_rows,invalid_rows=invalid_rows,all_16_words_checked=True,release_equal_and_mismatch=True)
def analyze_paths(folder,m):
 import observe
 raw=(folder/'events.bin').read_bytes();events=[]
 for ei,e in enumerate(struct.iter_unpack('<32I',raw)):
  w=e[8:16]+e[24:32];events.append(dict(epoch=(e[0]-1)//payload.CAPACITY,index=ei,kind=e[1],tid=e[4],**dict(zip(payload.PAYLOAD_FIELDS,w))))
 result=observe.decode_paths(folder,events)
 paths=json.loads((folder/'NATIVE_PATHS.json').read_text())
 assert len(paths)==payload.PATH_CAPACITY and result['overwritten']>0 and result['unassociated']==0
 cases=set()
 for p in paths:
  c=m['roots'].index(p['result_pointer']);cases.add(c)
  n=(3,0,201,202,3)[c];expected_count=min(n,201) if c!=4 else 201
  assert len(p['nodes'])==expected_count
  assert p['truncated']==(c in (3,4))
  slot=p['sequence']-1;slot%=payload.PATH_CAPACITY
  blob=(folder/'paths.bin').read_bytes()[slot*payload.PATH_STRIDE:(slot+1)*payload.PATH_STRIDE]
  head=struct.unpack_from('<16I',blob)
  assert head[2:6]==(m['resource'],m['manager'],m['tree'],m['roots'][c])
  assert head[6]==expected_count and head[9]==(1 if c==1 else 2 if c in (3,4) else 0)
  assert head[10:]==(0,)*6
  expected_nodes=[]
  for j in range(expected_count):
   i=(n-1-j)%n if c==4 else n-1-j
   address=m['nodes']+(c*202+i)*44
   parent=m['nodes']+(c*202+i-1)*44 if i else m['nodes']+(c*202+n-1)*44 if c==4 else 0
   expected_nodes.append((address,0x10000000+c*1000+i,0x20000000+i,parent,0x30000000+i,i%2,0x3f800000+i,0x40000000+i,i,0x40400000+i,0x40800000+i,0x40a00000+i))
  assert list(struct.iter_unpack('<12I',blob[64:64+expected_count*48]))==expected_nodes
  expected_tail=expected_nodes[-1][3] if expected_nodes else 0
  assert head[7]==expected_tail
 assert cases==set(range(5)),cases
 return dict(**result,all_five_cases=True,full_raw_nodes_checked=True)
def main():
 out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
 exe=HERE/'fixture_astar.exe'
 subprocess.run([str(exe),str(out/'baseline.json'),'.1'],check=True,capture_output=True)
 host=subprocess.Popen([str(exe),str(out/'host.json'),'9'],stdout=subprocess.PIPE,text=True)
 meta=json.loads(host.stdout.readline());folder=out/'capture';folder.mkdir()
 try:
  pid,ticks,module=meta['pid'],meta['creation_ticks'],meta['module_base']
  allocation=invoke('--allocate',pid,ticks,payload.SIZE)['allocation_base']
  assert 0x80000000<=allocation<=0x100000000-payload.SIZE,hex(allocation)
  binary=folder/'payload.bin';binary.write_bytes(payload.build(allocation,module))
  invoke('--capture',pid,ticks,module,allocation,payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,folder,5)
  cap=json.loads((folder/'CAPTURE.json').read_text());assert cap['restored'] and cap['freed'],cap
  assert cap['requested_seconds']==5 and cap['elapsed_seconds']>=5 and cap['capture_mode']=='TIMED_RING' and cap['overwritten_slots']>0,cap
  with ProcessReader(pid) as reader:
   for s in payload.SITES.values():assert reader.read(module+s['rva'],len(s['original']))==s['original']
  assert host.wait(timeout=10)==0
  analysis=analyze(folder,meta)
  analysis['paths']=analyze_paths(folder,meta)
  stats=json.loads((out/'host.json').read_text());baseline=json.loads((out/'baseline.json').read_text())
  assert all(v==0 for k,v in stats.items() if k.startswith('wrong_')),stats
  identity={n:hashlib.sha256((HERE/n).read_bytes()).hexdigest() for n in ('payload.py','fixture_astar.cpp','fixture_astar.exe')}
  result=dict(passed=True,allocation_base=allocation,high_address_execution=True,metadata=meta,capture=cap,analysis=analysis,host=stats,baseline=baseline,restore_readback=True,identity=identity,candidate_identity=dict(payload_sha256=identity['payload.py'],owner_sha256=hashlib.sha256(NATIVE.read_bytes()).hexdigest()),scope='Artificial original windows and baseline differential GP/flags/ESP at allocation above 2 GiB; release equal/mismatch; three x87 precision controls with empty/live stack; live ST80/XMM/MXCSR preserved. FIP/FDP not claimed identical.')
  (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps(dict(passed=True,out=str(out),analysis=analysis,host=stats),indent=2))
 finally:
  if host.poll() is None:host.terminate();host.wait(timeout=3)
if __name__=='__main__':main()




