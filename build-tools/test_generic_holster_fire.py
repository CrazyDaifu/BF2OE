"""Check the production FireComp holster gate and read-only bf2 resource evidence."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
from zipfile import ZipFile
import pefile

ROOT=Path(__file__).resolve().parent.parent
NATIVE_SHA='f34587e6975df383ff7e43ab30175f4e365d784ed79302e7fcf8a1fe3b8f1f0c'
BUSY_FIRE_VA=0x5e0555
BUSY_FIRE_BYTES=bytes.fromhex('8b868401000085c0740f3bc7740b8bc88b11ff526c84c075df')

def audit_native(out):
    image=ROOT/'work/artifacts/bf2-native-v440/baseline.exe'
    raw=image.read_bytes();identity=hashlib.sha256(raw).hexdigest()
    assert identity==NATIVE_SHA,'Native FireComp evidence needs its exact source image'
    pe=pefile.PE(data=raw)
    assert pe.FILE_HEADER.Machine==0x14c and pe.OPTIONAL_HEADER.Magic==0x10b
    rva=BUSY_FIRE_VA-pe.OPTIONAL_HEADER.ImageBase;offset=pe.get_offset_from_rva(rva)
    assert raw[offset:offset+len(BUSY_FIRE_BYTES)]==BUSY_FIRE_BYTES,'Native fire busy call contract changed'
    result=dict(path=str(image),sha256=identity,machine='PE32/i386',va=BUSY_FIRE_VA,
                rva=rva,fileOffset=offset,bytes=BUSY_FIRE_BYTES.hex(),
                contract='GenericFireArm takes weapon+0x184 as ECX and calls FireComp vtable+0x6c')
    (out/'NATIVE_FIRE_BUSY_WINDOW.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')

def audit_resources(game,out):
    # Read the user's exact archive entries. No extraction/mutation in the game.
    archive_paths=[game/'Objects_server.zip',game/'Objects_client.zip']
    archives=[ZipFile(path) for path in archive_paths]
    try:
        indexes=[{item.filename.replace('\\','/').casefold():item for item in z.infolist()} for z in archives]
        def server(path):
            info=indexes[0][path.casefold()];body=archives[0].read(info)
            return info,body.decode('utf-8',errors='strict').replace('\r','')
        weapons=[]
        for name in ('c4_explosives','tkr_firstaid'):
            prefix='Weapons/Handheld/'+name+'/'
            con_info,con=server(prefix+name+'.con');info,tweak=server(prefix+name+'.tweak')
            assert re.search(r'^ObjectTemplate\.create GenericFireArm '+name+r'\s*$',con,re.M)
            assert re.search(r'^ObjectTemplate\.createComponent ExplosivesFireComp\s*$',tweak,re.M)
            assert re.search(r'^ObjectTemplate\.createComponent DefaultAnimationComp\s*$',tweak,re.M)
            animation=re.search(r'^ObjectTemplate\.animationSystem1P\s+(\S+)',tweak,re.M).group(1)
            assert animation.casefold()=='objects/weapons/handheld/c4_explosives/animationsystem1p.inc'
            weapons.append(dict(template=name,con=con_info.filename,tweak=info.filename,
                tweakSHA256=hashlib.sha256(archives[0].read(info)).hexdigest(),fire='ExplosivesFireComp',
                animation='DefaultAnimationComp',animationSystem1P=animation))
        info,inc=server('Weapons/Handheld/c4_explosives/AnimationSystem1p.inc')
        refs=re.findall(r'^animationSystem\.createAnimation\s+(\S+)',inc,re.M)
        assert len(refs)==7,'Review changed C4 animation inventory'
        assert not re.search(r'^animationSystem\.create(?:Animation|Bundle|Trigger)\s+.*(?:holster|hide|putaway)',inc,re.M|re.I)
        resources=[]
        for ref in refs:
            key=ref.replace('\\','/').casefold().removeprefix('objects/')
            found=[]
            for path,index in zip(archive_paths,indexes):
                member=index.get(key)
                if member:found.append(dict(archive=str(path),entry=member.filename,bytes=member.file_size,crc32=f'{member.CRC:08x}'))
            assert found,'Missing actual C4 1P animation: '+ref
            resources.append(dict(reference=ref,found=found))
        report=dict(gameRoot=str(game),scope='read-only archive inspection; no gameplay acceptance',weapons=weapons,
            sharedAnimationSystem=dict(entry=info.filename,sha256=hashlib.sha256(archives[0].read(info)).hexdigest(),
                authoredHolster=False,animations=resources),
            conclusion='Both items use the existing C4 presentation; their ExplosivesFireComp was excluded by the old three-type holster gate. No new animation is needed for generic holster.')
        (out/'RESOURCE_AUDIT.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    finally:
        for z in archives:z.close()

def compile_fixture(out):
    from build import capture_vc_environment
    vswhere=Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
    installation=subprocess.check_output([str(vswhere),'-latest','-products','*','-requires',
        'Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-utf8','-property','installationPath'],text=True,encoding='utf-8').strip()
    env=capture_vc_environment(Path(installation)/'VC/Auxiliary/Build/vcvarsall.bat')
    compiler=shutil.which('cl.exe',path=next(v for k,v in env.items() if k.upper()=='PATH'))
    assert compiler,'MSVC x86 compiler unavailable'
    exe=out/'generic_holster_fire_idle_test.exe'
    source=ROOT/'work/native/action_core/tests/generic_holster_fire_idle_test.cpp'
    commands=[('compile',[compiler,'/nologo','/std:c++17','/MT','/O2','/W4','/WX','/EHsc',
        '/Fe:'+str(exe),'/Fo:'+str(out/'generic_holster_fire_idle_test.obj'),str(source)]),('fixture',[str(exe)])]
    for label,command in commands:
        result=subprocess.run(command,cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        (out/(label+'.log')).write_text(result.stdout,encoding='utf-8')
        print(result.stdout.strip())
        if result.returncode:raise subprocess.CalledProcessError(result.returncode,command)

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--game-root',type=Path,help='Optional read-only resource evidence; no game path is required for the fixture')
    args=parser.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    audit_native(out)
    if args.game_root:audit_resources(args.game_root,out)
    compile_fixture(out)
    (out/'RESULT.json').write_text(json.dumps(dict(status='PASS',nativeWindow='exact F345 source bytes',
        resources='C4/firstaid actual archive entries; seven shared 1P BAFs exist' if args.game_root else 'not requested; no game resource dependency',
        fixture='14 production FireComp holster cases',scope='source/static/owned fixture only; no BF2 execution or deployment'),indent=2)+'\n',encoding='utf-8')
    print('HOLSTER_FIRE_GATE_CHECKS_PASSED')

if __name__=='__main__':main()
