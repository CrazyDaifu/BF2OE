from pathlib import Path
import json,re,struct,subprocess,tempfile
R=Path(__file__).resolve().parents[2];W=R/'work';P=W/'bf2-native'
reg=json.loads((P/'settings-registry.json').read_text());con=json.loads((P/'feature-contracts.json').read_text());cat=json.loads((P/'current-catalog-definition.json').read_text())
row=next(x for x in reg['sharedDispatchExpressions'] if x['group']=='kit-destruct-shared');expr=row['currentCv90Expression'];assert expr=='s.RealEquipmentDropEnabled||s.CustomKitEnabled'
dis=(W/'artifacts/architecture-current/build/CurrentDispatch.g.cs').read_text();assert 'case "kit-destruct-shared":return '+expr+';' in dis
assert con['Groups']['kit-destruct-shared']['Owners']==['real-equipment-drop','custom-kit']
site=next(x for x in cat['OwnedSites'] if x['Offset']==1665680);assert site=={'Offset':1665680,'Length':6,'Group':'kit-destruct-shared'}
assert next(x for x in cat['OwnedSites'] if x['Offset']==1665727)['Group']=='real-equipment-drop'
s=(W/'integrate_drop_payload.py').read_text();group=re.search(r"'Group':(.*?),'Offset'",s).group(1)
for d in (False,True):
 for c in (False,True):
  gates={'kit-destruct-shared':d or c,'equipment-receive-shared':True,'real-equipment-drop':d}
  assert gates[eval(group,{}, {'h':{'va':0x597690}})]==(d or c)
  assert gates[eval(group,{}, {'h':{'va':0x5976bf}})]==d
# Execute actual emitted pointer-fill and relocation statements against a synthetic image.
exports={'CustomKitDestructCallback':0x500020};meta={'exports':{'CustomKitP349OnKitDestruct':0x480123}};start=0x100000;body=bytearray(128);relocs={}
for line in s.splitlines():
 if 'CustomKitDestructCallback' in line:exec(line)
assert struct.unpack_from('<I',body,32)[0]==0x480123 and relocs=={0x100020:3}
delta=0x130000;struct.pack_into('<I',body,32,struct.unpack_from('<I',body,32)[0]+delta);assert struct.unpack_from('<I',body,32)[0]==meta['exports']['CustomKitP349OnKitDestruct']+delta
assert 'CustomKitDestructCallback DATA' in (W/'drop/payload.def').read_text()
p=(W/'drop/payload.cpp').read_text();a=p.index('extern "C" void __cdecl AuditDtor(');b=p.index('\nextern "C"',a+1);f=p[a:b]
assert f.index('((Notify)CustomKitDestructCallback)(kit)')<f.index('++KitAuditTelemetry.dtorAll')
# Execute actual dispatcher: zero callback, flags0/1 and enabled callback, same original bookkeeping.
h='''#include <cstdint>\n#include <cassert>\n#define __cdecl\n#define uint32_t uintptr_t\nstatic uint32_t CustomKitDestructCallback=0;static unsigned calls=0,drops=0;\nstruct AuditRecord {unsigned dtorSeen;};static AuditRecord record={};\nstatic struct {unsigned dtorAll,lastFlags,expiredDtor;} KitAuditTelemetry={};\nstatic AuditRecord* AuditFind(uint32_t){return &record;}\nstatic void OnKitDtor(uint32_t){++drops;}\nstatic void notify(uint32_t k){assert(k==123);assert(calls==KitAuditTelemetry.dtorAll-1);++calls;}\n'''
# First zero callback increments dtorAll; next callback observes old bookkeeping before increment.
h+=f+'\nint main(){AuditDtor(123,0);assert(drops==1&&!calls);CustomKitDestructCallback=(uintptr_t)&notify;AuditDtor(123,1);AuditDtor(123,0);assert(calls==2&&drops==3&&KitAuditTelemetry.lastFlags==0);}\n'
with tempfile.TemporaryDirectory() as t:
 src=Path(t)/'bridge.cpp';src.write_text(h);exe=Path(t)/'bridge';subprocess.run(['g++','-std=c++17',str(src),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
print('PASS: 4 switch combinations, unique ownership, actual bridge relocation statements, actual callback zero/flags0/flags1/order; not native MSVC build')
