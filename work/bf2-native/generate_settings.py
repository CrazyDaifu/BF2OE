"""Single reviewed registry -> C# metadata/defaults/current ABI. No game writes."""
from pathlib import Path
import json,hashlib,re

SRC=Path(__file__).resolve().parent
def canonical(v):return json.dumps(v,sort_keys=True,separators=(',',':'),ensure_ascii=True).encode('ascii')
def lit(v):return json.dumps(v,ensure_ascii=True) if isinstance(v,str) else str(v).lower() if isinstance(v,bool) else str(v)
def q(s):return json.dumps(s,ensure_ascii=True)
def generate(out,host_only=False):
    out=Path(out);out.mkdir(parents=True,exist_ok=True)
    r=json.loads((SRC/'settings-registry.json').read_text(encoding='utf-8-sig'))
    fields=r['fields'];stored=[f for f in fields if f['persist']];words=[f for f in fields if f['nativeEncoding'].get('offset') is not None]
    fixed=r.get('fixedFeaturePolicy',{}).get('fields',[])
    fixed_by_key={row['key']:row['value'] for row in fixed}
    assert len(fixed_by_key)==len(fixed)
    by_stable={f['stableKey']:f for f in stored}
    for field in stored:
        for required in field.get('requiresSettings',[]):
            assert required in by_stable and required != field['stableKey'], ('Unknown/self setting dependency', required)
    for key,value in fixed_by_key.items():
        assert key in by_stable and type(value) is type(by_stable[key]['default'])
        assert value==by_stable[key]['default'],('Fixed policy/default mismatch',key)
    fixed_features={by_stable[key]['featureId'] for key in fixed_by_key}
    reserved=r.get('reservedNativeSlots',[])
    abi=r['runtimeAbi'];version=abi['configVersion'];size=abi['configBytes'];count=abi['configWords']
    assert len(stored)==r['counts']['persistedCanonicalKeys'] and len({f['stableKey'] for f in stored})==len(stored)
    slots=[dict(offset=f['nativeEncoding']['offset'],member=f['nativeEncoding']['member'],value=int(f['default'])) for f in words]+reserved
    slots.sort(key=lambda f:f['offset'])
    assert all(f['bytes']==4 and type(f['value']) is int and f['value']==0 for f in reserved)
    assert count*4==size and len(slots)==count-2 and {f['offset'] for f in slots}==set(range(8,size,4))
    assert len({f['member'] for f in slots})==len(slots)
    # Ownership is a checked projection of the same current ABI. Keep existing
    # shared ownership declarations; register the appended parameter words.
    contract_path=SRC/'feature-contracts.json'
    contracts=json.loads(contract_path.read_text(encoding='utf-8'))
    contracts.update(ConfigVersion=version,ConfigBytes=size)
    reserved_offsets={f['offset'] for f in reserved}
    # Reserved words replace their former projection, never a public setting.
    contracts['Fields']=[f for f in contracts['Fields'] if f['Offset'] not in reserved_offsets]
    for f in words:
        kit=f['stableKey'].startswith('custom-kit.') and f['nativeEncoding'].get('offset',0)>=368
        infantry_movement=f['featureId'] in ('infantry-vault','infantry-swim','infinite-sprint-stamina')
        transition=f['stableKey'] in ('lens.preserve-details.enabled','health-regen.kill-skip-delay.enabled','lens.region-scale-percent','ads-reload.anti-clip-enabled','ads-reload.anti-clip-angle-cap-millidegrees')
        if not (infantry_movement or f['stableKey'].startswith('ai.async.') or f['stableKey'].startswith(('ai.collision.', 'ai.trajectory.')) or kit or transition or f['stableKey']=='modern-reload.fast-reuse-percent' or f['stableKey'].startswith('aim-mode-switch.default-direction-limit-') or f['stableKey'].startswith('equipment-lifecycle.generic-holster.') or f['stableKey'].startswith(('lens.fov-','lens.thermal-','lens.enemy-highlight-')) or f['stableKey'] in ('lens.region-recognition-enabled','lens.ads-reticle-clip-enabled','lens.mask-refresh-frames','lens.disable-mod-postprocess-zoom.enabled','lens.mask-resolution-mode','lens.spatial-edge-transition-percent','lens.final-magnification-coefficient-permille','lens.maximum-component-extent-percent','aim-mode-switch.default-crosshair-enabled','aim-mode-switch.default-lowering-mm','aim-mode-switch.default-horizontal-mm','aim-mode-switch.default-max-magnification-permille','aim-mode-switch.default-roll-millidegrees','game-observation.debug-hotkeys.enabled','dynamic-crosshair.enabled','force-recoil-return.enabled','sprint-fire.enabled','jump-fire.enabled','persistent-weapon-crosshair.enabled','hud-widescreen.mode','chamber.capacity-threshold','chamber.capacity-maximum','handheld-ammo.counting-mode','equipment-lifecycle.generic-holster.enabled','equipment-lifecycle.first-deploy-trigger-mode','weapon-multi-zoom.enabled','weapon-multi-zoom.key','weapon-multi-zoom.wheel-threshold','weapon-multi-zoom.wheel-discard-excess','weapon-multi-zoom.wheel-step-wait-ms')):continue
        row=dict(Name=f['currentProperty'],Offset=f['nativeEncoding']['offset'],Bytes=4,Owners=[f['featureId']])
        prior=next((x for x in contracts['Fields'] if x['Name']==row['Name']),None)
        if prior is None:contracts['Fields'].append(row)
        else:assert prior==row,('Config ownership drift',prior,row)
    for f in reserved:
        row=dict(Name=f['member'],Offset=f['offset'],Bytes=f['bytes'],Owners=['core'])
        prior=next((x for x in contracts['Fields'] if x['Name']==row['Name']),None)
        if prior is None:contracts['Fields'].append(row)
        else:assert prior==row,('Reserved ABI ownership drift',prior,row)
    contract_path.write_text(json.dumps(contracts,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    digest=hashlib.sha256(canonical(r)).hexdigest()
    s=['// Generated by generate_settings.py from settings-registry.json.','using System;using System.IO;','namespace BF2Patcher {','public sealed partial class Settings {']
    for f in fields:
        if f['currentProperty'] in ('HealthRegen','OmniSprint','Any'):continue
        s.append('public '+f['type']+' '+f['currentProperty']+' {get;set;}')
    for c in r['nonPersistedSourceConstants']:
        aliases=[f for f in stored if f['stableKey'] in c['canonicalDefaultAliases']]
        assert aliases and all(f['default']==c['value'] for f in aliases)
        s.append('public const int '+c['name']+'='+str(c['value'])+';')
    s+=['}','internal static partial class ParameterSchema {','internal static void Initialize(Settings s) {']
    for f in fields:
        if f['currentProperty'] in ('HealthRegen','OmniSprint','Any'):continue
        s.append('s.'+f['currentProperty']+'='+lit(f['default'])+';')
    s+=['s.GrenadeReturn=s.QuickGrenade;','}','internal static void Validate(Settings s) { SettingsRegistry.ValidateScalars(s); }','}',
        'internal static partial class SettingsRegistry {','internal const string Digest='+q(digest)+';',
        'internal const int ConfigVersion='+str(version)+', ConfigBytes='+str(size)+', ConfigWordCount='+str(count)+';',
        'internal const int SemanticRevision='+str(r['settingsSemanticsVersion'])+';',
        'internal static readonly SettingDefinition[] Fields = new SettingDefinition[]{']
    for f in stored:
        n=f['nativeEncoding'];typ=f['type'];prop=f['currentProperty']
        # Kind is a UI diagnostic classification, never the persistence filter.
        kind='parameter' if typ=='string' or typ=='int' and f.get('valueKind')!='enum' else 'mode' if typ=='int' else 'flag'
        offset=n.get('offset');offset=-1 if offset is None else offset
        s.append('new SettingDefinition('+','.join([q(f['stableKey']),q(prop),q(typ),q(kind),lit(f['default']),str(f['minimum']),str(f['maximum']),str(f['step']),lit(f['allowZero']),str(offset),q(n['kind']),q(f['featureId']),'s=>s.'+prop,'(s,v)=>s.'+prop+'=('+typ+')v'])+'),')
    s+=['};','internal static bool IsFixedFeature(string id) { switch(id) {']
    for feature in sorted(fixed_features):s.append('case '+q(feature)+':return true;')
    s+=['default:return false;}}','internal static void NormalizeFixedFeatures(Settings s) {']
    for key,value in fixed_by_key.items():
        prop=by_stable[key]['currentProperty']
        s.append('s.'+prop+'='+lit(value)+';')
    s+=['}','internal static uint[] ConfigWords(Settings s) { s=s.Clone();NormalizeFixedFeatures(s);var words=new uint[ConfigWordCount];words[0]=0x32434642;words[1]=ConfigVersion;']
    for f in sorted(words,key=lambda f:f['nativeEncoding']['offset']):
        expr='s.QuickGrenade' if f['currentProperty']=='GrenadeReturn' else 's.'+f['currentProperty']
        value='('+expr+'?1u:0u)' if f['type']=='bool' else 'unchecked((uint)'+expr+')'
        s.append('words['+str(f['nativeEncoding']['offset']//4)+']='+value+';')
    for f in reserved:s.append('words['+str(f['offset']//4)+']='+str(f['value'])+'u;')
    s+=['return words;}','internal static bool FeatureEnabled(string id,Settings s) { switch(id) {']
    bykey={f['stableKey']:f for f in stored}
    for feature,pred in r['featurePredicates'].items():
        p=bykey[pred['key']]['currentProperty'];expr='s.'+p+('==' if 'eq' in pred else '!=')+lit(pred.get('eq',pred.get('ne')))
        if pred['key'] in fixed_by_key:expr='true' if fixed_by_key[pred['key']]==pred.get('eq') else 'false'
        s.append('case '+q(feature)+':return '+expr+';')
    s+=['case "grenade-return":return s.QuickGrenade;default:throw new InvalidDataException("未知功能："+id);}}','}}']
    (out/'SettingsRegistry.g.cs').write_text('\n'.join(s)+'\n',encoding='utf-8-sig')
    dispatch=['// Generated shared hook dispatch; each group has one patch owner.','using System;using System.IO;namespace BF2Patcher { internal static class CurrentDispatch { internal static bool Enabled(string group,Settings s) { switch(group) {']
    for row in r['sharedDispatchExpressions']:
        dispatch.append('case '+q(row['group'])+':return '+row['currentCv90Expression']+';')
    dispatch+=['case "custom-kit":return s.CustomKitEnabled;','default:throw new InvalidDataException("未登记的共享写入组："+group);}}}}']
    (out/'CurrentDispatch.g.cs').write_text('\n'.join(dispatch)+'\n',encoding='utf-8-sig')
    prerequisites=r.get('prerequisiteMechanisms',[])
    mechanisms=['new KeyValuePair<string,string>('+q(row['name'])+','+q(row['role'])+')' for row in prerequisites]
    (out/'PrerequisiteInfo.g.cs').write_text('using System.Collections.Generic;\nnamespace BF2Patcher { internal static class PrerequisiteInfo {\n    internal static readonly KeyValuePair<string,string>[] Mechanisms={\n        '+',\n        '.join(mechanisms)+'\n    };\n} }\n',encoding='utf-8-sig')
    # Generated ABI declaration/initial values is separate from the persistent wire protocol.
    native=['// Generated current runtime ABI from the reviewed registry.','struct Config { u32 magic, version, '+', '.join(f['member'] for f in slots)+'; };',
            'static const u32 RuntimeConfigVersion='+str(version)+';']
    values=[0x32434642,version]+[f['value'] for f in slots]
    native+=['extern "C" volatile Config RuntimeConfig = {'+','.join(str(v if v>=0 else v&0xffffffff) for v in values)+'};','typedef char RuntimeConfigSize'+str(size)+'[sizeof(Config)=='+str(size)+'?1:-1];']
    if not host_only:
        (SRC.parent/'native/runtime_config.generated.hpp').write_text('\n'.join(native)+'\n',encoding='utf-8')
    (SRC/'native-config-generated.json').write_text(json.dumps({'ConfigVersion':version,'ConfigBytes':size,'ConfigWords':count,'Defaults':values,'RegistryDigest':digest,'ReservedSlots':reserved,'Offsets':{f['currentProperty']:f['nativeEncoding']['offset'] for f in words}},indent=2)+'\n',encoding='utf-8')
    offsets={f['currentProperty']:f['nativeEncoding']['offset'] for f in words}
    if not host_only:
        (SRC.parent/'drop/runtime_adapter.generated.hpp').write_text('static const unsigned int DropExpectedConfigVersion='+str(version)+'u;\nstatic const unsigned int DropConfigOffset='+str(offsets['RealEquipmentDropEnabled'])+'u;\nstatic const unsigned int DropMotionOffset='+str(offsets['RealEquipmentDropMassMilli'])+'u;\n',encoding='ascii')
    if not host_only:
        crawl=['static const unsigned int CrawlExpectedConfigVersion='+str(version)+'u;',
               'static const unsigned int CrawlLifecycleConfigRelativeWord='+str((offsets['EquipmentLifecycleEnabled']-offsets['CrawlEnabled'])//4)+'u;']
        for prop in ['AimModeSwitch','SlideEnabled','ModernReload','AdsReloadEnabled','McxChamberEnabled']:
            crawl.append('static const int Crawl'+prop+'RelativeWord='+str((offsets[prop]-offsets['CrawlEnabled'])//4)+';')
        (SRC.parent/'crawl/runtime_abi.hpp').write_text('\n'.join(crawl)+'\n',encoding='ascii')
    report={'Status':'PASS','MappedRows':len(fields),'PersistentKeys':len(stored),'ProductFeatures':len(r['featurePredicates']),'ConfigWords':count,'ConfigBytes':size,'ConfigVersion':version,'RegistryDigest':digest,'OldRuntimeTemplatesRequired':False}
    (out/'settings-field-coverage.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');return report

if __name__=='__main__':
    import sys
    print(json.dumps(generate(Path(sys.argv[1]) if len(sys.argv)>1 else SRC.parent/'artifacts/architecture-current/build')))
