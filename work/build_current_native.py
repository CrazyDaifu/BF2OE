"""Generate one current native image and catalog, with independently gated R31."""
from pathlib import Path
import sys,json,subprocess,hashlib,struct,base64,shutil,importlib.util,uuid
import pefile
W=Path(__file__).resolve().parent;S=W/'bf2-native';A=W/'artifacts/bf2-native-v440';sys.path.insert(0,str(S))
from catalog_codec import encode_catalog,read_catalog
from generate_settings import generate
sha=lambda b:hashlib.sha256(b).hexdigest();enc=lambda b:base64.b64encode(b).decode()
subprocess.run([sys.executable,'-X','utf8','-B',str(W/'custom-kit/build_ui_pack.py')],check=True)
generate(W/'artifacts/architecture-current/build')
abi=json.loads((S/'native-config-generated.json').read_text())
def run(p):subprocess.run([sys.executable,'-X','utf8','-B',str(W/p)],check=True)
def build_stage(name):
 subprocess.run([sys.executable,'-B',str(W.parent/'build-tools/build.py'),'--stage',name],check=True)
build_stage('native')
(W/'crawl/runtime_abi.hpp').write_text('static const unsigned int CrawlExpectedConfigVersion='+str(abi['ConfigVersion'])+'u;\nstatic const unsigned int CrawlLifecycleConfigRelativeWord='+str((abi['Offsets']['EquipmentLifecycleEnabled']-abi['Offsets']['CrawlEnabled'])//4)+'u;\n')
with (W/'crawl/runtime_abi.hpp').open('a',encoding='ascii') as generated:
 for prop in ['AimModeSwitch','SlideEnabled','ModernReload','AdsReloadEnabled','McxChamberEnabled']:
  generated.write('static const int Crawl'+prop+'RelativeWord='+str((abi['Offsets'][prop]-abi['Offsets']['CrawlEnabled'])//4)+';\n')
for name in ('drop','crawl'):build_stage(name)
spec=importlib.util.spec_from_file_location('currentaff',W/'affinity/build_affinity_candidate.py');aff=importlib.util.module_from_spec(spec);spec.loader.exec_module(aff)
fresh=A/'runtime-template.exe';aff.SOURCE_SHA256=sha(fresh.read_bytes()).upper();out=W/'affinity'/('current-'+uuid.uuid4().hex[:8]);out.mkdir(exist_ok=True);aff.build(fresh,W/'affinity/payload/AffinityPayload.exe',out)
shutil.copy2(out/'BF2.exe',fresh);shutil.copy2(out/'manifest.json',W/'affinity/candidate-groups/manifest.json')
for p in ['integrate_drop_payload.py','integrate_crawl_payload.py']:run(p)
meta=json.loads((A/'runtime.json').read_text());ai=json.loads((out/'manifest.json').read_text());base=(A/'baseline.exe').read_bytes();data=fresh.read_bytes();bp=pefile.PE(data=base)
conditional=meta['conditional']+[dict(Group='bot-affinity',Offset=bp.get_offset_from_rva(int(ai['callsite_rva'],16)),Before=ai['original_call_bytes'].replace(' ',''),After=ai['candidate_call_bytes'].replace(' ',''))]
c=json.loads((S/'current-catalog-definition.json').read_text());c.update(ConfigVersion=abi['ConfigVersion'],ConfigOffset=meta['config_offset'],Conditional=conditional,TemplateSHA256=sha(data),Append=enc(data[len(base):]))
def edits(b,d):
 result=[];i=0
 while i<len(b):
  if b[i]==d[i]:i+=1;continue
  at=i
  while i<len(b) and b[i]!=d[i]:i+=1
  result.append(dict(Offset=at,Before=enc(b[at:i]),After=enc(d[at:i])))
 return result
c['Edits']=edits(base,data)
for p in conditional:
 n=len(bytes.fromhex(p['Before']));at=p['Offset']
 if at>=len(base):continue
 site=next((s for s in c['OwnedSites'] if s['Offset']<=at and at+n<=s['Offset']+s['Length']),None)
 if site is None:
  assert not any(max(at,s['Offset'])<min(at+n,s['Offset']+s['Length']) for s in c['OwnedSites']),(p,'ownership overlap')
  c['OwnedSites'].append(dict(Offset=at,Length=n,Group=p['Group']))
# N22 unconditional cleanup seam must be owned independently of feature gates.
cleanup_at=bp.get_offset_from_rva(0x83adec-bp.OPTIONAL_HEADER.ImageBase)
assert base[cleanup_at:cleanup_at+5]==bytes.fromhex('8b4e048b01')
assert data[cleanup_at]==0xe9
cleanup_overlaps=[s for s in c['OwnedSites'] if max(cleanup_at,s['Offset'])<min(cleanup_at+5,s['Offset']+s['Length'])]
assert not cleanup_overlaps, ('cleanup ownership overlap',cleanup_overlaps)
c['OwnedSites'].append(dict(Offset=cleanup_at,Length=5,Group='*'))
# The far-bot experiment is a default-off runtime flag behind an unconditional
# infrastructure bridge, independent of the AI enhancement master switch.
far_at=bp.get_offset_from_rva(0x2ee758)
assert base[far_at:far_at+6]==bytes.fromhex('8b835c010000')
assert data[far_at]==0xe9
far_overlaps=[s for s in c['OwnedSites'] if max(far_at,s['Offset'])<min(far_at+6,s['Offset']+s['Length'])]
assert not far_overlaps, ('far-bot collision ownership overlap',far_overlaps)
c['OwnedSites'].append(dict(Offset=far_at,Length=6,Group='*'))
# Swim entry points and the shared Soldier stamina call stay installed.
# Each runtime consumer checks its own setting and passes through when inactive.
for site in meta['infantrySwim']['sites']:
 at=site['offset'];length=len(bytes.fromhex(site['before']))
 assert base[at:at+length]==bytes.fromhex(site['before']) and data[at:at+length]==bytes.fromhex(site['after']),site
 assert not any(max(at,s['Offset'])<min(at+length,s['Offset']+s['Length']) for s in c['OwnedSites']),site
 c['OwnedSites'].append(dict(Offset=at,Length=length,Group='*'))
for s in c['OwnedSites']:s['Patterns']=list(set([enc(base[s['Offset']:s['Offset']+s['Length']]),enc(data[s['Offset']:s['Offset']+s['Length']])]+[enc(bytes.fromhex(p[k])) for p in conditional if p['Offset']==s['Offset'] and len(bytes.fromhex(p['Before']))==s['Length'] for k in ['Before','After']]))
(A/'features.json.gz').write_bytes(encode_catalog(c))
run('integrate_current_custom.py')
final=read_catalog(A/'features.json.gz');contract=S/'feature-contracts.json';ct=json.loads(contract.read_text());ct['FeatureIds']=[m['Id'] for m in final['Modules']];ct['AppendToggleSites']=[dict(Group=p['Group'],Offset=p['Offset'],Length=len(bytes.fromhex(p['Before']))) for p in final['Conditional'] if p['Offset']>=final['BaselineLength']];contract.write_text(json.dumps(ct,indent=2)+'\n')
# Reconcile only generated conditionals against the exact frozen PE before wrapper/stamp/HUD packaging.
subprocess.run([sys.executable,'-X','utf8','-B',str(W/'reconcile_frozen_native_catalog.py'),'--work',str(W),'--write'],check=True)
# AI diagnostic addresses are derived from this fresh payload, never copied from R18.
pay=pefile.PE(str(W/'affinity/payload/AffinityPayload.exe'));exports={s.name.decode():s.address for s in pay.DIRECTORY_ENTRY_EXPORT.symbols};rebased=int(ai['wrapper_va'],16)-exports['AffinityWrapper'];wrapper=int(ai['wrapper_va'],16)-0x400000;image=pefile.PE(str(fresh))
info='namespace BF2Patcher { internal static class AiDiagnosticInfo { public const int CallRva=0xCF4B9,WrapperRva='+str(wrapper)+'; public const string CallHex="'+ai['candidate_call_bytes'].replace(' ','')+'",WrapperHex="'+image.get_data(wrapper,64).hex()+'";'
for name,field in [('AffinityTraceData','Affinity'),('CpuAvoidTraceData','Avoid'),('AffinityRecoveryTraceData','Recovery'),('AffinityGroupTraceData','Group')]:info+='public const int '+field+'Rva='+str(rebased+exports[name]-0x400000)+';'
info+='public static readonly int[] WrapperRelocations=new int[]{'+','.join(str(x.rva-wrapper) for b in image.DIRECTORY_ENTRY_BASERELOC for x in b.entries if x.type==3 and wrapper<=x.rva and x.rva+4<=wrapper+64)+'};}}'
(A/'AiDiagnosticInfo.g.cs').write_text(info,encoding='utf-8-sig')
# Release the PE mapping before the wrapper stage rewrites this file on Windows.
image.close()
# Apply the mandatory persistent error wrapper after all native assets/relocations are final.
run('native-error-wrapper/build_blob.py')
run('native-error-wrapper/integrate.py')
# Backfill the final HUD helper identities before sealing the final-image AI tag.
run('hud-product/package_product.py')
# Stamp the fully composed final image, catalog and metadata together.
subprocess.run([sys.executable,'-X','utf8','-B',str(W/'native/missing_texture_startup/ai-product/hook-install/integrate_final_build_stamp.py'),'--work',str(W)],check=True)
print('CURRENT_NATIVE_PASS',sha(fresh.read_bytes()))
