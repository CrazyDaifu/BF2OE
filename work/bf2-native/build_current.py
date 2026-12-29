"""Current-only architecture candidate build. Never deploys or publishes game files."""
from pathlib import Path
import json,hashlib,subprocess,sys,gzip,struct,shutil,re,os,pefile,zipfile
from generate_settings import generate
from catalog_codec import read_catalog
from catalog_pack import Builder
S=Path(__file__).resolve().parent;W=S.parent;O=W/'artifacts/architecture-current/build'
sys.path.insert(0,str(S.parents[1]/'build-tools'))
from source_preflight import read_build_target,windows_version_parts
PROJECT_FILE=S/'project.json'
BUILD_OUTPUT,CANDIDATE=read_build_target(PROJECT_FILE)
PROJECT=json.loads(PROJECT_FILE.read_text(encoding='utf-8-sig'))
VERSION=PROJECT['ProgramVersion']
PRODUCT_FILENAME=BUILD_OUTPUT+'.exe'
published_help = os.environ.get('BF2OE_PUBLISHED_WEAPON_HELP_DIR')
TUTORIALS = Path(published_help) / 'Tutorials' if published_help else S / 'Tutorials'
sha=lambda b:hashlib.sha256(b).hexdigest()
GENERATED_SOURCES=(
 'AiDiagnosticInfo.g.cs', 'AiEnhancementComponentInfo.g.cs', 'AiServiceInfo.g.cs',
 'AmmoDiagnosticInfo.g.cs', 'BuildInfo.g.cs', 'CollisionCandidateDiagnosticInfo.g.cs',
 'CollisionDiagnosticInfo.g.cs', 'CurrentDispatch.g.cs', 'HudProductComponentInfo.g.cs',
 'InputFocusDiagnosticInfo.g.cs', 'LensMvpComponentInfo.g.cs', 'MenuPackInfo.g.cs', 'NativeErrorWrapperInfo.g.cs',
 'PrerequisiteInfo.g.cs', 'SettingsRegistry.g.cs',
)

def fnv1a(data):
 value=2166136261
 for byte in data:value=((value^byte)*16777619)&0xffffffff
 return value


def assembly_version_attributes(version):
 windows_version='.'.join(map(str,windows_version_parts(version)))
 return ''.join(f'[assembly:System.Reflection.{attribute}("{value}")]\n' for attribute,value in (
  ('AssemblyVersion',windows_version),('AssemblyFileVersion',windows_version),
  ('AssemblyInformationalVersion',version)))


def settings_identity(registry):
 fields={field['stableKey']:field for field in registry['fields']}
 data={}
 for name,key in (
  ('AiDefaultEnabled','ai-enhancement.enabled'),
  ('AiBudgetDefaultPermille','ai.budget-factor-permille'),
  ('AiFollowDefaultEnabled','ai.follow.enabled'),
  ('HealthRegenKillSkipDelayDefault','health-regen.kill-skip-delay.enabled'),
  ('LensPreserveDetailsDefault','lens.preserve-details.enabled'),
  ('LensRegionScalePercentDefault','lens.region-scale-percent'),
  ('AdsReloadAntiClipEnabledDefault','ads-reload.anti-clip-enabled'),
  ('AdsReloadAntiClipAngleCapDefaultMilliDegrees','ads-reload.anti-clip-angle-cap-millidegrees'),
  ('LensMagnificationDefaultPermille','lens.magnification-permille'),
  ('LensThresholdDefaultPermille','lens.minimum-magnification-permille'),
  ('LensFinalMagnificationCoefficientDefaultPermille','lens.final-magnification-coefficient-permille'),
  ('LensMaskResolutionDefaultMode','lens.mask-resolution-mode'),
  ('LensMaskRefreshDefaultFrames','lens.mask-refresh-frames'),
  ('LensSpatialTransitionDefaultPercent','lens.spatial-edge-transition-percent'),
  ('AudioEnhancementDefaultEnabled','audio-enhancement.enabled'),
 ):
  data[name]=fields[key]['default']
 for name,key in (
  ('AiBudgetRangePermille','ai.budget-factor-permille'),
  ('LensMagnificationRangePermille','lens.magnification-permille'),
  ('LensThresholdRangePermille','lens.minimum-magnification-permille'),
  ('LensRegionScalePercentRange','lens.region-scale-percent'),
  ('LensMaskRefreshRangeFrames','lens.mask-refresh-frames'),
  ('LensSpatialTransitionRangePercent','lens.spatial-edge-transition-percent'),
 ):
  field=fields[key];data[name]=[field['minimum'],field['maximum']]
 data['LensMagnificationStepPermille']=fields['lens.magnification-permille']['step']
 for name,key in (
  ('HealthRegenKillSkipDelayOffset','health-regen.kill-skip-delay.enabled'),
  ('AudioEnhancementNativeOffset','audio-enhancement.enabled'),
  ('LensMaskResolutionOffset','lens.mask-resolution-mode'),
  ('LensRegionScalePercentOffset','lens.region-scale-percent'),
  ('LensSpatialTransitionOffset','lens.spatial-edge-transition-percent'),
 ):
  data[name]=fields[key]['nativeEncoding']['offset']
 return data

