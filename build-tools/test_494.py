"""Focused offline fixtures. Executes only newly compiled test/validator binaries."""
from pathlib import Path
import argparse,json,shutil,subprocess,sys,tempfile,types
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'build-tools'))
import build

def template_identity_cases(out):
 """Stage profile and tweak pairs for the production checker."""
 cases=[]
 def add(label,name,text,required,absent=(),tweak=None,code=0):
  directory=out/label/'BF2OE'
  directory.mkdir(parents=True)
  path=directory/(name+'.ini')
  path.write_text(text,encoding='utf-8')
  if tweak is not None:
   (directory.parent/(name+'.tweak')).write_bytes(tweak)
  cases.append((label,path,code,required,absent))
 add('headerless-standalone','local_profile','Ammo.chamber on\n',
     ('[PROFILE PASS]','[TEMPLATE NOT CHECKED]','weapon=pending'),('[REGISTERED]','weapon=local_profile'))
 add('identity-from-tweak','variant','Lens.PostProcess 1\n',
     ('[TEMPLATE FROM TWEAK] original_weapon','[LENS PROFILE] weapon=original_weapon'),
     ('weapon=variant',),b'rem local comment \xff\r\nObjectTemplate.activeSafe GenericFireArm original_weapon\r\n')
 add('tweak-before-registration-hint','RIF_MCX_MULTI','Lens.PostProcess 1\n',
     ('[TEMPLATE FROM TWEAK] replacement','[LENS PROFILE] weapon=replacement'),
     ('[REGISTERED]','[REGISTERED TEMPLATE HINT]'),b'ObjectTemplate.activeSafe GenericFireArm replacement\n')
 add('ambiguous-tweak-no-hint','RIF_MCX_MULTI','Ammo.chamber on\n',
     ('[TEMPLATE NOT CHECKED]','weapon=pending'),('[REGISTERED]','[REGISTERED TEMPLATE HINT]'),
     b'ObjectTemplate.create GenericFireArm first\nObjectTemplate.create GenericFireArm second\n')
 add('registered-template-hint','RIF_MCX_MULTI','Action.idle.sidezoom ready\n',
     ('[REGISTERED TEMPLATE HINT] RIF_MCX_MULTI','[REGISTERED] weapon=RIF_MCX_MULTI'))
 add('registered-unsupported-override','usrif_mk47','Candidate.reload.normal.1 normal alternate\n',
     ('[REGISTERED] weapon=usrif_mk47','[CAPABILITY ERROR] Candidate.reload.normal.1'),code=1)
 add('old-template-header','differently_named','WeaponProfile.weapon manual_template\nAmmo.chamber off\n',
     ('Command: WeaponProfile.weapon',),('[TEMPLATE FROM TWEAK]',),
     b'ObjectTemplate.activeSafe GenericFireArm selected_from_tweak\n',code=1)
 return cases


