"""Artificial dual-resource native path pool/reuse and cleanup verification."""
import hashlib,json,struct,subprocess,sys,time
from collections import Counter
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'ai-minimal-producer-20261020'))
from windows_reader import ProcessReader
import payload,mailbox
def readall(reader,address,size):
 out=bytearray()
 for off in range(0,size,4096):
  b=reader.read(address+off,min(4096,size-off))
  if b is None:raise RuntimeError('artificial read failed')
  out.extend(b)
 return bytes(out)
def expected_rows(count=201,start=0,goal=1,xyz=(0x3f800000,0x40000000,0x40400000,0x40800000,0x40a00000,0x40c00000)):
 rows=[]
 for i in range(count):
  poly=start if i==0 else goal if i==count-1 else i&1
  pos=list(xyz[:3]) if i==0 else list(xyz[3:]) if i==count-1 else [0x3f800000+i,0x40000000+i,0x40400000+i]
  rows.append([poly,rows[-1][0] if rows else 0xffffffff,*pos])
 return rows

def assert_output(proof):
 assert proof['output_row_count']==201 and proof['output_cost_bits']==0x3fc00000
 assert [[r['polygon_id'],r['previous_polygon_id'],*r['xyz_bits']] for r in proof['output_rows']]==expected_rows()

def packet(reader,base,m,ready,case,slot=0):
 data=bytearray(mailbox.SIZE);g=readall(reader,base+mailbox.GENERATION,mailbox.GEN_COUNT*mailbox.GEN_STRIDE)
 entries=[struct.unpack_from('<8I',g,i*32) for i in range(64) if struct.unpack_from('<I',g,i*32)[0]==m['resource']]
 assert len(entries)==1;resource,tid,seq,owner,startptr,goalptr,manager,_=entries[0]
 assert seq==ready['sequence']
 start=struct.unpack('<I',readall(reader,startptr+16,4))[0];goal=struct.unpack('<I',readall(reader,goalptr+16,4))[0]
 xyz=struct.unpack('<6I',readall(reader,startptr+32,12)+readall(reader,goalptr+32,12))
 nodebase=mailbox.slot_address(base,slot)+mailbox.NODES
 count=202 if case=='over_limit202' else 201
 values=dict(state=1,cookie=seq or 1,resource=resource,tid=tid,ready_sequence=seq,owner=owner,manager=manager,tree=m['tree'],cost_object=m['costobject'],polygon_count=2,polygon_pointer=m['rows'],neighbor_pointer=m['neighbors'],node_count=count,cost_count=4,flag34=0,config2c=0,config30=0,result_node=nodebase+(count-1)*mailbox.NODE_STRIDE,cost_begin=m['costbegin'],cost_end=m['costend'],start_pointer=startptr,goal_pointer=goalptr,start=start,goal=goal)
 config=struct.unpack('<3I',readall(reader,manager+0x2c,12))
 values.update(config2c=config[0],config30=config[1],flag34=config[2])
 def tree_keys(pointer,region):
  if not pointer:return []
  head,size=struct.unpack('<2I',readall(reader,pointer+4,8));root=struct.unpack('<I',readall(reader,head+4,4))[0];keys=[]
  def visit(node):
   if node==head:return
   raw=readall(reader,node,16 if region else 20);left,_,right=struct.unpack_from('<3I',raw);visit(left);keys.append(struct.unpack_from('<H' if region else '<I',raw,12)[0]);visit(right)
  visit(root);assert len(keys)==size;return keys
 for ptr,region,offset,field in ((config[0],False,mailbox.ALT_KEYS,'alternate_count'),(config[1],True,mailbox.REGION_KEYS,'region_count')):
  keys=tree_keys(ptr,region);values[field]=len(keys)
  for i,key in enumerate(keys):struct.pack_into('<I',data,offset+i*4,key)
 for key,value in values.items():struct.pack_into('<I',data,mailbox.FIELDS[key],value)
 struct.pack_into('<6I',data,0x64,*xyz)
 for i,row in enumerate(expected_rows(count,start,goal,xyz)):
  parent=nodebase+(i-1)*mailbox.NODE_STRIDE if i else 0
  words=(0,0,parent,parent,row[0],0 if not i else 0x3fc00000,0x3fc00000,i,*row[2:])
  struct.pack_into('<11I',data,mailbox.NODES+i*mailbox.NODE_STRIDE,*words)
 words={}
 def add(address,n):
  raw=readall(reader,address,n)
  for j in range(0,n,4):words[address+j]=struct.unpack_from('<I',raw,j)[0]
 # Owned geometry, not just endpoint material; all values remain toy process data.
 tree=readall(reader,m['tree'],0x9c)
 for i,stride in ((1,20),(3,12),(4,4),(5,4)):
  count=struct.unpack_from('<I',tree,0x64+4*i)[0];pointer=struct.unpack_from('<I',tree,0x7c+4*i)[0];add(pointer,count*stride)
 for p in (startptr,goalptr):add(p+16,4);add(p+32,12)
 add(m['check_words'],m['check_count']*4)
 struct.pack_into('<I',data,mailbox.FIELDS['word_count'],len(words))
 checks=mailbox.encode_checks(words)
 struct.pack_into('<I',data,mailbox.FIELDS['check_bytes'],len(checks))
 data[mailbox.WORDCHECKS:mailbox.WORDCHECKS+len(checks)]=checks
 assert len(mailbox.decode_checks(data))==len(words)>2048
 costptrs=struct.unpack('<4I',readall(reader,m['costbegin'],16))
 for i,p in enumerate(costptrs):struct.pack_into('<2I',data,mailbox.COSTS+i*8,p,struct.unpack('<I',readall(reader,p,4))[0])
 if case=='generation':struct.pack_into('<I',data,mailbox.FIELDS['ready_sequence'],seq+2)
 elif case=='owner':struct.pack_into('<I',data,mailbox.FIELDS['owner'],owner+1)
 elif case=='config':struct.pack_into('<I',data,mailbox.FIELDS['config2c'],1)
 elif case=='content':struct.pack_into('<I',data,mailbox.WORDCHECKS+8,struct.unpack_from('<I',data,mailbox.WORDCHECKS+8)[0]^1)
 elif case=='cost':struct.pack_into('<I',data,mailbox.COSTS+4,struct.unpack_from('<I',data,mailbox.COSTS+4)[0]^1)
 elif case=='short':data=data[:-4]
 elif case=='sets_count':struct.pack_into('<I',data,mailbox.FIELDS['alternate_count'],4)
 elif case=='sets_key':struct.pack_into('<I',data,mailbox.ALT_KEYS+4,10)
 elif case=='sets_region':struct.pack_into('<I',data,mailbox.REGION_KEYS,0x1235)
 elif case=='sets_order':struct.pack_into('<I',data,mailbox.ALT_KEYS+4,7)
 elif case.startswith('checks_'):
  begin=mailbox.WORDCHECKS;off=begin;blocks=[]
  while off<begin+len(checks):
   address,count=struct.unpack_from('<2I',data,off);blocks.append((off,address,count));off+=8+count*4
  if case=='checks_zero':struct.pack_into('<I',data,begin+4,0)
  elif case=='checks_count_overflow':struct.pack_into('<I',data,begin+4,0xffffffff)
  elif case=='checks_truncated':struct.pack_into('<I',data,mailbox.FIELDS['check_bytes'],len(checks)-4)
  elif case=='checks_trailing':struct.pack_into('<I',data,mailbox.FIELDS['check_bytes'],len(checks)+4)
  elif case=='checks_unaligned':struct.pack_into('<I',data,begin,blocks[0][1]+1)
  elif case=='checks_wrap':struct.pack_into('<2I',data,begin,0xfffffffc,2)
  elif case=='checks_sum':struct.pack_into('<I',data,mailbox.FIELDS['word_count'],len(words)+1)
  elif case=='checks_content_late':
   at,address,count=max(blocks,key=lambda x:x[2]);last=at+8+(count-1)*4;struct.pack_into('<I',data,last,struct.unpack_from('<I',data,last)[0]^1)
  elif case=='checks_boundary':struct.pack_into('<I',data,mailbox.FIELDS['check_bytes'],mailbox.COSTS-mailbox.WORDCHECKS+4)
  else:raise ValueError(case)
 return bytes(data)
