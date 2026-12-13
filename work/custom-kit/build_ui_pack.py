"""Build the complete editable UI source tree and derive native launcher bounds."""
from pathlib import Path
import json,zipfile,hashlib,re,sys
H=Path(__file__).resolve().parent;W=H.parent;S=H/'ui-source';OUT=H/'BF2OE.CustomKit.Experimental.zip'
from generate_python_loader import generate
generate(W)
metadata=json.loads((H/'zip-metadata.json').read_text(encoding='utf-8'))
launcher=(S/'BF2OECKXP/ui/layout/launcher.con').read_text(encoding='utf-8')
match=re.search(r'createButtonNode TopLayerHud CKXPOpen (\d+) (\d+) (\d+) (\d+)',launcher);assert match
x,y,w,h=map(int,match.groups());assert 0<=x<x+w<=800 and 0<=y<y+h<=600
registry=json.loads((W/'bf2-native/settings-registry.json').read_text(encoding='utf-8-sig'))
defaults={f['stableKey']:f['default'] for f in registry['fields']}
assert (w,h)==(180,26),'Launcher resizing is not exposed in this editor'
assert (x,y)==(defaults['custom-kit.launcher-x'],defaults['custom-kit.launcher-y']),'Default package/registry launcher geometry drift'
assert re.search(r'createTextNode TopLayerHud CKXPLabel '+str(x)+' '+str(y+3)+r' 180 20\b',launcher),'Launcher label offset drift'
assert f'setButtonNodeMouseArea 0 0 {w} {h}' in launcher
header='// Generated from ui-source/BF2OECKXP/ui/layout/launcher.con; do not edit.\n'
for key,v in zip(['X','Y','Width','Height'],[x,y,w,h]):header+=f'static const int UiLauncher{key}={v};\n'
(W/'native/custom_kit_p349/ui_geometry.h').write_text(header,encoding='utf-8')
panel=(S/'BF2OECKXP/ui/layout/panel.con').read_text(encoding='utf-8')
nodes=re.findall(r'^hudBuilder\.create(?:Picture|Text|Button)Node\s+CKXPPanel\s+(\S+)\s+(-?\d+)\s+(-?\d+)\s+(\d+)\s+(\d+)\s*$',panel,re.M)
assert nodes and len({n[0] for n in nodes})==len(nodes),'Unique owned panel layouts required'
background=next(n for n in nodes if n[0]=='CKXPBackground');assert tuple(map(int,background[1:]))==(100,90,600,430),'Update preview/hitbox geometry when changing panel bounds'
panel_header='// Generated from owned panel.con outer layouts; do not edit.\nstruct UiPanelNode {const char* name;unsigned int x,y;};\nstatic const UiPanelNode UiPanelNodes[]={\n'
panel_header+=''.join('{"'+name+'",'+x+','+y+'},\n' for name,x,y,width,height in nodes)+'};\n'
(W/'native/custom_kit_p349/ui_panel_geometry.h').write_text(panel_header,encoding='utf-8')
files=sorted(p for p in S.rglob('*') if p.is_file());assert files
names={str(p.relative_to(S)).replace('\\','/') for p in files}
for p in files:
    if p.suffix.lower()!='.con':continue
    text=p.read_text(encoding='utf-8')
    for path in re.findall(r'run\s+"?(/Menu/[^\s"\r\n]+)',text):assert path[6:] in names,(p,path)
if '--reuse-existing' in sys.argv:
    with zipfile.ZipFile(OUT) as z:
        assert set(z.namelist())==names,'Existing UI pack member drift'
        for p in files:assert z.read(str(p.relative_to(S)).replace('\\','/'))==p.read_bytes(),'Existing UI pack source drift'
else:
  with zipfile.ZipFile(OUT,'w') as z:
    for p in files:
        name=str(p.relative_to(S)).replace('\\','/');m=metadata.get(name);info=zipfile.ZipInfo(name)
        if m:
            for k,v in m.items():setattr(info,k,tuple(v) if k=='date_time' else bytes.fromhex(v) if k in ['comment','extra'] else v)
        else:info.date_time=(2026,10,11,0,0,0);info.compress_type=zipfile.ZIP_DEFLATED;info.external_attr=0x20
        z.writestr(info,p.read_bytes())
with zipfile.ZipFile(OUT) as z:
    assert z.testzip() is None
    for p in files:assert z.read(str(p.relative_to(S)).replace('\\','/'))==p.read_bytes()
data=OUT.read_bytes();digest=hashlib.sha256(data).hexdigest();fnv=2166136261
for b in data:fnv=((fnv^b)*16777619)&0xffffffff
p=W/'native/custom_kit_p349/pack_identity.h';identity=p.read_text(encoding='utf-8')
identity=re.sub(r'PackBytes=\d+u',f'PackBytes={len(data)}u',identity);identity=re.sub(r'PackFNV=\d+u',f'PackFNV={fnv}u',identity)
assert 'PackIdentity[' in identity,'Preserve the native reachability marker'
p.write_text(identity,encoding='utf-8')
p=W/'bf2-native/Host/Resources/ResourcePlanner.cs';text=p.read_text(encoding='utf-8-sig')
assert 'EmbeddedCustomKit="BF2OE.CustomKit.Experimental.zip"' in text,'Embedded basename must stay separate from installed path'
pattern=r'CustomKitPackSHA256="([0-9a-f]{64})"';m=re.search(pattern,text);assert m,'Current host CustomKit identity constant missing'
updated,n=re.subn(pattern,f'CustomKitPackSHA256="{digest}"',text);assert n==1
read_pattern=r'EmbeddedExternalPack.Read\(EmbeddedCustomKit,CustomKitPackSHA256,\d+\)'
updated,n=re.subn(read_pattern,f'EmbeddedExternalPack.Read(EmbeddedCustomKit,CustomKitPackSHA256,{len(data)})',updated);assert n==1,'Current host embedded CustomKit reader missing'
if updated!=text:p.write_text(updated,encoding='utf-8-sig')
report=dict(status='STRUCTURED_UI_PACK_PASS',sha256=digest,bytes=len(data),fnv=fnv,members=len(files),launcher=[x,y,w,h],stableEntry='BF2OECKXP/ui/init.con',geometrySource='ui-source/BF2OECKXP/ui/layout/launcher.con',reusedExisting='--reuse-existing' in sys.argv,directUserZipEditing=False,gameplay=False)
(H/'ui-pack-receipt.json').write_text(json.dumps(report,indent=2),encoding='utf-8');print(json.dumps(report,indent=2))