def first_person_transition_patch(native,pe,meta):
 try:address=meta['exports']['NativeFirstPersonTransitionMode']
 except (KeyError,TypeError):raise ValueError('NativeFirstPersonTransitionMode export is missing') from None
 if type(address) is not int:raise ValueError('NativeFirstPersonTransitionMode export must be a VA integer')
 rva=address-pe.OPTIONAL_HEADER.ImageBase
 if rva<0 or rva+4>pe.OPTIONAL_HEADER.SizeOfImage:raise ValueError('NativeFirstPersonTransitionMode is outside the image')
 sections=[s for s in pe.sections if s.VirtualAddress<=rva and rva+4<=s.VirtualAddress+s.SizeOfRawData]
 if len(sections)!=1:raise ValueError('NativeFirstPersonTransitionMode must have one complete raw section mapping')
 section=sections[0];offset=section.PointerToRawData+rva-section.VirtualAddress
 if offset<0 or offset+4>len(native):raise ValueError('NativeFirstPersonTransitionMode is outside the template file')
 if pe.get_offset_from_rva(rva)!=offset or pe.get_offset_from_rva(rva+3)!=offset+3:raise ValueError('NativeFirstPersonTransitionMode raw mapping is inconsistent')
 if native[offset:offset+4]!=b'\0'*4:raise ValueError('NativeFirstPersonTransitionMode template initial value must be zero')
 return {'Group':'first-person-transition','Offset':offset,'Before':'00000000','After':'01000000'}
def input_focus_diagnostic_info(native,pe,meta):
 try:address=meta['exports']['InputFocusTrace']
 except (KeyError,TypeError):raise ValueError('InputFocusTrace export is missing') from None
 if type(address) is not int:raise ValueError('InputFocusTrace export must be a VA integer')
 size=64+188*4096;rva=address-pe.OPTIONAL_HEADER.ImageBase
 if rva<0 or rva+size>pe.OPTIONAL_HEADER.SizeOfImage:raise ValueError('InputFocusTrace is outside the image')
 sections=[section for section in pe.sections if section.VirtualAddress<=rva and rva+size<=section.VirtualAddress+section.SizeOfRawData]
 if len(sections)!=1:raise ValueError('InputFocusTrace must have one complete raw section mapping')
 section=sections[0]
 if section.Characteristics&0xe0000000!=0xc0000000:raise ValueError('InputFocusTrace must be readable/writable and non-executable')
 offset=section.PointerToRawData+rva-section.VirtualAddress
 if offset<0 or offset+size>len(native):raise ValueError('InputFocusTrace is outside the template file')
 if pe.get_offset_from_rva(rva)!=offset or pe.get_offset_from_rva(rva+size-1)!=offset+size-1:raise ValueError('InputFocusTrace raw mapping is inconsistent')
 expected=struct.pack('<16I',0x31444649,1,64,188,4096,*([0]*11))
 if native[offset:offset+64]!=expected or any(native[offset+64:offset+size]):raise ValueError('InputFocusTrace must be initially disabled with empty records')
 return {'Rva':rva,'RawOffset':offset,'ImageSize':pe.OPTIONAL_HEADER.SizeOfImage,'HeaderBytes':64,'RowBytes':188,'Capacity':4096,'TraceBytes':size}
def ammo_snapshot_diagnostic_info(native,pe,meta):
 address=meta['exports'].get('RoundAmmoSnapshot');size=284
 if type(address) is not int:raise ValueError('RoundAmmoSnapshot export is missing or invalid')
 rva=address-pe.OPTIONAL_HEADER.ImageBase
 sections=[section for section in pe.sections if section.VirtualAddress<=rva and rva+size<=section.VirtualAddress+section.SizeOfRawData]
 if rva<0 or rva+size>pe.OPTIONAL_HEADER.SizeOfImage or len(sections)!=1:raise ValueError('RoundAmmoSnapshot bounds mismatch')
 section=sections[0]
 if section.Characteristics&0xe0000000!=0xc0000000:raise ValueError('RoundAmmoSnapshot must be RW non-executable data')
 raw=section.PointerToRawData+rva-section.VirtualAddress
 if raw<0 or raw+size>len(native) or pe.get_offset_from_rva(rva)!=raw or pe.get_offset_from_rva(rva+size-1)!=raw+size-1:raise ValueError('RoundAmmoSnapshot raw mapping mismatch')
 if native[raw:raw+size]!=struct.pack('<3I',0x31444d41,1,size)+bytes(size-12):raise ValueError('RoundAmmoSnapshot initial bytes mismatch')
 return {'Rva':rva,'RawOffset':raw,'Bytes':size}