def profile_checks(helper,out):
 """Black-box the production CLI; every fixture must remain byte-for-byte read-only."""
 base='rem check fixture\n'
 cases=[
  ('minimum',base,0,'[PROFILE PASS]'),
  ('uppercase.INI',base,0,'[PROFILE PASS]'),
  ('legacy-name.con',base,1,'profile must use the .ini extension'),
  ('wrong-extension.json',base,1,'profile must use the .ini extension'),
  ('bom-comments-crlf','\ufeffrem 中文说明\r\nLens.PostProcess 1\r\n\tREM comment\r\n',0,'[PROFILE PASS]'),
  ('unknown-command','Action.reload.typo reload\n',1,'Command: Action.reload.typo'),
  ('legacy-json','{"version":1,"weapon":"usrif_mk47"}',1,'legacy JSON profiles are not supported'),
  ('legacy-json-after-comment','rem old format\n {"version":1}',1,'legacy JSON profiles are not supported'),
  ('legacy-json-array','[]',1,'legacy JSON profiles are not supported'),
  ('old-text-version','WeaponProfile.version 2\n',1,'Command: WeaponProfile.version'),
  ('duplicate-action','Candidate.reload.normal.1 reload\nCANDIDATE.RELOAD.NORMAL.1 other\n',1,'duplicate or conflicting declaration'),
  ('old-base','Action.reload.normal.base ordinary\n',1,'Command: Action.reload.normal.base'),
  ('old-alt','Action.reload.normal.alt alternate\n',1,'Command: Action.reload.normal.alt'),
  ('pair-base-off','Candidate.reload.normal.1 off alternate\n',1,'unsupported value/type/range'),
  ('pair-alt-off','Candidate.reload.normal.1 ordinary off\n',1,'unsupported value/type/range'),
  ('compact-pair','Candidate.reload.normal.1 "普通 名" "备用 名"\n',0,'[PROFILE PASS]'),
  ('first-deploy-pair','Action.deploy.first ordinary alternate\n',1,'wrong reference kind'),
  ('numbered-deploy','Candidate.deploy.1 draw1\nCandidate.deploy.2 draw2\n',0,'Candidate.deploy.1 and .2 take ordinary draw Bundles'),
  ('single-first-deploy','Action.deploy.first first\n',0,'Action.deploy.first takes a single Trigger'),
  ('first-deploy-sound','Sound.deploy.first S_DrawFirst\n',0,'Sound.deploy.first = "S_DrawFirst"'),
  ('deploy-sound','Sound.deploy.1 F\nSound.deploy.2 B\n',0,'Sound.deploy.2 = "B"'),
  ('optic-sound','Sound.optic.hip.toAlt S_FlipAlt\n',0,'Sound.optic.hip.toAlt = "S_FlipAlt"'),
  ('side-fov-default','Aim.side.zoomFov\n',0,'Aim.side.zoomFov = current main FOV'),
  ('side-fov-hip','Aim.side.zoomFov 0\n',0,'Aim.side.zoomFov = 0 (hip FOV)'),
  ('side-fov-native-unit','Aim.side.zoomFov 0.8\n',0,'Aim.side.zoomFov = 0.800 radians'),
  ('side-fov-outside-range','Aim.side.zoomFov 3.001\n',1,'unsupported value/type/range'),
  ('single-optic','Action.optic.hip.toAlt hip\nAction.optic.hip.toBase base\n',0,'each take one Bundle shared by HIP and ADS'),
  ('retired-holster','Action.holster off\n',1,'holster is a generic display motion'),
  ('arbitrary-engine-command','AnimationSystem.createBundle reload\n',1,'unknown command/action'),
  ('inline-comment','Candidate.reload.normal.1 reload rem comment\n',1,'invalid text syntax'),
  ('extra-value','Action.deploy.first reload other\n',1,'wrong reference kind'),
  ('empty-placeholder','Candidate.reload.normal.1\n',0,'[PROFILE PASS]'),
  ('empty-name','Candidate.reload.normal.1 ""\n',1,'unsupported value/type/range'),
  ('unterminated-quote','Candidate.reload.normal.1 "name\n',1,'invalid text syntax'),
  ('quoted-exact-utf8','Candidate.reload.normal.1 "Reload 普通"\n',0,'[PROFILE PASS]'),
  ('quoted-off-name','Candidate.reload.normal.1 "off"\nSound.reload.normal.1 "off"\n',0,'Sound.reload.normal.1 = "off" (exact resource name)'),
  ('action-off','Candidate.reload.normal.1 OFF\n',0,'[PROFILE PASS]'),
  ('max-name','Candidate.reload.normal.1 '+('a'*95)+'\n',0,'[PROFILE PASS]'),
  ('too-long-name','Candidate.reload.normal.1 '+('a'*96)+'\n',1,'unsupported value/type/range'),
  ('sound-unknown','Sound.reload.typo sound\n',1,'Command: Sound.reload.typo'),
  ('sound-duplicate','Sound.reload.fast.1 sound\nsound.reload.fast.1 off\n',1,'duplicate or conflicting declaration'),
  ('numbered-sound','Sound.reload.fast.1 muted\nSound.reload.fast.2 cue\n',0,'Sound.reload.fast.2 = "cue" (exact resource name)'),
  ('sound-empty','Sound.reload.fast.1 ""\n',1,'unsupported value/type/range'),
  ('invalid-utf8',base.encode()+b'rem \xff\n',1,'invalid text syntax/UTF-8'),
  ('embedded-nul',base.encode()+b'rem \x00\n',1,'invalid text syntax/UTF-8'),
  ('empty-file',b'',1,'empty/too large'),
  ('max-file',base+'rem '+('x'*(16384-len(base)-4)),0,'[PROFILE PASS]'),
  ('too-large',base+'rem '+('x'*(16385-len(base)-4)),1,'empty/too large'),
 ]
 for command in ('Reload.normal.timeMs','Reload.fast.timeMs','Reload.empty.timeMs','Reload.fast.speed',
                 'Candidate.reload.empty.1','Action.reload.empty','Sound.reload.empty.1',
                 'Candidate.deploy.first.1','Action.deploy.first.alternate','Action.deploy',
                 'Candidate.optic.hip.toAlt.1','Action.optic.main.toBase',
                 'Candidate.inspect.3','Candidate.inspect.4','Sound.inspect.3','Action.inspect.1',
                 'Action.idle.side','Action.idle.hip','Action.move','Action.aim.main.in','Action.aim.side.out',
                 'Sound.reload.fast.alternate','Hud.crosshair.main','Hud.crosshair.hip'):
  cases.append(('retired-'+command+'.ini',command+'\n',1,'Command: '+command))
 for slot in ('hip','main'):
  for label,value in (('blank',''),('name',' fire'),('off',' off'),('paired',' first second')):
   cases.append(('fire-'+slot+'-'+label,'Action.fire.'+slot+value+'\n',1,'remove Action.fire.*'))
 cases.extend([
  ('native-fire-default',base,0,'[NATIVE FIRE]'),
  ('fire-command-case','AcTiOn.FiRe.MaIn zoom_fire\n',1,'code=14'),
  ('fire-side-case','ACTION.FIRE.SIDE OFF\n',1,'code=14'),
  ('side-idle-pair','Action.idle.sidezoom base alt\n',0,'[PROFILE PASS]'),
 ])
 # The lexical inventory handles exact quoted UTF-8 and distinguishes trigger/bundle.
 graph=out/'source-inventory.inc'
 graph_bytes=('rem lexical declarations only\nAnimationSystem.createBundle "Reload 普通"\nAnimationSystem.createBundle "Reload 备用"\nAnimationSystem.createFloatTrigger "First Trigger"\nAnimationSystem.createTrigger Trigger First2\n').encode('utf-8')
 graph.write_bytes(graph_bytes)
 graph_cases=[
  ('inventory-quoted-pair','Candidate.reload.normal.1 "Reload 普通" "Reload 备用"\n',0,'[REFERENCE INVENTORY PASS]'),
  ('inventory-trigger','Action.deploy.first "First Trigger"\n',0,'[REFERENCE INVENTORY PASS]'),
  ('inventory-deploy-mismatch','Candidate.deploy.1 "Reload 普通"\nCandidate.deploy.2 First2\n',1,'Candidate.deploy.2 = First2; expected bundle declaration'),
  ('inventory-reload-alt-missing','Candidate.reload.fast.2 "Reload 普通" MissingAlt\n',1,'Candidate.reload.fast.2 [ALT] = MissingAlt; expected bundle declaration'),
  ('inventory-optic-mismatch','Action.optic.hip.toBase First2\n',1,'Action.optic.hip.toBase = First2; expected bundle declaration'),
  ('inventory-side-case','Action.idle.sidezoom "reload 普通"\n',1,'Action.idle.sidezoom = reload 普通; expected bundle declaration'),
  ('inventory-case-sensitive','Candidate.reload.normal.1 "reload 普通"\n',1,'[REFERENCE UNRESOLVED]'),
  ('inventory-kind-mismatch','Action.deploy.first "Reload 普通"\n',1,'Action.deploy.first = Reload 普通; expected trigger declaration'),
 ]
 results=[]
 for name,value,expected,token in cases+graph_cases:
  p=out/(name if Path(name).suffix else name+'.ini')
  raw=value if isinstance(value,bytes) else value.encode('utf-8');p.write_bytes(raw)
  command=[str(helper),str(p)]+([str(graph)] if name.startswith('inventory-') else [])
  v=subprocess.run(command,capture_output=True,text=True,encoding='utf-8')
  assert v.returncode==expected and token in v.stdout,(name,v.returncode,v.stdout,v.stderr)
  assert p.read_bytes()==raw and graph.read_bytes()==graph_bytes,(name,'preflight changed input bytes')
  if '[PROFILE PASS]' in v.stdout:
   assert '[GAME BINDING NOT TESTED]' in v.stdout and '[SOUND RUNTIME NOT CHECKED]' in v.stdout,(name,v.stdout)
  if name=='unknown-command':assert str(p)+':1:1 byte=' in v.stdout,v.stdout
  results.append({'case':name,'exit':v.returncode,'report':v.stdout})
 for name,path,code,need,exclude in template_identity_cases(out):
  before=path.read_bytes()
  tweak=path.parent.parent/(path.stem+'.tweak')
  tweak_before=tweak.read_bytes() if tweak.exists() else None
  v=subprocess.run([str(helper),str(path)],capture_output=True,text=True,encoding='utf-8')
  assert v.returncode==code and all(token in v.stdout for token in need) and not any(token in v.stdout for token in exclude),(name,v.returncode,v.stdout,v.stderr)
  assert path.read_bytes()==before and (not tweak.exists() if tweak_before is None else tweak.read_bytes()==tweak_before)
  results.append({'case':name,'exit':v.returncode,'report':v.stdout})
 # The blank template and MCX example are the only current tutorial exports.
 for name,stem in (('weapon-template.ini','blank'),('MCX_weapon.ini','MCX')):
  p=ROOT/'work/bf2-native/Tutorials/Examples/WeaponActions2'/name;before=p.read_bytes()
  if stem=='blank':assert (ROOT/'ProfileTemplates'/name).read_bytes()==before
  v=subprocess.run([str(helper),str(p)],capture_output=True,text=True,encoding='utf-8')
  assert v.returncode==0 and '[PROFILE PASS]' in v.stdout and '[TEMPLATE NOT CHECKED]' in v.stdout and p.read_bytes()==before,(stem,v.stdout)
  assert '[GAME BINDING NOT TESTED]' in v.stdout and '[SOUND RUNTIME NOT CHECKED]' in v.stdout
  named=out/('authoring-'+stem)/'RIF_MCX_MULTI.ini'
  named.parent.mkdir()
  named.write_bytes(before)
  graph=ROOT/'build-tools/weapon-profile-sources/RIF_MCX_MULTI/AnimationSystem1p.inc'
  v=subprocess.run([str(helper),str(named),str(graph)],capture_output=True,text=True,encoding='utf-8')
  assert v.returncode==0 and '[REGISTERED]' in v.stdout and '[REFERENCE INVENTORY PASS]' in v.stdout and named.read_bytes()==before,(stem,v.stdout)
  results.append({'case':'authoring-'+stem,'exit':v.returncode,'report':v.stdout})
 # Verify the registered examples without treating inventory as runtime binding.
 registry=json.loads((ROOT/'build-tools/weapon-profiles.json').read_text('utf-8'))
 for row in registry['profiles']:
  source=ROOT/'build-tools'/row['source'];source_before=source.read_bytes()
  p=out/('registered-source-'+row['symbol'])/(row['weapon']+'.ini')
  p.parent.mkdir(exist_ok=True)
  p.write_text('rem registered fixture\n','utf-8')
  v=subprocess.run([str(helper),str(p),str(source)],capture_output=True,text=True,encoding='utf-8')
  assert v.returncode==0 and '[REFERENCE INVENTORY PASS]' in v.stdout and row['profile'] in v.stdout,(row['weapon'],v.stdout)
  assert '[GAME BINDING NOT TESTED]' in v.stdout and '[SOUND RUNTIME NOT CHECKED]' in v.stdout and source.read_bytes()==source_before
  results.append({'case':'registered-source-'+row['symbol'],'exit':v.returncode,'report':v.stdout})
 return results

