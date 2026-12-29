"""Windows x86 isolated GPU test. Optional --dxvk points at a plain DXVK d3d9 library."""
from pathlib import Path
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT=Path(__file__).resolve().parents[1]
SRC=ROOT/'lens-mvp/source'
sys.path.insert(0,str(ROOT/'tests-495'))
from test_default_side_crosshair import vc_environment
sys.path.insert(0,str(ROOT/'build-tools'))
from release_metadata import RAW_SHADERS


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--dxvk',type=Path)
    parser.add_argument('--captures',type=Path,help='Optional historical NativeLensResolve archive')
    parser.add_argument('--mod',type=Path,help='Optional BF2 mod with model regression assets')
    parser.add_argument('--conflict',type=Path,help='Conflict mod folder for stacked glass and HUD cases')
    parser.add_argument('--aatw',type=Path,help='Optional AATW weapons_objects.zip for --mod tests')
    parser.add_argument('--feedback',type=Path,help='Optional 20261221 F7 reference directory')
    parser.add_argument('--panes',type=Path,help='AP weapons_client.zip for R179 pane tests with --mod')
    parser.add_argument('--windows',type=Path,help='Iron_will Objects directory for the seven R180 LODs with --mod')
    args=parser.parse_args()
    if args.conflict and not args.mod:
        parser.error('--conflict requires --mod')
    if args.windows and not args.mod:
        parser.error('--windows requires --mod')
    if args.panes and not args.mod:
        parser.error('--panes requires --mod')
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
        contract=Path('work/native/action_core/RendererContract.hpp')
        (d/contract).parent.mkdir(parents=True,exist_ok=True)
        shutil.copy2(ROOT/contract,d/contract)
        tests.mkdir()
        for name in ('lens_connected_fixture.hpp','lens_aperture.cpp','lens_gpu_glass.cpp','lens_model_binding.cpp','model_optic_fixture.hpp','model_tube_fixture.hpp',
                     'thermal_native_capture.cpp'):
            shutil.copy2(Path(__file__).with_name(name),tests)
        recipe=(ROOT/'build-tools/build.py').read_text(encoding='utf-8')
        for name,header,symbol in re.findall(r"\('([^']+\.hlsl)', '([^']+\.hpp)', '([^']+)'\)",recipe):
            # Model tests include the component and need the entire graph,
            # including the headers absent from a clean source checkout.
            variants=[(header,symbol,[])]
            if symbol in RAW_SHADERS:
                variants.append((header.replace('.hpp','_raw.hpp'),symbol+'Raw',['/D','BF2OE_UNSCALED=1']))
            for output,program,defines in variants:
                subprocess.run([fxc,'/nologo','/T','ps_3_0','/E','main','/O3',*defines,'/Fh',source/output,
                                '/Vn',program,source/name],check=True,cwd=d,env=env)
        heat=d/'thermal_fixture.hlsl'
        heat.write_text("""
float4 Offset : register(c0);
struct Vertex {float4 position:POSITION; float2 uv:TEXCOORD0;};
Vertex vs(float3 p:POSITION,float2 uv:TEXCOORD0) {
    Vertex v; v.position=float4(p.xy,p.z+Offset.x,1); v.uv=uv; return v;
}
float4 ps(float2 uv:TEXCOORD0):COLOR0 {return float4(.3,.5,.7,step(.5,uv.x));}
struct DepthColor {float4 color:COLOR0; float depth:DEPTH;};
DepthColor depthPS(float2 uv:TEXCOORD0) {
    DepthColor value; value.color=ps(uv); value.depth=.5; return value;
}
""",encoding='ascii')
        for profile,entry,output,program in (
            ('vs_2_0','vs','test_heat_vs.hpp','TestHeatVS'),
            ('ps_2_0','ps','test_heat_ps2.hpp','TestHeatPS2'),
            ('ps_2_a','ps','test_heat_ps2x.hpp','TestHeatPS2x'),
            ('ps_3_0','depthPS','test_heat_depth.hpp','TestHeatDepth'),
        ):
            subprocess.run([fxc,'/nologo','/T',profile,'/E',entry,'/O3','/Fh',source/output,
                            '/Vn',program,heat],check=True,cwd=d,env=env)
        if args.mod:
            marker=d/'marker.hlsl'
            marker.write_text('sampler2D SampleDiffuseMap:register(s3); float4 main(float2 p:VPOS):COLOR0 {return tex2Dlod(SampleDiffuseMap,float4(p*.001,0,0));}')
            subprocess.run([fxc,'/nologo','/T','ps_3_0','/E','main','/O3','/Fh',source/'test_marker.hpp',
                            '/Vn','TestMarkerPS',marker],check=True,cwd=d,env=env)
        extra=[tests/'lens_model_binding.cpp'] if args.mod else []
        subprocess.run([cl,'/nologo','/LD','/MT','/O2','/EHsc','/std:c++17','/utf-8','/I'+td,
                        *(['/DTEST_MODEL_BINDING'] if args.mod else []),'/I'+str(source),tests/'lens_aperture.cpp',
                        '/DBF2OE_EDGE_SUITE',tests/'lens_gpu_glass.cpp',tests/'thermal_native_capture.cpp',
                        *extra,'/Fe:aperture.dll','/link','/EXPORT:Run=_Run@16','user32.lib','windowscodecs.lib','ole32.lib'],cwd=d,env=env,check=True)
        if args.mod:
            from model_optic_assets import prepare as prepare_models
            prepare_models(args.mod,d)
            if args.panes:
                from model_optic_assets import prepare_panes
                prepare_panes(args.panes,d)
            if args.windows:
                from model_optic_assets import prepare_windows
                prepare_windows(args.windows,d)
            if args.feedback:
                from model_optic_assets import prepare_feedback
                prepare_feedback(args.feedback,args.mod,d)
            if args.conflict:
                from model_optic_assets import prepare_conflict
                prepare_conflict(args.conflict,d)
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
            for side in ('left','right'):
                (d/('selected-'+side+'.png')).unlink(missing_ok=True)
            report=d/'report.txt'
            report.unlink(missing_ok=True)
            proc=subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe',str(d/'aperture.dll')+',Run'],
                                cwd=d,env=env,timeout=60)
            body=report.read_text() if report.exists() else ''
            if proc.returncode or not body.endswith('PASS\n'):
                raise RuntimeError(str(backend or 'system')+' '+str(proc.returncode)+'\n'+body[-600:])
            if args.mod:
                for side in ('left','right'):
                    raw=(d/('selected-'+side+'.png')).read_bytes()
                    assert raw[:8]==b'\x89PNG\r\n\x1a\n' and int.from_bytes(raw[16:20],'big')==320 and int.from_bytes(raw[20:24],'big')==240
            print(backend or 'system',body.count('case='),'cases PASS')
            print(*[x for x in body.splitlines() if x.startswith(('connected ','900p ','replay ','assets ','binding ','opaque ','prewarm','solid ','surface ','feedback ','native heat ','wide '))],sep='\n')


if __name__=='__main__':
    main()