def collision_batch_diagnostic_info(native,pe,meta):
 address=meta['exports'].get('CollisionBatchMetrics');size=512
 if type(address) is not int:raise ValueError('CollisionBatchMetrics export is missing or invalid')
 rva=address-pe.OPTIONAL_HEADER.ImageBase
 sections=[s for s in pe.sections if s.VirtualAddress<=rva and rva+size<=s.VirtualAddress+s.SizeOfRawData]
 if rva<0 or rva+size>pe.OPTIONAL_HEADER.SizeOfImage or len(sections)!=1:raise ValueError('CollisionBatchMetrics bounds mismatch')
 section=sections[0];raw=section.PointerToRawData+rva-section.VirtualAddress
 if section.Characteristics&0xe0000000!=0xc0000000:raise ValueError('CollisionBatchMetrics must be RW non-executable data')
 if raw<0 or raw+size>len(native) or pe.get_offset_from_rva(rva)!=raw or pe.get_offset_from_rva(rva+size-1)!=raw+size-1:raise ValueError('CollisionBatchMetrics raw mapping mismatch')
 expected=struct.pack('<16I',0x314d4243,1,size,0,0,0,0,63,*([0]*8))+bytes(size-64)
 if native[raw:raw+size]!=expected:raise ValueError('CollisionBatchMetrics must start disabled and empty')
 return {'Rva':rva,'RawOffset':raw,'Bytes':size}

def collision_candidate_diagnostic_info(native,pe,meta):
 address=meta['exports'].get('CollisionCandidateMetrics');size=256
 if type(address) is not int:raise ValueError('CollisionCandidateMetrics export is missing or invalid')
 rva=address-pe.OPTIONAL_HEADER.ImageBase
 sections=[s for s in pe.sections if s.VirtualAddress<=rva and rva+size<=s.VirtualAddress+s.SizeOfRawData]
 if rva<0 or rva+size>pe.OPTIONAL_HEADER.SizeOfImage or len(sections)!=1:raise ValueError('CollisionCandidateMetrics bounds mismatch')
 section=sections[0];raw=section.PointerToRawData+rva-section.VirtualAddress
 if section.Characteristics&0xe0000000!=0xc0000000:raise ValueError('CollisionCandidateMetrics must be RW non-executable data')
 if raw<0 or raw+size>len(native) or pe.get_offset_from_rva(rva)!=raw or pe.get_offset_from_rva(rva+size-1)!=raw+size-1:raise ValueError('CollisionCandidateMetrics raw mapping mismatch')
 if native[raw:raw+size]!=struct.pack('<3I',0x314d4343,2,size)+bytes(size-12):raise ValueError('CollisionCandidateMetrics must start empty')
 return {'Rva':rva,'RawOffset':raw,'Bytes':size}

def prepare_ai_component():
 ai=json.loads((S/'ai-enhancement-component.json').read_text(encoding='utf-8'))
 assert not ai['nativePending'], 'Wait for the actual AI startup routing before host build'
 assert ai['componentName']=='AIDLL.dll' and ai['componentRelativePath']=='BF2OE/bin/AIDLL.dll'
 trajectory={}
 for prefix,asset in [('component','BF2OE.AIDLL.V022.dll'),('asyncComponent','BF2OE.AIDLL.Async004E.dll')]:
  source=S.parents[1]/ai['componentSource'] if prefix=='component' else S/'Assets'/asset
  body=source.read_bytes()
  assert len(body)==ai[prefix+'Bytes'] and sha(body)==ai[prefix+'Sha256'], 'AI component original bytes drift'
  with pefile.PE(data=body,fast_load=True) as component:
   component.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXPORT']])
   trajectory[prefix]=any(entry.name==b'BF2OEConfigureBotTrajectoryV1' and not entry.forwarder and entry.address
                           for entry in component.DIRECTORY_ENTRY_EXPORT.symbols)
 abi=json.loads((S/ai['asyncAbiSource']).read_text(encoding='utf-8-sig'))
 assert ai['asyncAbiVersion']==abi['abi_version']==2, 'AI async bridge ABI version drift'
 assert (abi['mapping_offset'],abi['mapping_size'],abi['formal_sizes'])==(0x1000,0xA71000,{'26':0x490000,'30':0xA70000}), 'AI async bridge mapping layout drift'
 assert abi['mapping_offset']+abi['formal_sizes']['30']==abi['mapping_size'], 'AI async variant-30 target window does not fill its mapping'
 assert abi['image_sha256'].lower()==ai['asyncComponentSha256'] and abi['file_size']==ai['asyncComponentBytes'], 'AI async ABI identity drift'
 assert len(abi['dispatch_entries'])==17, 'AI async ABI dispatch drift'
 aiInfo='namespace BF2Patcher { internal static class AiEnhancementComponentInfo { internal const bool Trajectory='+str(trajectory['component']).lower()+', AsyncTrajectory='+str(trajectory['asyncComponent']).lower()+'; internal const int Length='+str(ai['componentBytes'])+'; internal const string SHA256='+json.dumps(ai['componentSha256'])+'; internal const int AsyncLength='+str(ai['asyncComponentBytes'])+'; internal const string AsyncSHA256='+json.dumps(ai['asyncComponentSha256'])+'; } }'
 (O/'AiEnhancementComponentInfo.g.cs').write_text(aiInfo,encoding='utf-8-sig')
 return ai