def invoke(*args,check=True):
 p=subprocess.run([str(HERE/'observer_timed.exe'),*map(str,args)],capture_output=True,text=True)
 if p.returncode and check:raise RuntimeError(p.stderr or p.stdout)
 return json.loads(p.stdout) if not p.returncode else dict(ok=False,error=p.stderr or p.stdout,returncode=p.returncode)
class Publisher:
 def __init__(self,m,base):
  self.p=subprocess.Popen([str(HERE/'observer_timed.exe'),'--publisher-service',str(m['pid']),str(m['creation_ticks']),str(base)],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  self.ready=json.loads(self.p.stdout.readline());assert self.ready['ready'];self.closed=False
 def op(self,op,slot=0,cookie=0,blob=b''):
  body=struct.pack('<3I',op,slot,cookie)+blob;self.p.stdin.write(struct.pack('<I',len(body))+body);self.p.stdin.flush()
  raw=self.p.stdout.readline()
  if not raw:raise RuntimeError(self.p.stderr.read().decode('utf-8','replace'))
  return json.loads(raw)
 def done(self):
  if self.closed:return
  r=self.op(3);assert r['ok'] and r['publisher_done'];self.closed=True;assert self.p.wait(timeout=3)==0;return r
 def eof(self):
  self.p.stdin.close();self.p.wait(timeout=3);self.closed=True

def events(reader,base,state):
 h=reader.read(base,64)
 if h is None:raise RuntimeError('allocation unavailable')
 if h[:8]!=b'BF2HSP01':return []
 assert struct.unpack_from('<I',h,32)[0]==26
 counter=struct.unpack_from('<I',h,16)[0];assert counter<payload.CAPACITY
 result=[];seq=state.setdefault('next',1)
 while seq+1<=counter:
  address=base+payload.EVENTS+(seq-1)*64;a=readall(reader,address,128);b=readall(reader,address,128)
  if a!=b:break
  e=struct.unpack('<32I',a)
  if e[0]!=seq or e[16]!=seq+1:break
  assert all(e[i]==e[i+16] for i in (1,2,3,4,5,7))
  w=e[8:16]+e[24:32];result.append(dict(sequence=seq,sequence_extended=seq,kind=e[1],tid=e[4],aux=e[22],tsc=e[2]|e[3]<<32,raw=a,**dict(zip(payload.PAYLOAD_FIELDS,w))));seq+=2
 state['next']=seq;return result

def run_case(root,case):
 folder=root/case;folder.mkdir()
 seconds=3.2 if case=='continuous' else 1.6 if case=='errors' else 1.0 if case in ('cancel','late_commit') else .7
 host_seconds=16 if case=='held_adopted' else 15 if case=='no_ack' else seconds+1.0
 mode=('sets' if case in ('sets_count','sets_key','sets_region','sets_order') else case) if case in ('pending','pending_maxiter','pending_maxdepth','raw2','raw3') or case.startswith('sets') else 'cancel' if case=='cancel' else 'mismatch' if case=='errors' else 'held_adopted' if case=='held_adopted' else 'normal'
 host=subprocess.Popen([str(HERE/'fixture_consumer.exe'),str(folder/'host.json'),str(host_seconds),mode],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
 m=json.loads(host.stdout.readline());owner=None;pub=None;base=None;acked=False;proofs=[];published=[];state={};stream=[];slots={};next_slot=0;last_cookies={};ready_by_resource={};advance_controls={};counts=Counter();cached_late=None;late_sent=False;old_gen_reject=False;active_tests=False;wrongcookie_test=False;oldcookie_tests=0
 report={}
 try:
  base=invoke('--allocate',m['pid'],m['creation_ticks'],payload.SIZE)['allocation_base'];binary=folder/'payload.bin';binary.write_bytes(payload.build(base,m['module_base']))
  cmd=['--capture',m['pid'],m['creation_ticks'],m['module_base'],base,payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,binary,folder,seconds]
  owner=subprocess.Popen([str(HERE/'observer_timed.exe'),*map(str,cmd)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
  with ProcessReader(m['pid']) as reader:
   until=time.monotonic()+19
   while owner.poll() is None:
    if time.monotonic()>until:raise TimeoutError(case)
    h=reader.read(base,0x54)
    if h is None:
     if acked:break
     raise RuntimeError('unexpected allocation disappearance')
    if h[:8]!=b'BF2HSP01' or struct.unpack_from('<I',h,0x44)[0]!=2:
     time.sleep(.001);continue
    if pub is None:pub=Publisher(m,base)
    batch=events(reader,base,state);stream.extend(batch)
    for e in batch:
     if e['kind']==2:ready_by_resource[e['w0']]=e['sequence']
     if e['kind']==3:
      rid=ready_by_resource.get(e['w0']);advance_controls[(e['w0'],rid)]=(e['w14'],e['w15']&255)
    # Recycle only terminal entries, preserving proof before state0 publication.
    if not pub.closed:
     for index,info in list(slots.items()):
      raw=readall(reader,mailbox.slot_address(base,index),mailbox.SIZE);proof=mailbox.decode(raw)
      if proof['state'] in (4,5):
       if not wrongcookie_test:
        bad=pub.op(2,index,info['cookie']+1);assert not bad['ok'] and not bad['state_changed'];wrongcookie_test=True
       reply=pub.op(2,index,info['cookie']);assert reply['ok'] and reply['state_after']==0
       proof=mailbox.decode(bytes.fromhex(reply['proof_hex']));proof['slot_index']=index;proofs.append(proof);last_cookies[index]=info['cookie'];del slots[index]
       if proof['adopted_count']:
        assert proof['state']==4 and proof['consume_post_count']==1 and proof['skip_count']==1 and proof['release_count']==1 and proof['proof_error']==0,proof
        assert_output(proof)
        assert proof['result_after_release']==0 and proof['scratch_begin_after_release']==proof['scratch_end_after_release']
       if case=='errors' and proof['state']==5:old_gen_reject=True
      elif proof['state']==3 and proof['adopt_committed'] and case=='errors' and not active_tests:
       bad=pub.op(2,index,info['cookie']);assert not bad['ok'] and not bad['state_changed']
       bad=pub.op(1,index,info['cookie'],info['blob']);assert not bad['ok'] and not bad['state_changed'];active_tests=True
    stopping=bool(struct.unpack_from('<I',h,0x4c)[0])
    if stopping and not acked and struct.unpack_from('<I',h,0x50)[0]:
     report['logger_quiescent_counter']=struct.unpack_from('<I',h,16)[0]
     time.sleep(.003)
     final_header=readall(reader,base,0x54);assert struct.unpack_from('<I',final_header,16)[0]==report['logger_quiescent_counter']
     if case=='no_ack':pub.eof();acked=True;report['eof_without_done']=True
     else:report['publisher_done']=pub.done();acked=True
    if stopping:
     time.sleep(.002);continue
    if not pub.closed:
     targets=[]
     for e in batch:
      if e['kind']!=2:continue
      mm=dict(m)
      if e['w0']==m['resource2']:mm.update(resource=m['resource2'],manager=m['manager2'],owner=m['owner2'])
      if case=='late_commit':
       if cached_late is None:cached_late=(e,mm,packet(reader,base,mm,e,'normal',0))
       continue
      targets.append((e,mm))
     if case=='late_commit' and cached_late and not late_sent and any(e['kind']==7 and e['w0']==cached_late[0]['w0'] for e in batch):
      targets=[cached_late[:2]];late_sent=True
     for e,mm in targets:
      # Rotate through all8 slots, revisiting each with a new generation cookie.
      free=next((i for offset in range(8) if (i:=(next_slot+offset)%8) not in slots),None)
      if free is None:counts['no_slot']+=1;continue
      index=free;next_slot=(index+1)%8
      if case=='late_commit':blob=cached_late[2];assert index==0
      else:blob=packet(reader,base,mm,e,'generation' if case=='errors' and mm['resource']==m['resource'] else case if case=='over_limit202' or case.startswith('checks_') or case.startswith('sets_') else 'normal',index)
      cookie=struct.unpack_from('<I',blob,4)[0]
      reply=pub.op(1,index,cookie,blob)
      if not reply['ok']:
       stopped=readall(reader,base,0x50);assert struct.unpack_from('<I',stopped,0x4c)[0] and not reply['state_changed'],reply
       counts['stop_race_rejected']+=1;break
      slots[index]=dict(cookie=cookie,blob=blob,resource=mm['resource'],ready_sequence=e['sequence'])
      published.append(dict(slot_index=index,cookie=cookie,resource=mm['resource'],ready_sequence=e['sequence']))
      if index in last_cookies:
       bad=pub.op(2,index,last_cookies[index]);assert not bad['ok'] and not bad['state_changed'];oldcookie_tests+=1
    time.sleep(.001)
  stdout,stderr=owner.communicate(timeout=15);cap=json.loads((folder/'CAPTURE.json').read_text());report['capture']=cap
  if case in ('no_ack','held_adopted'):
   assert owner.returncode!=0 and not cap['restored'] and not cap['freed'],cap
   with ProcessReader(m['pid']) as reader:
    h=readall(reader,base,0x50);pin=struct.unpack_from('<I',h,0x48)[0];raw=readall(reader,base+mailbox.SLOTS,8*mailbox.SIZE);live=[mailbox.decode(raw[i*mailbox.SIZE:(i+1)*mailbox.SIZE]) for i in range(8)]
    report['retained_pin']=pin;report['retained_states']=[p['state'] for p in live]
    if case=='no_ack':assert pin==1;invoke('--publisher-done',m['pid'],m['creation_ticks'],base)
    else:
     assert pin==0 and any(p['state']==3 and p['adopted_count']==1 for p in live)
     end=time.monotonic()+5
     while any(struct.unpack('<I',readall(reader,mailbox.slot_address(base,i),4))[0]==3 for i in range(8)):
      if time.monotonic()>end:raise TimeoutError('held pool request still active')
      time.sleep(.005)
   report['recovery']=invoke('--recover',m['pid'],m['creation_ticks'],m['module_base'],base,payload.ENTRY_RVA,payload.EXIT_RVA_ARGUMENT,payload.ENTRY_ORIGINAL.hex(),payload.EXIT_HEX_ARGUMENT,folder)
   assert report['recovery']['freed'] and report['recovery']['restored']
  else:assert owner.returncode==0 and cap['restored'] and cap['freed'],(cap,stderr)
  with ProcessReader(m['pid']) as reader:
   assert all(reader.read(m['module_base']+s['rva'],len(s['original']))==s['original'] for s in payload.SITES.values())
  if case=='no_ack':host.terminate();host.wait(timeout=3)
  else:
   assert host.wait(timeout=6)==0,host.stderr.read();stats=json.loads((folder/'host.json').read_text());assert all(v==0 for k,v in stats.items() if k.startswith('wrong_')),stats;report['host']=stats
  adopted=[p for p in proofs if p['adopted_count']]
  fp=Counter(advance_controls[p['resource'],p['ready_sequence']] for p in adopted)
  if case=='continuous':
   assert len(adopted)>=20 and {p['resource'] for p in adopted}=={m['resource'],m['resource2']}
   assert len({p['slot_index'] for p in adopted})==8 and oldcookie_tests>0
   assert set(fp)=={(cw,tag) for cw in (0x7f,0x27f,0x37f) for tag in (128,192)},fp
   assert stats['adopted_cycles']==len(adopted) and stats['adoptions1']>0 and stats['adoptions2']>0 and stats['native_calls']>0 and stats['reverse_pairs']>10
   assert len(stats['adoption_log'])==len(adopted)
   for log in stats['adoption_log']:assert log['cost']==0x3fc00000 and log['rows']==expected_rows()
  if case=='errors':assert old_gen_reject and active_tests and wrongcookie_test
  if case.startswith('checks_'):
   checked=[p for p in proofs if p['adoption_attempts']]
   assert checked and all(p['state']==5 and p['reject_reason']==5 and not p['adopted_count'] for p in checked)
   assert all(not p['adopted_count'] and (p['adoption_attempts'] or p['reject_reason'] in (10,11)) for p in proofs)
  if case in ('pending_maxiter','pending_maxdepth','raw2','raw3'):assert proofs and all(not p['adopted_count'] for p in proofs) and any(p['reject_reason']==3 for p in proofs)
  if case in ('sets_count','sets_key','sets_region','sets_order','sets_replace'):assert proofs and all(not p['adopted_count'] for p in proofs) and any(p['reject_reason']==4 for p in proofs)
  if case in ('sets','sets_rebuild'):assert adopted
  if case=='pending':assert adopted and all(p['adoption_iteration']==17 for p in adopted)
  if case=='over_limit202':assert proofs and all(p['state']==5 and p['reject_reason']==7 and not p['adopted_count'] for p in proofs)
  if case=='cancel':assert proofs and all(p['state']==5 and p['reject_reason']==10 and not p['adopted_count'] for p in proofs)
  if case=='late_commit':assert proofs and all(p['state']==5 and p['reject_reason']==11 and not p['adopted_count'] for p in proofs)
  result=dict(passed=True,published=published,proofs=proofs,adopted_proofs=len(adopted),fp_matrix=[dict(cw=k[0],ftw=k[1],count=v) for k,v in sorted(fp.items())],old_cookie_rejections=oldcookie_tests,wrong_cookie_rejection=wrongcookie_test,active_publish_and_recycle_rejected=active_tests,restored_readback=True,stream_events=len(stream),**report)
  (folder/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print(case+' PASS adopted='+str(len(adopted)),flush=True);return result
 finally:
  if pub is not None and not pub.closed:
   try:pub.done()
   except Exception:pub.eof()
  if owner is not None and owner.poll() is None:
   try:owner.wait(timeout=13)
   except subprocess.TimeoutExpired:owner.terminate();owner.wait(timeout=3)
  if host.poll() is None:host.terminate();host.wait(timeout=3)
def aggregate_existing(receipts):
 out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
 current={key:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for key,name in (('payload_sha256','payload.py'),('owner_sha256','observer_timed.exe'),('mailbox_sha256','mailbox.py'))}
 cases={};sources=[];decoded=matches=0
 for path in receipts:
  path=Path(path);record=json.loads(path.read_text(encoding='utf-8'));assert record['passed']
  original=record['candidate_identity']
  assert all(original[k]==current[k] for k in ('payload_sha256','owner_sha256'))
  sources.append(dict(path=str(path),original_candidate_identity=original))
  for name,case in record['cases'].items():
   assert case['passed'];cases[name]=case
   folder=path.parent/name
   if not (folder/'SLOTS.bin').exists():continue
   raw=(folder/'SLOTS.bin').read_bytes();assert len(raw)==mailbox.SLOT_COUNT*mailbox.SIZE
   by_cookie={p['cookie']:p for p in case.get('proofs',[])}
   for i in range(mailbox.SLOT_COUNT):
    proof=mailbox.decode(raw[i*mailbox.SIZE:(i+1)*mailbox.SIZE]);decoded+=1
    prior=by_cookie.get(proof['cookie'])
    if prior:
     # Recycling changes only state; subsequent publication can replace a slot.
     for key,value in prior.items():
      if key not in ('state','state_name','slot_index'):assert proof[key]==value,(name,i,key)
     if prior['word_count'] and prior['check_bytes']:
      # Recycled proofs retain original stream bytes until the next publish.
      packet=raw[i*mailbox.SIZE:(i+1)*mailbox.SIZE]
      if prior['reject_reason'] not in (5,):assert len(mailbox.decode_checks(packet))==prior['word_count']
     matches+=1
    if proof['adopted_count'] and proof['state']==mailbox.RETIRED:
     assert proof['skip_count']==1 and proof['consume_post_count']==1 and proof['release_count']==1 and proof['proof_error']==0
     assert proof['result_after_release']==0 and proof['scratch_begin_after_release']==proof['scratch_end_after_release']
     assert_output(proof)
 assert matches>0
 result=dict(passed=True,candidate_identity=current,cases=cases,source_receipts=sources,
  mailbox_redecode=dict(slot_snapshots_decoded=decoded,matching_terminal_proofs=matches),
  identity_binding='Native payload and owner hashes unchanged from original executed receipts. Only host required-word reads changed to same-page batched RPM; stream format and encoder/decoder are unchanged. Current mailbox decoder reread saved slot/proof data. Original native execution identities are preserved. No new machine-code/host run is claimed. Current host packing is separately covered by root integration-results/1792744613683174700/RESULT.json.',
  scope='Aggregate of already passed artificial tests plus current mailbox proof decoding; no BF2 access.')
 (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print('Results: '+str(out));return result
def main():
 if len(sys.argv)>1 and sys.argv[1]=='--aggregate':
  aggregate_existing(sys.argv[2:]);return
 out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
 cases=sys.argv[1:] or ['continuous','errors','cancel','late_commit','cleanup','no_ack','held_adopted','over_limit202']
 results={case:run_case(out,case) for case in cases}
 if 'continuous' in results:
  results['wide201']=dict(passed=True,source_case='continuous',nodes_per_adoption=201,adoptions=results['continuous']['adopted_proofs'],all_rows_and_cost_compared=True)
  results['compact_over2048']=dict(passed=True,source_case='continuous',word_counts=sorted({p['word_count'] for p in results['continuous']['proofs'] if p['adopted_count']}),check_byte_counts=sorted({p['check_bytes'] for p in results['continuous']['proofs'] if p['adopted_count']}),adoptions=results['continuous']['adopted_proofs'])
  for cell in results['continuous']['fp_matrix']:
   p={0x7f:0,0x27f:2,0x37f:3}[cell['cw']];e={128:0,192:1}[cell['ftw']];results[f'fp_{p}_{e}']=dict(passed=True,source_case='continuous',selected_adoptions=cell['count'],control_word=cell['cw'],pending_deadline_ftw=cell['ftw'])
 identity={key:hashlib.sha256((HERE/name).read_bytes()).hexdigest() for key,name in (('payload_sha256','payload.py'),('owner_sha256','observer_timed.exe'),('mailbox_sha256','mailbox.py'))}
 result=dict(passed=True,cases=results,candidate_identity=identity,scope='Artificial dual-resource live ownership/native D9740 with bounded vector helper stubs, no BF2 access.')
 (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8');print('Results: '+str(out),flush=True)
if __name__=='__main__':main()

