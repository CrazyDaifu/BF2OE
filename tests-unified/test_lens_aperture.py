"""Windows x86 isolated GPU test. Optional --dxvk points at a plain DXVK d3d9 library."""
from pathlib import Path
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'lens-mvp/source'
sys.path.insert(0,str(ROOT/'tests-495'))
from test_default_side_crosshair import vc_environment


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--dxvk',type=Path)
    parser.add_argument('--captures',type=Path,help='Optional historical NativeLensResolve archive')
    parser.add_argument('--mod',type=Path,help='Optional BF2 mod with model regression assets')
    parser.add_argument('--aatw',type=Path,help='Optional AATW weapons_objects.zip for --mod tests')
    parser.add_argument('--feedback',type=Path,help='Optional 20261221 F7 reference directory')
    args=parser.parse_args()
    if args.aatw and not args.mod:
        parser.error('--aatw requires --mod')
    temp=ROOT.parents[3]/'temp' if ROOT.parent.name=='BF2OE-5.2.0' else ROOT/'temp'
    temp.mkdir(exist_ok=True)
    env,cl=vc_environment()
    sdk=Path(os.environ['ProgramFiles(x86)'])/'Windows Kits/10/bin'
    fxc=sorted(sdk.glob('*/x86/fxc.exe'))[-1]
    with tempfile.TemporaryDirectory(dir=temp,prefix='aperture-') as td:
        d=Path(td)
        env.update(TMP=td,TEMP=td,DXVK_LOG_PATH=td,DXVK_STATE_CACHE_PATH=td)
        # Both translation units must use the same freshly generated kernels.
        # A quoted include inside component.cpp otherwise prefers stale local
        # output over /I, even if the standalone GPU tests use fresh headers.
        source=d/'lens-mvp/source'
        tests=d/'tests-unified'
        shutil.copytree(SRC,source)
        tests.mkdir()
        for name in ('lens_aperture.cpp','lens_model_binding.cpp','model_optic_fixture.hpp','model_tube_fixture.hpp'):
            shutil.copy2(Path(__file__).with_name(name),tests)
        for name in ['open','scan','validate','bounds','origin']:
            stem='aperture_'+name+'_shader'
            subprocess.run([fxc,'/nologo','/T','ps_3_0','/E','main','/O3','/Fh',source/(stem+'.hpp'),
                            '/Vn','Aperture'+name+'PS',source/(stem+'.hlsl')],check=True,cwd=d,env=env)
        if args.mod:
            marker=d/'marker.hlsl'
            marker.write_text('sampler2D SampleDiffuseMap:register(s3); float4 main(float2 p:VPOS):COLOR0 {return tex2Dlod(SampleDiffuseMap,float4(p*.001,0,0));}')
            subprocess.run([fxc,'/nologo','/T','ps_3_0','/E','main','/O3','/Fh',source/'test_marker.hpp',
                            '/Vn','TestMarkerPS',marker],check=True,cwd=d,env=env)
        extra=[tests/'lens_model_binding.cpp'] if args.mod else []
        subprocess.run([cl,'/nologo','/LD','/MT','/O2','/EHsc','/std:c++17','/utf-8','/I'+td,
                        *(['/DTEST_MODEL_BINDING'] if args.mod else []),'/I'+str(source),tests/'lens_aperture.cpp',
                        *extra,'/Fe:aperture.dll','/link','/EXPORT:Run=_Run@16','user32.lib','windowscodecs.lib','ole32.lib'],cwd=d,env=env,check=True)
        if args.mod:
            from model_optic_assets import prepare as prepare_models
            prepare_models(args.mod,d)
            if args.feedback:
                from model_optic_assets import prepare_feedback
                prepare_feedback(args.feedback,args.mod,d)
            if args.aatw:
                from model_optic_assets import prepare_aatw
                prepare_aatw(args.aatw,d)
            from model_optic_assets import write_opaque
            write_opaque(args.mod,d)
        if args.captures:
            from aperture_replay import prepare
            prepare(args.captures,d)
        for backend in [None]+([args.dxvk] if args.dxvk else []):
            if backend:
                shutil.copy2(backend,d/'backend.dll')
            report=d/'report.txt'
            report.unlink(missing_ok=True)
            proc=subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe',str(d/'aperture.dll')+',Run'],
                                cwd=d,env=env,timeout=60)
            body=report.read_text() if report.exists() else ''
            if proc.returncode or not body.endswith('PASS\n'):
                raise RuntimeError(str(backend or 'system')+' '+str(proc.returncode)+'\n'+body[-600:])
            print(backend or 'system',body.count('case='),'cases PASS')
            print(*[x for x in body.splitlines() if x.startswith(('900p ','replay ','assets ','binding ','opaque ','prewarm','solid ','surface ','feedback '))],sep='\n')


if __name__=='__main__':
    main()
