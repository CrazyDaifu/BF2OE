from pathlib import Path
import subprocess,json,hashlib
O=Path(__file__).resolve().parent;R=O.parents[1];N=R/'work/native/custom_kit_p349'
e=(N/'editor.hpp').read_text();b=(N/'bot_candidate.hpp').read_text();t=(N/'traveler.hpp').read_text();h=(N/'extra_diagnostic.hpp').read_text()
checks={
 'select_before_item_read':e.index('ExtraDiagnostic::Select,1')<e.index('field(item,0x14)==target'),
 'drop_before_erase':e.index('ExtraDiagnostic::Drop,3')<e.index('eraseExtraRecord(i);++CustomKitP349LifecycleTrace.dropped'),
 'create_before_virtual':e.index('ExtraDiagnostic::Create,1')<e.index('U transform=((Query)'),
 'create_after_record':e.index('e->owner=lease.owner')<e.index('ExtraDiagnostic::Create,0'),
 'player_rebuild_before_native':'ExtraDiagnostic::Rebuild,1,kit,ActiveHead,0,0,0,0,1,ActiveId,ActiveTemp);((Rebuild)0x596080)(kit)' in e,
 'bot_rebuild_before_native':'ExtraDiagnostic::Rebuild,2,kit,ActiveHead,0,0,0,0,2,ActiveId,ActiveTemp);((Rebuild)0x596080)(kit)' in b,
 'explicit_sources':all(x in y for x,y in [('makeExtra(kit,root,target,link,1)',e),('makeExtra(kit,root,target,link,2)',b),('makeExtra(ticket.oldKit,ticket.oldTemplate,target,link,3)',t)]),
 'no_global_source':'SourceScope' not in h and 'static U Source' not in h,
 'logger_no_game_field_reads':'field(' not in h and '0x596080' not in h,
 'schema_no_runtime_config':'RuntimeConfig' not in h,
}
assert all(checks.values()),checks
exe=Path('/tmp/bf2-extra-diag-test')
c=subprocess.run(['g++','-std=c++17','-fpermissive','-w',str(O/'test_logger.cpp'),'-o',str(exe)],capture_output=True,text=True);(O/'compile.log').write_text(c.stdout+c.stderr);c.check_returncode()
r=subprocess.run([str(exe)],capture_output=True,text=True);r.check_returncode();print(r.stdout,end='');print('PASS',len(checks),'source integration checks')
(O/'result.json').write_text(json.dumps({'passed':True,'host_output':r.stdout.strip(),'integration_checks':checks,'limitations':'Actual diagnostic header compiled and executed with Win32 I/O doubles. No Windows/native game execution or full MSVC runtime build. No gameplay correctness claim.','source_sha256':{f:hashlib.sha256((N/f).read_bytes()).hexdigest() for f in ['extra_diagnostic.hpp','editor.hpp','bot_candidate.hpp','traveler.hpp']}},indent=2)+'\n')
