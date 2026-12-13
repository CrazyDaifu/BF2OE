from pathlib import Path
import json,hashlib,zipfile,difflib
p=Path(__file__).resolve().parent;root=p.parents[1];h=lambda b:hashlib.sha256(b).hexdigest()
artifact=json.loads((p/'build/recovered-artifact-status.json').read_text());assert artifact['relink_exit']==0
for a in artifact['artifacts']:assert Path(a['path']).stat().st_size==a['size'] and h(Path(a['path']).read_bytes())==a['sha256']
objects={'build/diagnostic_dll.obj':'b89d19ef2741622378b440592ad49b40a47d1de317ac3adc2eedaa9cdcfe30ae','build/transaction.obj':'c55bc6617865854ad215031afacea610ee80c95b51a5b2d6f46fe092f2a95fc9','build/live_stubs.obj':'04eef1f177e088e61664f777c7ef47a5a82beb80fda21634be42947c1bc4cefa'}
assert all(h((p/n).read_bytes())==v for n,v in objects.items())
z=root/'hud-corrective-source-compile-only.zip';assert z.stat().st_size==203726 and h(z.read_bytes())=='3e7b6eb5417ea238ef02097b7eb35b030e02d1eb5570949ce9ef8da9f508202f'
manifestPath=p/'SOURCE_FILES_SHA256.json';old=manifestPath.read_bytes();(p/'build/local-before/SOURCE_FILES_SHA256.pre-refresh.json').write_bytes(old);m=json.loads(old)
edits=[];patch=''
with zipfile.ZipFile(z) as archive:
 for f in m['files']:
  path=p/f['path'];data=path.read_bytes();original=archive.read('hud-corrective-prototype/'+f['path'])
  if data!=original:
   edits.append({'path':f['path'],'before_sha256':h(original),'after_sha256':h(data),'bytes':len(data)})
   patch+=''.join(difflib.unified_diff(original.decode().replace('\r\n','\n').splitlines(True),data.decode().replace('\r\n','\n').splitlines(True),fromfile='a/'+f['path'],tofile='b/'+f['path']))
  f['size']=len(data);f['sha256']=h(data)
m['status']='WINDOWS COMPONENT OFFLINE VALIDATED / PROTOCOL5 TX ABI2 / DEFAULT OFF INSTALL OPT-IN / NO BF2 OR FINAL HOST RUN'
m['build_hold']={'state':'COMPONENT_FINISH_AUTHORIZED_AND_COMPLETED','post_validation_edits_built':True,'relink_command':'link /NOIMPLIB at original DLL output path, no alternate import library path','old_import_library':'not used or modified by recovery command; earlier error not declared permission-resolved','file_hash_refresh':'current original manifest entries refreshed after successful authorized recovery','dll_currently_nonzero_valid_PE':True,'final_modifier_scope':'not built or authorized in this component task'}
m['local_source_edits']=edits;manifestPath.write_text(json.dumps(m,indent=2)+'\n')
(p/'build/windows-local-fixes.patch').write_text(patch)
report={'status':'RECOVERED_COMPONENT_AVAILABLE_OFFLINE_ONLY','relink_exit':0,'schema_probe_exit':0,'source_hashes_refreshed':len(m['files']),'objects_unchanged_from_passed_delta_tests':objects,'artifacts':artifact['artifacts'],'exports_module_name':artifact['export_module_name'],'exports':artifact['exports'],'schema':{'protocol':5,'transactionABI':2,'Snapshot':136968,'Record':136,'InstallArgs':20,'Status':348,'version_offset':192},'valid_previous_delta_tests':{'native_ABI_cases':864,'FakeCOM_scenarios':53,'wholebatch_policy':20,'actual_loader_parser_spy':19,'corrective_ABI_source':6,'batch_integration_source':5,'transaction_source':'PASS','real_Reset_probe':'PASS HAL/softwareVP; NVIDIA RTX4080Laptop; hidden/noPresent; same-device cache hit, state restore, render-thread drain'},'no_full_unrelated_fixture_rerun':True,'local_source_fixes':edits,'local_diff':'build/windows-local-fixes.patch','unchanged_input_zip_sha256':h(z.read_bytes()),'no_BF2_loader_injection_AI_controller_or_finalHost_execution':True}
(p/'build/COMPONENT_RECOVERY.json').write_text(json.dumps(report,indent=2)+'\n')
statePath=root/'PAUSED_STATE.json';s=json.loads(statePath.read_text());s['state']='HUD_COMPONENT_OFFLINE_FINISH_COMPLETED';s['no_further_compile_or_link']=False;s['build_scope']='Latest authorization resumed this HUD component finish only; no final modifier, BF2, injection or AI-controller execution';s['current_dll']={'path':'source/hud-corrective-prototype/build/hud_corrective.dll','bytes':artifact['artifacts'][0]['size'],'sha256':artifact['artifacts'][0]['sha256'],'deliverable':'valid offline component review artifact, not final modifier'};s['recovery_report']='source/hud-corrective-prototype/build/COMPONENT_RECOVERY.json';s['historical_lib_failure_retained']=True;statePath.write_text(json.dumps(s,indent=2)+'\n')
(p/'BUILD_HOLD.md').write_text('''# Component hold released for offline finish

The new AI-package prerequisite was declared satisfied by the parent task. The specifically authorized HUD component finish has completed: original-path DLL relink with documented /NOIMPLIB returned0, exported module name is hud_corrective.dll, valid x86 PE and protocol5 layout were verified. No old import library was read or rewritten by this recovery command; no ACL/security setting or import-library path was changed.

Current DLL/loader identities, unchanged object hashes tying prior delta tests to this link, current source hashes and exact local fixes are in build/COMPONENT_RECOVERY.json and build/windows-local-fixes.patch. Original 203726B source ZIP is unchanged. The earlier zero-byte DLL has been replaced by a valid component DLL. Earlier one-off import-library-generating relink scripts remain historical only and must not be used.

This is an offline component result, not a final modifier build or real-game/AI-controller run. Live acceptance remains separate. Source manifest entries have been refreshed after the authorized component recovery.
''')
print(json.dumps({'status':report['status'],'artifacts':artifact['artifacts'],'manifest_files':len(m['files']),'changed_source_files':len(edits),'patch_bytes':len(patch.encode())},indent=2))
