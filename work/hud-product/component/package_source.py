"""Package the HUD component and its shared headers. No build or execution."""
from pathlib import Path
import argparse
import hashlib
import json
import zipfile

ROOT=Path(__file__).resolve().parent
PROJECT=ROOT.parents[2]
WORK=PROJECT/'work'

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=PROJECT/'temp/hud-component-source')
    args=parser.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    excluded={'build','__pycache__','SOURCE_FILES_SHA256.json'}
    files=[p for p in sorted(ROOT.rglob('*')) if p.is_file()
        and not any(part in excluded for part in p.relative_to(ROOT).parts)
        and p.suffix.lower() not in {'.obj','.pdb','.lib','.exp','.dll','.exe','.rej'}]
    files.extend((WORK/'native/widescreen_hud/layout_policy.hpp', WORK/'native/action_core/RendererContract.hpp'))
    manifest={'scope':'Current HUD component source; no game, build or visual acceptance','files':[]}
    archive=out/'BF2OE_HUD_Component_Source.zip'
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
        for p in files:
            name='work/'+p.relative_to(WORK).as_posix();body=p.read_bytes()
            manifest['files'].append(dict(path=name,bytes=len(body),sha256=hashlib.sha256(body).hexdigest()))
            z.writestr(name,body)
        z.writestr('SOURCE_FILES_SHA256.json',json.dumps(manifest,indent=2)+'\n')
        z.writestr('README.txt','Preserve the work/ directory structure. Component: work/hud-product/component.\n'
            'Shared coordinate policy: work/native/widescreen_hud/layout_policy.hpp.\n'
            'Shared renderer checks: work/native/action_core/RendererContract.hpp.\n'
            'BUILD_LIVE.cmd compiles the component; it does not start BF2 or a loader.\n')
    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None:raise RuntimeError('HUD source ZIP CRC failed')
    (out/'SOURCE_FILES_SHA256.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(str(archive)+'; '+str(len(files))+' source/dependency files; no build or execution')

if __name__=='__main__':main()
