"""Build-time ownership and shared-hook boundary checks; not gameplay compatibility proof."""
import json,base64,re
from pathlib import Path

def validate(catalog,contracts):
 if contracts.get('Schema')!=1 or catalog['ConfigVersion']!=contracts['ConfigVersion']:raise ValueError('Feature contract/schema mismatch')
 ids=[m['Id'] for m in catalog['Modules']]
 if len(ids)!=len(set(ids)) or set(ids)!=set(contracts['FeatureIds']):raise ValueError('Unregistered or duplicate feature')
 settings_only=contracts.get('NativeSettingsOnlyFeatures',[])
 if len(settings_only)!=len(set(settings_only)) or set(settings_only)&(set(ids)|{'core'}):raise ValueError('Invalid setting-only feature')
 valid=set(ids)|set(settings_only)|{'core'};groups=contracts['Groups']
 for key,value in groups.items():
  owners=value.get('Owners',[])
  if not owners or len(owners)!=len(set(owners)) or not set(owners)<=valid:raise ValueError('Invalid hook owner: '+key)
  if len(owners)>1 and not value.get('SharedReason'):raise ValueError('Undeclared shared hook: '+key)
 spans=[];names=set()
 for field in contracts['Fields']:
  owners=field['Owners'];off=field['Offset'];size=field['Bytes']
  if field['Name'] in names or type(off)is not int or type(size)is not int or off<0 or size!=4 or off%4 or off+size>contracts['ConfigBytes'] or not owners or not set(owners)<=valid:raise ValueError('Invalid parameter ownership')
  names.add(field['Name'])
  if len(owners)>1 and not field.get('SharedReason'):raise ValueError('Undeclared shared parameter')
  for old,end in spans:
   if max(old,off)<min(end,off+size):raise ValueError('Parameter offset collision')
  spans.append((off,off+size))
 if len(spans)*4!=contracts['ConfigBytes']:raise ValueError('Config ABI fields not fully covered')
 sites=catalog['OwnedSites']
 for i,site in enumerate(sites):
  if site['Group'] not in groups or site['Offset']<0 or site['Length']<=0 or site['Offset']+site['Length']>catalog['BaselineLength']:raise ValueError('Unregistered write site')
  for other in sites[i+1:]:
   if max(site['Offset'],other['Offset'])<min(site['Offset']+site['Length'],other['Offset']+other['Length']):raise ValueError('Overlapping write sites must become one explicitly shared hook')
 for site in contracts.get('AppendToggleSites',[]):
  if site['Group'] not in groups or site['Offset']<catalog['BaselineLength'] or site['Length']<=0 or site['Offset']+site['Length']>catalog['BaselineLength']+len(base64.b64decode(catalog['Append'])):raise ValueError('Invalid appended gate ownership')
 for patch in catalog['Conditional']:
  group=patch['Group'];off=patch['Offset'];length=len(bytes.fromhex(patch['Before']))
  if group not in groups or length<=0 or len(bytes.fromhex(patch['After']))!=length:raise ValueError('Unregistered conditional write')
  covered=any(s['Group']==group and s['Offset']<=off and off+length<=s['Offset']+s['Length'] for s in sites)
  appended=any(s['Group']==group and s['Offset']==off and s['Length']==length for s in contracts.get('AppendToggleSites',[]))
  aliased=any(a['Group']==group and a['Offset']==off and a['Length']==length and a.get('Reason') and any(s['Group']==a['OwnedGroup'] and s['Offset']==off and s['Length']==length for s in sites) for a in contracts.get('ConditionalSiteAliases',[]))
  if not (covered or appended or aliased):raise ValueError('Conditional write escapes its owned site: '+group)
 for feature,deps in contracts['Dependencies'].items():
  if feature not in valid or not set(deps)<=valid:raise ValueError('Unknown dependency')
 return {'Status':'PASS_FEATURE_CONTRACTS','Features':len(ids),'ConfigFields':len(spans),'OwnedSites':len(sites),'ConditionalSites':len(catalog['Conditional']),'Scope':'declared ownership, config offset isolation and shared hook boundaries; no deep behavior combinations'}

def verify(catalog,path,output):
 contracts=json.loads(path.read_text(encoding='utf-8'));result=validate(catalog,contracts)
 dispatch=(output.parent/'CurrentDispatch.g.cs').read_text(encoding='utf-8-sig');cases=set(re.findall(r'case \"([^\"]+)\"',dispatch))
 if not {p['Group'] for p in catalog['Conditional']}<=cases:raise ValueError('Declared group has no explicit runtime dispatcher')
 registry=json.loads((path.parent/'settings-registry.json').read_text(encoding='utf-8-sig'));offsets={f['nativeEncoding']['offset'] for f in registry['fields'] if f['nativeEncoding'].get('offset') is not None}
 if not offsets<={f['Offset'] for f in contracts['Fields']}:raise ValueError('Code uses an undeclared config offset')
 nativeFeatures={f['featureId'] for f in registry['fields'] if f['nativeEncoding'].get('offset') is not None}
 if nativeFeatures&set(contracts.get('HostOnlyFeatures',{})):raise ValueError('Native config feature still declared host-only')
 output.write_text(json.dumps(result,indent=2),encoding='utf-8');return result
