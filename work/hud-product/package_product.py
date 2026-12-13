"""Invoked ONLY by the authorized final native build, before final Host build.
Runs component compiler, never loader/game. Fixed-size artifact DATA backfill
does not change SizeOfImage/RVAs/query/critical windows. Existing catalog owner
is updated after backfill, so no secondary writer patches a deployed EXE.
"""
from pathlib import Path
import hashlib,json,struct,subprocess,sys,shutil,os,re
import pefile
from produce_binding import produce,header,STOCK_CANVAS_WINDOWS
R=Path(__file__).resolve().parent;W=R.parent;A=W/'artifacts/bf2-native-v440';S=W/'bf2-native'
sha=lambda b:hashlib.sha256(b).hexdigest()

def bind_wrapper_metadata(raw,metadata,artifact_rva):
 # Rebind a derived build descriptor only after proving the entire pre-HUD
 # image, including every wrapper byte, is unchanged outside DATA/checksum.
 import base64
 path=S/'native-error-wrapper.json';w=json.loads(path.read_text(encoding='utf-8-sig'))
 pe=pefile.PE(data=raw);o=pe.get_offset_from_rva(artifact_rva)
 normalized=bytearray(raw);normalized[o:o+84]=struct.pack('<5I',0x31414448,1,84,0,0)+bytes(64)
 np=pefile.PE(data=normalized);struct.pack_into('<I',normalized,np.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),np.generate_checksum())
 prior=w.get('PreHudTemplateSHA256',w['TemplateSHA256'])
 if sha(normalized)!=prior:raise ValueError('HUD backfill changed data outside its artifact slot/checksum')
 blob=base64.b64decode(w['PayloadBase64'],validate=True)
 if (len(blob)!=w['BlobBytes'] or sha(blob)!=w['BlobSHA256'] or
     pe.get_offset_from_rva(w['BlobRva'])!=w['BlobRawOffset'] or
     raw[w['BlobRawOffset']:w['BlobRawOffset']+len(blob)]!=blob):
  raise ValueError('error wrapper changed during HUD backfill')
 w.update(PreHudTemplateSHA256=prior,TemplateSHA256=sha(raw),HudArtifactDataOnlyBackfill=True)
 path.write_text(json.dumps(w,indent=2)+'\n');metadata['nativeErrorWrapper']=w
 (W/'native-error-wrapper/artifacts/integration.json').write_text(json.dumps(w,indent=2)+'\n')

