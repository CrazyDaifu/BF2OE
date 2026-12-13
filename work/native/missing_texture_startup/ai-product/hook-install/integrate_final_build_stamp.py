#!/usr/bin/env python3
"""Last native producer step: stamp final main image AND refresh its catalog.

Place next to stamp_final_build.py. Called by build_current_native.py after the
mandatory native-error-wrapper/integrate.py step. Does not execute product code.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import os
import sys
from stamp_final_build import stamp

def sha(blob):return hashlib.sha256(blob).hexdigest()
def load(path):return json.loads(path.read_text(encoding='utf-8-sig'))
def json_bytes(obj):return (json.dumps(obj,ensure_ascii=False,indent=2)+'\n').encode('utf-8')
def edits(before,after):
    result=[];i=0
    while i<len(before):
        if before[i]==after[i]:i+=1;continue
        at=i
        while i<len(before) and before[i]!=after[i]:i+=1
        result.append({'Offset':at,'Before':base64.b64encode(before[at:i]).decode(),
                       'After':base64.b64encode(after[at:i]).decode()})
    return result

def integrate(work):
    source=work/'bf2-native';artifacts=work/'artifacts/bf2-native-v440'
    sys.path.insert(0,str(source))
    from catalog_codec import read_catalog,encode_catalog
    image_path=artifacts/'runtime-template.exe';image=image_path.read_bytes();prior=sha(image)
    catalog_path=artifacts/'features.json.gz';catalog=read_catalog(catalog_path)
    metadata_path=artifacts/'runtime.json';metadata=load(metadata_path)
    if prior!=catalog['TemplateSHA256'] or prior!=metadata['template_sha256']:
        raise ValueError('final template/catalog/producer metadata are not coherent before stamping')
    baseline=(artifacts/'baseline.exe').read_bytes()
    if sha(baseline)!=catalog['BaselineSHA256'] or len(baseline)!=catalog['BaselineLength']:
        raise ValueError('baseline producer input does not match catalog (never silently substitute it)')
    if len(image)<len(baseline):raise ValueError('truncated final image')
    temporary=artifacts/'runtime-template.ail2-stamped.tmp'
    report=stamp(work/'inputs/stock-bf2-150.gz',image_path,temporary)
    expected_export=int(report['record_rva'],16)+int(report['image_base'],16)
    if metadata.get('exports',{}).get('BF2OEAiHookFinalBuild')!=expected_export:
        temporary.unlink(missing_ok=True)
        raise ValueError('copied metadata record does not match BF2OEAiHookFinalBuild producer export')
    sealed=temporary.read_bytes();final=sha(sealed)
    catalog['Edits']=edits(baseline,sealed)
    catalog['Append']=base64.b64encode(sealed[len(baseline):]).decode()
    catalog['TemplateSHA256']=final
    metadata['template_sha256']=final
    metadata['aiHookFinalBuild']={k:v for k,v in report.items() if k!='output'}
    metadata['aiHookFinalBuild']['checksumPolicy']='mutable; excluded from runtime identity'
    # Keep downstream producer receipts honest after this last data-only stamp.
    writes={catalog_path:encode_catalog(catalog),metadata_path:None}
    if metadata.get('nativeErrorWrapper',{}).get('TemplateSHA256')==prior:
        metadata['nativeErrorWrapper']['TemplateSHA256']=final
    if metadata.get('nativeErrorWrapper',{}).get('PreHudTemplateSHA256')==prior:
        metadata['nativeErrorWrapper']['PreHudTemplateSHA256']=final
    writes[metadata_path]=json_bytes(metadata)
    project_path=source/'project.json'
    if project_path.is_file():
        project=load(project_path)
        if project.get('NativeSHA256')!=prior:raise ValueError('project native identity was stale before stamp')
        project['NativeSHA256']=final;writes[project_path]=json_bytes(project)
    for path in (source/'native-error-wrapper.json',work/'native-error-wrapper/artifacts/integration.json'):
        if path.is_file():
            info=load(path)
            if info.get('TemplateSHA256')==prior:
                info['TemplateSHA256']=final
            if info.get('PreHudTemplateSHA256')==prior:
                info['PreHudTemplateSHA256']=final
            writes[path]=json_bytes(info)
    hud_info_path=source/'hud-product-component.json'
    if hud_info_path.is_file():
        hud_info=load(hud_info_path)
        if hud_info.get('nativeTemplateSHA256')!=prior:
            raise ValueError('HUD component full-template identity was stale before final AI stamp')
        hud_info['nativeTemplateSHA256']=final
        writes[hud_info_path]=json_bytes(hud_info)
    # Stage all metadata before replacing destinations. A failed build cannot be
    # packaged: final readback below checks the image/catalog/meta triple.
    pending=[]
    for path,blob in writes.items():
        temp=path.with_name(path.name+'.ail2-stamped.tmp')
        temp.write_bytes(blob);pending.append((temp,path))
    os.replace(temporary,image_path)
    for temp,path in pending:os.replace(temp,path)
    if sha(image_path.read_bytes())!=read_catalog(catalog_path)['TemplateSHA256'] or \
       sha(image_path.read_bytes())!=load(metadata_path)['template_sha256']:
        raise AssertionError('final image/catalog/meta readback mismatch')
    report['output']=str(image_path)
    (artifacts/'ai-hook-final-build.json').write_bytes(json_bytes(report))
    return report

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--work',required=True,type=Path)
    print(json.dumps(integrate(parser.parse_args().work.resolve()),indent=2))
