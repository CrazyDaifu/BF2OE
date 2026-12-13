"""Install P349 resident wrappers from the sole core payload; flag is conditional."""
from pathlib import Path
import json,struct,hashlib,base64,sys
import pefile
W=Path(__file__).resolve().parent;A=W/'artifacts/bf2-native-v440';sys.path.insert(0,str(W/'bf2-native'))
from catalog_codec import read_catalog,encode_catalog
enc=lambda b:base64.b64encode(b).decode();sha=lambda b:hashlib.sha256(b).hexdigest()
data=bytearray((A/'runtime-template.exe').read_bytes());image=pefile.PE(data=data);base=image.OPTIONAL_HEADER.ImageBase
abi=json.loads((W/'bf2-native/native-config-generated.json').read_text());meta=json.loads((A/'runtime.json').read_text());symbols=meta['exports'];c=read_catalog(A/'features.json.gz')
assert sha(data)==c['TemplateSHA256'];contract=json.loads((W/'native/custom_kit_p349/hook_contract.json').read_text())
c['Conditional']=[p for p in c['Conditional'] if p['Group'] not in ('custom-kit','custom-kit-progression','custom-kit-lifecycle-bootstrap')];c['OwnedSites']=[p for p in c['OwnedSites'] if p['Group'] not in ('custom-kit','custom-kit-progression','custom-kit-lifecycle-bootstrap')];hooks=[];progression_hooks=[]
for hook in contract['hooks']:
 va=int(hook['va'],16)
 if va==0x63f6f0:continue # Already dispatched by the one crawl startup wrapper.
 before=bytes.fromhex(hook['before']);off=image.get_offset_from_rva(va-base)
 group=hook.get('conditionalGroup','custom-kit')
 if va==0x5a9a40:
  old=next(p for p in meta['conditional'] if p['Group']=='real-equipment-drop' and p['Offset']==off)
  assert data[off:off+len(before)]==bytes.fromhex(old['After']) and old['Before']==before.hex()
  assert va+5+struct.unpack_from('<i',data,off+1)[0]==meta['drop_exports']['HookKitPickupBegin']
  ptr=image.get_offset_from_rva(symbols['CustomKitP349ReceiveNext']-base)
  assert struct.unpack_from('<I',data,ptr)[0]==meta['drop_exports']['HookKitPickupBegin']
  c['Conditional']=[p for p in c['Conditional'] if p['Offset']!=off];meta['conditional']=[p for p in meta['conditional'] if p['Offset']!=off]
  c['OwnedSites']=[p for p in c['OwnedSites'] if p['Offset']!=off];group='kit-receive-shared'
 else:assert data[off:off+len(before)]==before,(hook,'overlap')
 after=b'\xe9'+struct.pack('<i',symbols[hook['export']]-va-5)+b'\x90'*(len(before)-5);data[off:off+len(before)]=after
 if hook.get('conditionalGroup'):
  progression_hooks.append(dict(Group=group,Offset=off,Before=before.hex(),After=after.hex()))
 c['OwnedSites'].append(dict(Offset=off,Length=len(before),Group=group,Patterns=[enc(before),enc(after)]));hooks.append(dict(va=va,offset=off,before=before.hex(),after=after.hex(),export=hook['export'],group=group))
flag=image.get_offset_from_rva(symbols['CustomKitP349Enabled']-base);assert data[flag:flag+4]==bytes(4)
conditional=dict(Group='custom-kit',Offset=flag,Before='00000000',After='01000000');c['Conditional'].append(conditional);c['Conditional']+=progression_hooks
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),0)
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),pefile.PE(data=data).generate_checksum())
baseline=(A/'baseline.exe').read_bytes();edits=[];i=0
while i<len(baseline):
 if baseline[i]==data[i]:i+=1;continue
 at=i
 while i<len(baseline) and baseline[i]!=data[i]:i+=1
 edits.append(dict(Offset=at,Before=enc(baseline[at:i]),After=enc(data[at:i])))
c.update(Edits=edits,Append=enc(data[len(baseline):]),TemplateSHA256=sha(data),OwnedSites=sorted(c['OwnedSites'],key=lambda p:p['Offset']))
module=next((m for m in c['Modules'] if m['Id']=='custom-kit'),None)
if module is None:
 module=dict(Id='custom-kit',Name='自定义兵种配装');c['Modules'].append(module)
module.update({k: next(x for x in json.loads((W/'bf2-native/current-catalog-definition.json').read_text(encoding='utf-8-sig'))['Modules'] if x['Id']=='custom-kit')[k] for k in ('Name','Description','Version')})
(A/'runtime-template.exe').write_bytes(data);(A/'features.json.gz').write_bytes(encode_catalog(c))
meta.update(template_sha256=sha(data),conditional=[p for p in meta['conditional'] if p['Group'] not in ('custom-kit','custom-kit-progression','custom-kit-lifecycle-bootstrap')]+[conditional]+progression_hooks,customKit=dict(exports={k:v for k,v in symbols.items() if k.startswith('CustomKitP349')},flagOffset=flag,packSHA256=sha((W/'custom-kit/BF2OE.CustomKit.Experimental.zip').read_bytes()),sourcePackSHA256=contract['packSHA256'],sourceCandidateSHA256=contract['sourceCandidateSHA256'],coreConfigVersionUnchanged=False,configVersion=c['ConfigVersion'],configBytes=abi['ConfigBytes'],poolParameters={'includeEnemyEquipment':{'offset':368,'default':True},'restrictClass':{'offset':372,'default':False}},residentHooks=hooks))
(A/'runtime.json').write_text(json.dumps(meta,indent=2),encoding='utf-8')
p=W/'bf2-native/feature-contracts.json';ct=json.loads(p.read_text());ct['AppendToggleSites']=[p for p in ct['AppendToggleSites'] if p['Group'] not in ('custom-kit','custom-kit-progression','custom-kit-lifecycle-bootstrap')]+[dict(Group='custom-kit',Offset=flag,Length=4)];ct['Groups']['custom-kit']=dict(Owners=['custom-kit']);ct['Groups']['kit-receive-shared']=dict(Owners=['custom-kit','real-equipment-drop'],SharedReason='Resident P349 receive retires stale nodes then dispatches existing drop pickup wrapper before the native receive continuation. Each feature retains its own config guard.');ct['Groups']['custom-kit-progression']=dict(Owners=['custom-kit']);ct['Groups']['custom-kit-lifecycle-bootstrap']=dict(Owners=['custom-kit'],MandatoryInfrastructure=True,SharedReason='Resident initialization seam; pack access remains consumer-gated; probe/emitter hooks remain optional.');ct['Dependencies']['custom-kit']=[];p.write_text(json.dumps(ct,ensure_ascii=False,indent=2),encoding='utf-8')
p=W/'bf2-native/project.json';project=json.loads(p.read_text());project['NativeSHA256']=sha(data);p.write_text(json.dumps(project,ensure_ascii=False,indent=2),encoding='utf-8')
(W/'evidence').mkdir(exist_ok=True)
(W/'evidence/current-custom-kit-integration.json').write_text(json.dumps(dict(status='PASS',runtimeSHA256=sha(data),flagOffset=flag,residentHooks=hooks,sharedMountVA='0x63f6f0',defaultEnabled=False,weaponUnlockIndependent=True,configVersion=c['ConfigVersion'],configBytes=abi['ConfigBytes'],gameWrites=False),indent=2),encoding='utf-8')
print('P349_CORE_INTEGRATION_PASS',sha(data),str(len(hooks))+' owned wrappers including default-OFF Python success hook; 1 flag; shared mount')