def verify_current_binding(current):
 # Binding is a derived output of this build, never an input from a prior one.
 # produce() already proves template provenance, file backing, stock canvas
 # and hook bytes, and complete HIGHLOW operands.
 if (current.get('schema'),current.get('version'))!=('BF2OE_HUD_PRODUCT_BINDING_V2',2):
  raise ValueError('unsupported current HUD binding schema/version')
 if current.get('preferredBase')!=0x400000 or current.get('modeOffset')!=660:
  raise ValueError('HUD preferred base or config ABI changed')
 windows=current.get('windows',[])
 expected=[(current.get('queryRva'),None),(0x42d386,5),(0x42d404,6),(0x4358f0,70)]
 expected.extend((rva,len(encoded)//2) for rva,encoded in STOCK_CANVAS_WINDOWS)
 if len(windows)!=len(expected):raise ValueError('HUD current window count changed')
 for window,(rva,size) in zip(windows,expected):
  data=bytes.fromhex(window.get('hex',''))
  if window.get('rva')!=rva or not data or (size is not None and len(data)!=size):
   raise ValueError('HUD current window order or extent changed')
 if [(w['rva'],w['hex'].lower()) for w in windows[4:]]!=list(STOCK_CANVAS_WINDOWS):
  raise ValueError('HUD canvas windows must retain the original bytes')
 query=windows[0];data=bytes.fromhex(query['hex']);relocations=query.get('relocations',[])
 if not 16<=len(data)<=4096 or not relocations or any(type(offset) is not int for offset in relocations):
  raise ValueError('HUD query extent or relocation set is invalid')
 if len(set(relocations))!=len(relocations) or any(b<a+4 for a,b in zip(sorted(relocations),sorted(relocations)[1:])):
  raise ValueError('HUD query extent or relocation set is invalid')
 targets=set()
 for offset in relocations:
  if type(offset) is not int or offset<0 or offset+4>len(data):
   raise ValueError('HUD query relocation is outside its current window')
  targets.add(struct.unpack_from('<I',data,offset)[0])
 config=current['preferredBase']+current['configRva']
 if targets!={config,config+4}:
  raise ValueError('HUD query relocations must target its own RuntimeConfig')
 return len(relocations)

def package():
 template=A/'runtime-template.exe';meta=A/'runtime.json'
 m=produce(template,meta,W/'native/runtime_config.generated.hpp',R/'component/src/manifest.hpp')
 query_relocations=verify_current_binding(m)
 print('HUD_BINDING_CURRENT windows='+str(len(m['windows']))+' exactLocalWindows='+str(len(m['windows'])-1)+' queryConfigPointers='+str(query_relocations)+' configRva='+str(m['configRva'])+' queryRva='+str(m['queryRva'])+' artifactRva='+str(m['artifactRva']))
 (R/'component/src/product_binding.generated.hpp').write_text(header(m))
 (R/'product-binding.json').write_text(json.dumps(m,indent=2)+'\n')
 # The caller already established its x86 toolchain; no tool installation.
 env=dict(os.environ,HUD_PRODUCT_PYTHON=sys.executable)
 subprocess.run(['cmd.exe','/d','/c',str(R/'BUILD_PRODUCT_COMPONENT.cmd')],check=True,env=env)
 dll=(R/'component/build/HudCorrective.dll').read_bytes();loader=(R/'component/build/HudCorrectiveLoader.exe').read_bytes()
 if not dll or not loader:raise ValueError('empty helper')
 api=(R/'component/src/diagnostic_api.hpp').read_text()
 if 'Version=6;' not in api:raise ValueError('unexpected HUD protocol; paired source review required')
 dp=pefile.PE(data=dll)
 exports={s.name.decode('ascii') for s in dp.DIRECTORY_ENTRY_EXPORT.symbols if s.name}
 if not {'HudInstall','HudInstallProduct','HudStatus','HudStop','HudSnapshot','HudApply'}<=exports:raise ValueError('missing paired component exports')
 if dp.FILE_HEADER.Machine!=0x14c or pefile.PE(data=loader).FILE_HEADER.Machine!=0x14c:raise ValueError('helper must be x86')
 raw=bytearray(template.read_bytes());pe=pefile.PE(data=raw);o=pe.get_offset_from_rva(m['artifactRva'])
 struct.pack_into('<5I',raw,o,0x31414448,1,84,len(dll),len(loader));raw[o+20:o+84]=bytes.fromhex(sha(dll)+sha(loader))
 # Preserve the canonical PE checksum contract after fixed DATA backfill.
 pe=pefile.PE(data=raw);struct.pack_into('<I',raw,pe.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),pe.generate_checksum());pe.close()
 template.write_bytes(raw);metadata=json.loads(meta.read_text());metadata['template_sha256']=sha(raw);metadata['hudProductBinding']=dict(schema=m['schema'],queryRva=m['queryRva'],configRva=m['configRva'],configBytes=m['configBytes'],configVersion=m['configVersion'],modeOffset=660,artifactRva=m['artifactRva'],artifactBytes=84)
 bind_wrapper_metadata(raw,metadata,m['artifactRva'])
 meta.write_text(json.dumps(metadata,indent=2)+'\n')
 recheck=produce(template,meta,W/'native/runtime_config.generated.hpp',R/'component/src/manifest.hpp')
 if {k:v for k,v in recheck.items() if k!="templateProvenanceSHA256"}!={k:v for k,v in m.items() if k!="templateProvenanceSHA256"}:raise ValueError('artifact backfill changed bound query/config/windows; refusing publication')
 # Match the canonical current catalog format, preserving action/AI contents.
 sys.path.insert(0,str(S));from catalog_codec import read_catalog,encode_catalog
 path=A/'features.json.gz';c=read_catalog(path);base=(A/'baseline.exe').read_bytes();edits=[];i=0
 while i<len(base):
  if base[i]==raw[i]:i+=1;continue
  start=i
  while i<len(base) and base[i]!=raw[i]:i+=1
  import base64
  edits.append(dict(Offset=start,Before=base64.b64encode(base[start:i]).decode(),After=base64.b64encode(raw[start:i]).decode()))
 import base64
 c.update(TemplateSHA256=sha(raw),Append=base64.b64encode(raw[len(base):]).decode(),Edits=edits);path.write_bytes(encode_catalog(c))
 transaction_abi=int(re.search(r'kVersion\s*=\s*(\d+)',(R/'component/src/transaction.hpp').read_text()).group(1))
 info=dict(schema=m['schema'],protocol=6,transactionAbi=transaction_abi,productEntry='HudInstallProduct',nativeTemplateSHA256=sha(raw),nativeTemplateProvenanceSHA256=m['templateProvenanceSHA256'],dllBytes=len(dll),dllSHA256=sha(dll),loaderBytes=len(loader),loaderSHA256=sha(loader),visualAcceptance='UNPERFORMED')
 (S/'hud-product-component.json').write_text(json.dumps(info,indent=2)+'\n')
 for name,data in [('BF2OE.HudCorrective.dll',dll),('BF2OE.HudCorrectiveLoader.exe',loader)]: (S/'Assets'/name).write_bytes(data)
 project=S/'project.json';j=json.loads(project.read_text(encoding='utf-8-sig'));j['NativeSHA256']=sha(raw);project.write_text(json.dumps(j,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
 print('HUD_PRODUCT_COMPONENT_PACKAGED',json.dumps(info))
if __name__=='__main__':package()