def portable_profile():
 """Compile only a temporary Linux CLI; never invokes the Windows build chain."""
 if not sys.platform.startswith('linux'):raise RuntimeError('This temporary test mode is Linux-only; it will not produce a Windows EXE.')
 compiler=shutil.which('g++') or shutil.which('clang++')
 if compiler is None:raise RuntimeError('Portable profile tests require g++ or clang++; no Windows fallback is permitted.')
 with tempfile.TemporaryDirectory(prefix='bf2oe-profile-v2-') as folder:
  out=Path(folder);helper=out/'profile_check'
  subprocess.run([compiler,'-std=c++17','-O2',str(ROOT/'build-tools/profile_check.cpp'),'-o',str(helper)],check=True)
  results=profile_checks(helper,out)
  print(json.dumps({'status':'PASS','profileCases':len(results),'platform':'temporary native Linux CLI','windowsBuild':'NOT_RUN','hostBridge':'NOT_RUN','game':'NOT_RUN','caseNames':[r['case'] for r in results]},ensure_ascii=False,indent=2))


def main():
 build.LOGDIR.mkdir(exist_ok=True);build.find_tools()
 out=ROOT/'work/artifacts/validation494';out.mkdir(parents=True,exist_ok=True)
 header=(ROOT/'work/native/custom_kit_p349/selection_history.hpp').resolve().as_posix()
 source=out/'history_fixture.cpp'
 source.write_text('''#include <cassert>
#include <cstdio>
#include "'''+header+'''"
int main(){
 using namespace SelectionHistory;Book<2,28> book={};
 assert(book.previous(1,11,3,0)==0);
 book.commit(1,11,3,0,100);assert(book.previous(1,11,3,0)==100);
 // No commit after failure: the success receipt remains the old value.
 assert(book.previous(1,11,3,0)==100);
 assert(book.previous(1,12,3,0)==0&&book.previous(1,11,4,0)==0);
 assert(book.previous(1,11,3,1)==0&&book.previous(2,11,3,0)==0);
 book.commit(1,11,3,1,200);assert(book.previous(1,11,3,0)==100);
 // Actor/Soldier identity is intentionally not a Book key: respawn preserves Player history.
 assert(book.previous(1,11,3,1)==200);
 for(Word count=1;count<300;count++)for(Word last=0;last<=count;last++){
  Word eligible=eligibleCount(count,last),seen=0;
  for(Word n=0;n<eligible;n++){Word index=poolIndex(n,count,last);assert(index<count);if(count>1&&last<count)assert(index!=last);++seen;}
  assert(seen==(count>1&&last<count?count-1:count));
 }
 assert(eligibleCount(1,0)==1&&poolIndex(0,1,0)==0);
 for(Word i=0;i<10000;i++)book.commit(1,i+1,i,0,i+10);
 book.clear();assert(book.previous(1,10000,9999,0)==0);
 puts("history scalar isolation/respawn/group/subset/singleton/capacity/reset PASS");
}
''','utf-8')
 exe=out/'history_fixture.exe'
 build.run([build.tool('cl'),'/nologo','/std:c++17','/utf-8','/O2','/MT','/EHsc',str(source),'/Fo'+str(out)+'\\','/Fe'+str(exe)])
 build.run([str(exe)])
 helper=ROOT/'work/artifacts/profile-tools/BF2OE.ProfileCheck.exe'
 if not helper.exists():build.build_profile_tools()
 results=profile_checks(helper,out)
 # Only actual disconnect/reset callbacks are registered, regardless of rule enablement.
 loader=(ROOT/'work/custom-kit/bf2oe_progression_loader.py').read_text('utf-8')
 start=loader.index('# History belongs');end=loader.index('_bf2oe_files =',start)
 handlers={};calls=[];fake=types.SimpleNamespace(registerHandler=lambda event,callback:handlers.setdefault(event,[]).append(callback))
 module_name='bf2oe_selection_history_lifecycle';sys.modules.pop(module_name,None)
 env={'sys':sys,'imp':types.SimpleNamespace(new_module=types.ModuleType),'host':fake,'bf2oe_native':types.SimpleNamespace(selection_history_reset=lambda scope:calls.append(scope))}
 exec(loader[start:end],env);exec(loader[start:end],env)
 assert set(handlers)=={'PlayerDisconnect','Reset'} and all(len(v)==1 for v in handlers.values())
 player=lambda ai,remote:types.SimpleNamespace(isAIPlayer=lambda:ai,isRemote=lambda:remote)
 handlers['PlayerDisconnect'][0](player(False,True));assert calls==[]
 handlers['PlayerDisconnect'][0](player(False,False));assert calls==[1]
 handlers['PlayerDisconnect'][0](player(True,False));assert calls==[1]
 handlers['Reset'][0](0);assert calls==[1,3]
 handlers['PlayerDisconnect'][0](object());assert calls==[1,3,1]
 sys.modules.pop(module_name,None)
 report={'status':'PASS','nativeHistoryFixture':'PASS','profileCases':results,'lifecycleCallbacks':'single registration; remote human keeps all; local human clears Traveler only; AI is handled by native per-player BOT boundary; round clears all; unknown Python clears Traveler only; no spawn/death clearing','game':'NOT_RUN'}
 (out/'test-results.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n','utf-8')
 print('494 focused fixtures PASS:',len(results),'Profile cases plus compiled history and lifecycle callbacks')
if __name__=='__main__':
 parser=argparse.ArgumentParser();parser.add_argument('--portable-profile',action='store_true',help='only compile a temporary native Linux CLI and run current profile fixtures; never builds Windows EXE')
 args=parser.parse_args()
 if args.portable_profile:portable_profile()
 else:main()
