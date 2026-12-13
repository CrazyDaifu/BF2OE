#!/usr/bin/env python3
import base64
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import struct
import tempfile
from test_stamp_final_build import STOCK, ROOT, synthetic_final
from stamp_final_build import PE
from integrate_final_build_stamp import edits, integrate

def sha(b):return hashlib.sha256(b).hexdigest()
def save(p,o):p.parent.mkdir(parents=True,exist_ok=True);p.write_text(json.dumps(o))
def main():
    stock=gzip.decompress(STOCK.read_bytes());baseline=bytearray(stock)
    struct.pack_into('<I',baseline,PE(stock).opt+64,0x640c20)
    image,raw,rva=synthetic_final(stock);prior=sha(image)
    with tempfile.TemporaryDirectory(prefix='bf2oe-producer-test-') as directory:
        work=Path(directory);source=work/'bf2-native';artifacts=work/'artifacts/bf2-native-v440'
        source.mkdir();artifacts.mkdir(parents=True);(work/'inputs').mkdir()
        shutil.copy2(STOCK,work/'inputs/stock-bf2-150.gz')
        shutil.copy2(ROOT/'ai-integration-branch/work/bf2-native/catalog_codec.py',source/'catalog_codec.py')
        (artifacts/'baseline.exe').write_bytes(baseline);(artifacts/'runtime-template.exe').write_bytes(image)
        catalog={'TemplateSHA256':prior,'BaselineSHA256':sha(baseline),'BaselineLength':len(baseline),
                 'Append':base64.b64encode(image[len(baseline):]).decode(),'Edits':edits(baseline,image)}
        (artifacts/'features.json.gz').write_bytes(gzip.compress(json.dumps(catalog).encode()))
        save(artifacts/'runtime.json',{'template_sha256':prior,'exports':{'BF2OEAiHookFinalBuild':0x400000+rva},'nativeErrorWrapper':{'TemplateSHA256':prior}})
        save(source/'project.json',{'NativeSHA256':prior})
        save(source/'native-error-wrapper.json',{'TemplateSHA256':prior})
        save(work/'native-error-wrapper/artifacts/integration.json',{'TemplateSHA256':prior})
        report=integrate(work);result=(artifacts/'runtime-template.exe').read_bytes()
        from catalog_codec import read_catalog
        final=read_catalog(artifacts/'features.json.gz')
        assert sha(result)==final['TemplateSHA256']==report['final_stamped_sha256']
        reconstructed=bytearray(baseline+base64.b64decode(final['Append']))
        for edit in final['Edits']:
            before,after=base64.b64decode(edit['Before']),base64.b64decode(edit['After']);at=edit['Offset']
            assert reconstructed[at:at+len(before)]==before;reconstructed[at:at+len(after)]=after
        assert reconstructed==result
        assert integrate(work)['final_stamped_sha256']==sha(result)
        meta=json.loads((artifacts/'runtime.json').read_text());meta['template_sha256']='0'*64
        save(artifacts/'runtime.json',meta)
        try:integrate(work)
        except ValueError:pass
        else:raise AssertionError('stale producer identity accepted')
        assert (artifacts/'runtime-template.exe').read_bytes()==result
    print('PASS final producer/catalog roundtrip, idempotent restamp, stale-input rejection; no PE executed')
if __name__=='__main__':main()