def prepare():
 O.mkdir(parents=True,exist_ok=True);generate(O,host_only=True)
 from hud_product_resources import prepare_hud_product
 prepare_hud_product(S,O)
 registry=json.loads((S/'settings-registry.json').read_text(encoding='utf-8-sig'))
 project=PROJECT
 c=read_catalog(W/'artifacts/bf2-native-v440/features.json.gz');c.pop('Previous',None);c['ProductVersion']=VERSION
 native=(W/'artifacts/bf2-native-v440/runtime-template.exe').read_bytes();pe=pefile.PE(data=native);meta=json.loads((W/'artifacts/bf2-native-v440/runtime.json').read_text())
 service=json.loads((O/'ai-service-build.json').read_text(encoding='utf-8'))
 serviceRoot=Path(service['stage']).resolve()
 if not serviceRoot.is_relative_to((W/'ai-service/prepared').resolve()):raise ValueError('AI resources must be the private same-build prepared closure')
 serviceManifest=(serviceRoot/'PRODUCT_RUNTIME_MANIFEST.json').read_bytes()
 if sha(serviceManifest)!=service['manifestSHA256'] or service['nativeTemplateSHA256']!=sha(native):raise ValueError('Regenerate AI resources after final native composition')
 serviceArchive=O/'AIService.runtime.zip'
 if not serviceArchive.is_file() or serviceArchive.stat().st_size!=service['archiveBytes'] or sha(serviceArchive.read_bytes())!=service['archiveSHA256']:raise ValueError('AIService resource archive is stale or differs from the prepared runtime closure')
 serviceInfo=(O/'AiServiceInfo.g.cs').read_text(encoding='utf-8')
 if ('ManifestSHA256="'+service['manifestSHA256']+'"' not in serviceInfo or
     'ArchiveSHA256="'+service['archiveSHA256']+'"' not in serviceInfo or
     'ArchiveBytes='+str(service['archiveBytes'])+';' not in serviceInfo):raise ValueError('Host AI resource pins differ from the actual prepared closure')
 assert project['NativeBuildPending'] is False and project['NativeSHA256']==sha(native), 'Bind the current native runtime before building the host.'
 inputTrace=input_focus_diagnostic_info(native,pe,meta)
 inputInfo='namespace BF2Patcher { internal static class InputFocusDiagnosticInfo { '+''.join('internal const int '+key+'='+str(value)+';' for key,value in inputTrace.items())+'internal const uint Magic=0x31444649,Version=1;} }'
 (O/'InputFocusDiagnosticInfo.g.cs').write_text(inputInfo,encoding='utf-8-sig')
 ammoTrace=ammo_snapshot_diagnostic_info(native,pe,meta)
 ammoInfo='namespace BF2Patcher { internal static class AmmoDiagnosticInfo { '+''.join('internal const int '+key+'='+str(value)+';' for key,value in ammoTrace.items())+'} }'
 (O/'AmmoDiagnosticInfo.g.cs').write_text(ammoInfo,encoding='utf-8-sig')
 collisionTrace=collision_batch_diagnostic_info(native,pe,meta)
 collisionInfo='namespace BF2Patcher { internal static class CollisionDiagnosticInfo { '+''.join('internal const int '+key+'='+str(value)+';' for key,value in collisionTrace.items())+'} }'
 (O/'CollisionDiagnosticInfo.g.cs').write_text(collisionInfo,encoding='utf-8-sig')
 candidateTrace=collision_candidate_diagnostic_info(native,pe,meta)
 candidateInfo='namespace BF2Patcher { internal static class CollisionCandidateDiagnosticInfo { '+''.join('internal const int '+key+'='+str(value)+';' for key,value in candidateTrace.items())+'} }'
 (O/'CollisionCandidateDiagnosticInfo.g.cs').write_text(candidateInfo,encoding='utf-8-sig')
 definition=json.loads((S/'current-catalog-definition.json').read_text(encoding='utf-8-sig'))
 for module in definition.get('HostOnlyModules',[]):
  assert not any(x['Id']==module['Id'] for x in c['Modules']), 'Duplicate host-only module'
  c['Modules'].append(module)
 for patch in definition.get('HostStaticPatches',[]):
  if patch['Group']=='first-person-transition':patch=first_person_transition_patch(native,pe,meta)
  module=next(x for x in definition['Modules'] if x['Id']==patch['Group'])
  if not any(x['Id']==module['Id'] for x in c['Modules']):c['Modules'].append(module)
  c['Conditional'].append(patch)
  if patch['Offset']<c['BaselineLength']:
   c['OwnedSites'].append({'Group':patch['Group'],'Offset':patch['Offset'],'Length':len(bytes.fromhex(patch['Before'])),'Patterns':[patch['Before'],patch['After']]})
 for module in c['Modules']:
  if module['Id']=='jetpack':
   module['Description']=next(x['Description'] for x in definition['Modules'] if x['Id']=='jetpack')
   continue
  if module['Id'] not in ('custom-kit','ads-fov-timing','first-person-transition','fullscreen-native-error','missing-texture-fallback','lens-magnification-prototype','ai-enhancement','audio-enhancement'):continue
  declared=next(x for x in definition['Modules'] if x['Id']==module['Id'])
  module.update({k:declared[k] for k in ('Name','Description','Version')})
 assert c['ConfigVersion']==registry['runtimeAbi']['configVersion'], 'Rebuild current native for the registered ABI before building the host'
 wrapper=json.loads((S/'native-error-wrapper.json').read_text(encoding='utf-8-sig'))
 assert wrapper['Schema']==1 and wrapper['TemplateSHA256']==c['TemplateSHA256'] and pe.get_offset_from_rva(wrapper['BlobRva'])==wrapper['BlobRawOffset']
 blob=__import__('base64').b64decode(wrapper['PayloadBase64']);assert len(blob)==wrapper['BlobBytes']==449 and sha(blob)==wrapper['BlobSHA256'] and native[wrapper['BlobRawOffset']:wrapper['BlobRawOffset']+len(blob)]==blob
 wrapperInfo='using System;namespace BF2Patcher { internal static class NativeErrorWrapperInfo { internal const int Rva='+str(wrapper['BlobRva'])+',RawOffset='+str(wrapper['BlobRawOffset'])+',RelocationOffset='+str(wrapper['RelocationRawOffset'])+';internal const string CallAfter='+json.dumps(wrapper['CallAfter'])+',RelocationAfter='+json.dumps(wrapper['RelocationAfter'])+';internal static readonly byte[] Bytes=Convert.FromBase64String('+json.dumps(wrapper['PayloadBase64'])+');}}'
 (O/'NativeErrorWrapperInfo.g.cs').write_text(wrapperInfo,encoding='utf-8-sig')
 pack=W/'inputs/BF2OE.resources.zip';packMeta=json.loads((W/'resource-pack/artifacts/0.4.0/RESOURCE_PACK.json').read_text())
 if type(packMeta.get('packRevision')) is not int or packMeta['packRevision']<1:raise ValueError('Invalid resource pack revision')
 assert sha(pack.read_bytes())==packMeta['sha256'].lower()
 assert (W/'drop/resource_bindings.hpp').read_bytes()==(W/'resource-pack/artifacts/0.4.0/resource_bindings.hpp').read_bytes()
 (O/'BF2OE.resources.zip').write_bytes(pack.read_bytes())
 menu=S/'Assets/BF2OEMenu.zip';menuBytes=menu.read_bytes();menuHash=sha(menuBytes)
 with zipfile.ZipFile(menu) as archive:
  assert archive.namelist()==['External/FlashMenu/mainMenu.swf'], 'BF2OEMenu.zip must contain only the reviewed mainMenu.swf'
  menuSwf=archive.read('External/FlashMenu/mainMenu.swf')
 assert len(menuSwf)==2065741 and hashlib.md5(menuSwf).hexdigest()=='80637fdbe273953edda63fd9a3d74694' and sha(menuSwf)=='98bd2c263a70b1645d70c90f844f4470f1e5bf5c1a802ab9fe7f7ab8a06d4c76', 'BF2OEMenu.zip mainMenu.swf identity mismatch'
 bindings=(W/'crawl/menu_overlay_bindings.hpp').read_text(encoding='utf-8')
 for name,value in [('MenuOverlayPackBytes',len(menuBytes)),('MenuOverlayPackFNV',fnv1a(menuBytes)),('MenuOverlaySwfBytes',len(menuSwf)),('MenuOverlaySwfFNV',fnv1a(menuSwf))]:
  assert re.search(r'\b'+name+r'='+str(value)+r'u;',bindings), 'menu overlay native binding drift: '+name
 (O/'BF2OEMenu.zip').write_bytes(menuBytes)
 menuInfo='namespace BF2Patcher { internal static class MenuPackInfo { internal const int Length='+str(len(menuBytes))+'; internal const string SHA256="'+menuHash+'"; } }'
 (O/'MenuPackInfo.g.cs').write_text(menuInfo,encoding='utf-8-sig')
 stock=W/'inputs/stock-bf2-150.gz'
 shutil.copy2(stock,O/'stock-bf2-150.gz')
 shutil.copy2(W/'artifacts/bf2-native-v440/AiDiagnosticInfo.g.cs',O/'AiDiagnosticInfo.g.cs')
 anchors=[0x30000,0x70000,0x100000];stockbytes=gzip.decompress(stock.read_bytes())
 bykey={f['stableKey']:f['currentProperty'] for f in registry['fields'] if f['persist']}
 packExpression='||'.join('s.'+bykey[k] for k in registry['resourceContracts']['packRequiredAny'])
 info='namespace BF2Patcher { public static class ReleaseInfo { public const string ProgramVersion="'+VERSION+'",CandidateRevision="'+CANDIDATE+'"; public const bool IsFormal=false; } internal static class ResourcePackInfo { internal const int Length='+str(pack.stat().st_size)+'; internal const string SHA256="'+sha(pack.read_bytes())+'",Version="0.4.0"; internal const int Revision='+str(packMeta['packRevision'])+'; } internal static class ResourceRequirements { internal static bool PackRequired(Settings s){return '+packExpression+';} } internal static class FamilyAnchorInfo { internal static readonly int[] Offsets=new[]{'+','.join(map(str,anchors))+'};internal static readonly string[] Hex=new[]{'+','.join('"'+stockbytes[o:o+32].hex()+'"' for o in anchors)+'}; } }'
 (O/'BuildInfo.g.cs').write_text(assembly_version_attributes(VERSION)+info,encoding='utf-8-sig')
 lens=json.loads((S/'lens-mvp-component.json').read_text(encoding='utf-8'))
 assert not lens['nativePending'] and lens['componentName']=='BF2OE.LensMVP.dll', 'Wait for the actual LensMVP DLL final before host build'
 settingsHeader=(W.parent/'lens-mvp/source/lens_mvp.hpp').read_text(encoding='utf-8-sig')
 settingsSize=re.search(r'sizeof\(Settings\)\s*==\s*(\d+)',settingsHeader)
 assert settingsSize and lens['abi']['settingsBytes']==int(settingsSize.group(1)), 'Pair actual LensMVP Settings ABI before host build'
 assert lens['adsOnly'] and lens['abi']['ratio']==lens['roleDesiredMagnification']==1.5, 'M8 requires configurable ADS/EffectControl carrier'
 assert lens['role']=='N28_D63_MARKER_RECOVERY_DIAGNOSTICS' and lens['magnificationApplied'] and lens['fovApplied'] and lens['nativeMagnificationPolicyApplied']
 assert lens['minimumNativeMagnification']*1000==settings_identity(registry)['LensThresholdDefaultPermille'] and lens['nativeMagnificationComparator']=='>'
 sampleHeader=(W.parent/'lens-mvp/source/fov_probe.hpp').read_text(encoding='utf-8-sig')
 sampleSize=re.search(r'sizeof\(Sample\)\s*==\s*(\d+)',sampleHeader)
 assert sampleSize and lens['abi']['fovSampleBytes']==int(sampleSize.group(1)), 'Pair actual raw FOV Sample ABI before host build'
 lensPath=S/'Assets/BF2OE.LensMVP.dll'
 assert lens['componentBytes']==lensPath.stat().st_size and lens['componentSha256']==sha(lensPath.read_bytes())
 lensInfo='namespace BF2Patcher { internal static class LensMvpComponentInfo { internal const int Length='+str(lens['componentBytes'])+'; internal const string SHA256='+json.dumps(lens['componentSha256'])+'; } }'
 (O/'LensMvpComponentInfo.g.cs').write_text(lensInfo,encoding='utf-8-sig')
 ai=prepare_ai_component()
 builder=Builder();(O/'catalog.bfc').write_bytes(builder.build(c)[0])
 identity={'ProgramVersion':VERSION,'CandidateRevision':CANDIDATE,'BuildOutputSubdirectory':BUILD_OUTPUT,'OutputFileName':PRODUCT_FILENAME,'ArchitectureGeneration':3,'ConfigVersion':registry['runtimeAbi']['configVersion'],'ConfigWords':registry['runtimeAbi']['configWords'],'ConfigBytes':registry['runtimeAbi']['configBytes'],'PersistentSettingsKeys':registry['counts']['persistedCanonicalKeys'],'CatalogNodes':1,'RuntimeSHA256':c['TemplateSHA256'],'RegistrySHA256':sha(json.dumps(registry,sort_keys=True,separators=(',',':'),ensure_ascii=True).encode()),'ExactStockSHA256':sha(stockbytes),'GameDeployment':False,'ReleaseEnabled':False,'Stage':'candidate','Compatibility':'current settings record or default rebuild'}
 identity.update(AiAsyncServiceSourceIntegrated=True,AiAsyncServicePackaged=True,
     AiAsyncServiceManifestSHA256=service['manifestSHA256'],AiAsyncLiveBindingSHA256=service['liveBindingSHA256'],
     AiAsyncCompactABI=1,AiAsyncTelemetrySchema=2,AiAsyncStartup='explicit-loaded-map; STOP and both original owners retired before leave/reload',
     AiAsyncFixtureQualification='development-only-not-startup-admission',AiAsyncGameplayValidated=False)
 identity.update(Candidate='CONTRACTS_MOVEMENT_UI',MissingTextureImplementation='main-exe',NativeInput=project['NativeInputs']['Runtime'])
 identity.update(HealthRegenKillSkipDelayScope='local-player-native-enemy-kill-credit-current-damage-only',HealthRegenKillSkipDelayChangesRate=False)
 identity.update(FirstPersonTransitionPolicy='N1 existing looped MovementTrigger envelope only; authored duration and playback unchanged',GenericTransitionDurationFillRetired=True,TransientPoseConfirmationRetired=True)
 identity.update(LensMvpComponentSHA256=lens['componentSha256'],LensMvpComponentBytes=lens['componentBytes'],LensMvpRole=lens['role'],LensMvpDesiredMagnification=lens['roleDesiredMagnification'],LensMvpMinimumNativeMagnification=lens['minimumNativeMagnification'],LensMvpNativeMagnificationComparator=lens['nativeMagnificationComparator'],LensMvpNativeMagnificationPolicyApplied=True,LensMvpMagnificationApplied=True,ResourceLayoutRoot='BF2OE',LensMvpInitialDeviceState='Normal-if-feature-enabled/F8-force/F9-toggle-preserved-on-successful-Reset',LensMvpAdsOnly=True,LensMvpSettingsBytes=lens['abi']['settingsBytes'],LensMvpFovSampleBytes=lens['abi']['fovSampleBytes'],LensMvpFovApplied=True,LensMvpFovCompensation=True)
 identity.update(AiAsyncComponentSHA256=ai['asyncComponentSha256'],AiAsyncComponentBytes=ai['asyncComponentBytes'],AiAsyncRelativePath=ai['asyncComponentRelativePath'],AiAsyncServiceReady=False,AiAsyncGameplayValidated=False,AiAsyncBridgeAbiVersion=ai['asyncAbiVersion'],AiAsyncMappingSize=ai['asyncMappingSize'],AiEnhancementComponentSHA256=ai['componentSha256'],AiEnhancementComponentBytes=ai['componentBytes'],AiEnhancementRelativePath=ai['componentRelativePath'],AiRootOwnership='user-managed; never replaced or recovered',ManagedComponentUpgradePolicy='non-audio managed outputs replaced transactionally; audio retains compatible existing groups unless explicit upgrade/repair; bundled payload identity remains exact',AiActivation='next-game-startup-only',AiConfiguration='startup-memory-only',LensThresholdComparator='>',LensForceTestKey='F8',LensForceUsesOriginalFov=True)
 identity.update(AudioEnhancementVersion='1.3.0',AudioEnhancementDisplayName='音频修复增强',AudioEnhancementArchiveSHA256='6b8a32e7ccba694d02fc77383cd0a0ce3872d7c4d967d405b971b48f04ba0956',AudioEnhancementArchiveBytes=1225756,AudioEnhancementControlABI=None,AudioEnhancementExistingPolicy='compatible complete groups reused, unknown identity labelled custom/unconfirmed; explicit repair only replaces',AudioEnhancementOffPolicy='retire only the unchanged installed group identified by its installation receipt; preserve user-owned or modified files',AudioEnhancementPrivateHostGameplay='NOT_RUN')
 identity.update(LensMaskResolutionModes=[0,1,2],LensMaskResolutionDivisors=[1,2,4],LensSpatialTransitionSupport=lens['spatialTransition'],LensDisplaySettingsProtocol='EffectControl request8 v1')
 identity.update(LensTemporalFadeEnabled=False,LensEdgeFeatherShortSidePercent=5,LensEdgeFeatherPixels=[4,12],LensPerformanceCapture=lens['performanceCapture'],LensManualCapture=lens['manualCapture'],LensMarkerNotice=lens['markerNotice'],LensModPostProcessZoom=lens['modPostProcessZoom'])
 identity.update(settings_identity(registry))
 assert sha(native)==c['TemplateSHA256']==meta['template_sha256']
 (O/'build-identity.json').write_text(json.dumps(identity,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
 from verify_feature_contracts import verify
 verify(c,S/'feature-contracts.json',O/'feature-contracts-report.json')
 return c
def compiler_path():
 # Standalone DLL fixtures collect these arguments outside the main supervisor.
 return os.environ.get('BF2OE_CSC') or str(Path(os.environ.get('WINDIR','C:/Windows'))/'Microsoft.NET/Framework/v4.0.30319/csc.exe')

def build():
 subprocess.run([sys.executable,'-B',str(S/'Host/Resources/SmokeSupport/package_support.py')],check=True)
 prepare()
 files=['Settings.cs','CatalogStore.cs','TargetPath.cs','GameProcess.cs','GameLocator.cs','FailureHelp.cs','MainForm.cs','FullscreenErrorForm.cs','FeatureUiRows.cs','WeaponActionModule.cs','TutorialForm.cs','UsageHelpForm.cs','AiDiagnostics.cs','CpuSetsController.cs','CpuSetsForm.cs','ProductAssembly.cs','MotionCollector.cs','MotionCliConsole.cs']
 files += [p.name for p in sorted(S.glob('MainForm.Workspace*.cs'))]
 files += [p.name for p in S.glob('*Dialog.cs')]
 args=[compiler_path(),'/nologo','/optimize+','/codepage:65001','/target:winexe','/out:'+str(O/PRODUCT_FILENAME),'/win32manifest:'+str(S/'app.manifest'),'/win32icon:'+str(S/'Assets/app.ico')]
 args+=['/r:'+r for r in ['System.Core.dll','System.Xml.dll','System.Windows.Forms.dll','System.Drawing.dll','System.Web.Extensions.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll']]
 for path,name in [(O/'catalog.bfc','catalog.bfc'),(O/'stock-bf2-150.gz','stock-bf2-150-gzip'),(O/'BF2OE.resources.zip','BF2OE.resources.zip'),(O/'BF2OEMenu.zip','BF2OEMenu.zip'),(O/'AIService.runtime.zip','AIService.runtime.zip'),(W/'custom-kit/BF2OE.CustomKit.Experimental.zip','BF2OE.CustomKit.Experimental.zip'),(W/'custom-kit/bf2oe_progression_runner.py','bf2oe-progression-runner'),(S/'Assets/app.ico','app.ico'),(S/'Assets/BF2OE.CPython27.Runtime.Bundle.zip','bf2oe-cpython27-runtime-bundle')]:args+=['/resource:'+str(path)+','+name]
 args+=['/resource:'+str(S/'Assets'/n)+','+n for n in ['BF2OE.HudCorrective.dll','BF2OE.HudCorrectiveLoader.exe']]
 args+=['/resource:'+str(S/'Assets/BF2AudioRedux-1.3.0.zip')+',BF2OE.AudioRedux.1.3.0.zip']
 args+=['/resource:'+str(S/'Assets/SmokeSupport.zip')+',SmokeSupport.zip']
 args+=['/resource:'+str(S/'Assets/BF2OE.LensMVP.dll')+',BF2OE.LensMVP.dll']
 args+=['/resource:'+str(S/'Assets/BF2OE.ProfileCheck.exe')+',BF2OE.ProfileCheck.exe']
 args+=['/resource:'+str(S/'Assets/lens-marker-help.png')+',lens-marker-help.png']
 ordinary=S.parents[1]/json.loads((S/'ai-enhancement-component.json').read_text(encoding='utf-8'))['componentSource']
 args+=['/resource:'+str(ordinary)+',BF2OE.AIDLL.V022.dll','/resource:'+str(S/'Assets/BF2OE.AIDLL.Async004E.dll')+',BF2OE.AIDLL.Async004E.dll']
 for name in ('Collect-AIPerformance.ps1','AIPerformance.Cpu.ps1','AIPerformance.Collision.ps1','AIPerformance.Stacks.ps1','AIPerformance.wprp',
              'AIPerformance.Frames.ps1','PresentMon-2.3.1-x64.exe','PresentMon-LICENSE.txt'):
  args+=['/resource:'+str(S.parents[1]/'diagnostics'/name)+',ai-monitor-'+name]
 for path,name in [(O/'build-identity.json','build-identity'),(S/'CpuSets/tools/bf2_default_cpu_sets.ps1','cpu-sets-tool'),(S/'CpuSets/reports/a2/current-image-callsite-20260930-001.txt','cpu-sets-evidence')]:args+=['/resource:'+str(path)+','+name]
 for name,file in [('weapon-actions-html','weapon-actions.html'),('weapon-actions-html-en','weapon-actions.en.html'),
                   ('weapon-actions-codes','weapon-actions-codes.json')]:
  args+=['/resource:'+str(TUTORIALS/file)+','+name]
 args += [str(S.parent/'native/smoke_occlusion/host/SmokeIndependent.cs')]
 args += [str(S/n) for n in files]+[str(p) for p in (S/'Host').rglob('*.cs')]+[str(O/name) for name in GENERATED_SOURCES]+[str(S/'Program.cs')]
 subprocess.run(args,check=True)
def test():
 app=O/PRODUCT_FILENAME
 routeExe=O/'PythonRouteFinalImageTests.exe'
 routeArgs=[compiler_path(),'/nologo','/target:exe','/codepage:65001','/out:'+str(routeExe),str(S/'tests/PythonRouteFinalImageTests.cs')]
 subprocess.run(routeArgs,check=True)
 subprocess.run([str(routeExe),str(W/'artifacts/bf2-native-v440/runtime-template.exe'),str(app)],check=True)
 checker=O/'VerifyCurrentSettings.exe'
 subprocess.run([compiler_path(),'/nologo','/target:exe','/platform:x86','/codepage:65001','/r:System.Core.dll','/out:'+str(checker),str(S.parents[1]/'tests-unified/VerifyCurrentSettings.cs')],check=True)
 subprocess.run([str(checker),str(app),VERSION],check=True)
if __name__=='__main__':
 build()
 if '--test' in sys.argv:test()


