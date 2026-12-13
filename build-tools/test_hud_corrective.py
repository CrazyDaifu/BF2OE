"""Compile/run HUD coordinate and owned FakeCOM regressions; never run BF2 or a loader."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parent.parent

def fixture_powershell_script(arguments):
    invocation='& '+' '.join("'"+str(arg).replace("'","''")+"'" for arg in arguments)
    return ("$ErrorActionPreference='Stop'; try { "+invocation+
        "; if ($null -eq $LASTEXITCODE) { throw 'Fixture did not produce an exit code' }; "
        "exit $LASTEXITCODE } catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--case',action='append',help='Run only the named fixture; may be repeated')
    args=parser.parse_args()
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ)
    compiler=shutil.which('cl.exe')
    if not compiler or not any(key.upper()=='INCLUDE' for key in env):
        from build import capture_vc_environment
        vswhere=Path(os.environ.get('ProgramFiles(x86)','C:/Program Files (x86)'))/'Microsoft Visual Studio/Installer/vswhere.exe'
        installation=subprocess.check_output([str(vswhere),'-latest','-products','*','-requires',
            'Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-utf8','-property','installationPath'],text=True,encoding='utf-8').strip()
        if not installation:raise RuntimeError('MSVC x86 installation not found')
        env=capture_vc_environment(Path(installation)/'VC/Auxiliary/Build/vcvarsall.bat')
        compiler=shutil.which('cl.exe',path=next(v for k,v in env.items() if k.upper()=='PATH'))
    if not compiler:raise RuntimeError('cl.exe not found in the selected tool environment')
    component=ROOT/'work/hud-product/component'
    results=[]
    def run(label,command):
        result=subprocess.run([str(item) for item in command],cwd=out,env=env,
            stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        (out/(label+'.log')).write_text(result.stdout,encoding='utf-8')
        results.append(dict(label=label,exitCode=result.returncode))
        (out/'RESULT.json').write_text(json.dumps(dict(status='RUNNING' if result.returncode==0 else 'FAILED',
            scope='MSVC x86 source/owned FakeCOM only; no BF2, loader or visual acceptance',checks=results),indent=2)+'\n',encoding='utf-8')
        print(label+': '+str(result.returncode),flush=True)
        if result.returncode:
            print(result.stdout,flush=True)
            raise subprocess.CalledProcessError(result.returncode,command)
    cases=[('native_layout',ROOT/'work/native/widescreen_hud/test_layout_policy.cpp')]
    cases += [(stem,component/('tests/'+stem+'.cpp')) for stem in (
        'finite_float_test','hud_observation_facts_test','hud_scope_only_test','hud_scope_dispatch_test','parent_rect_read_test','root_draw_receipt_test','root_paint_stack_test','generic_canvas_test','canvas_mapping_test','canvas_source_reuse_test','canvas_scope_reuse_test','layout_plan_test','vs11_position_rewrite_test','gui_quad_test','group_edge_anchor_test',
        'group_edge_runtime_test','first_block_diagnostic_test','right_owner_diagnostic_test','deployment_draw_diagnostic_test','deployment_origin_diagnostic_test','deployment_cursor_phase_test','text_edge_group_test','text_edge_diagnostic_test','text_edge_color_effect_test','wide_picture_diagnostic_test','wide_picture_failure_test','wide_picture_color_effect_test','wide_picture_fade_diagnostic_test','wide_picture_fade_integration_test','partial_alpha_integration_test','wide_guard_runtime_test','wide_map_group_guard_test','tree_side_cluster_test','tree_layout_scratch_test','hud_domain_runtime_test','weapon_gui_role_test',
        'side_picture_cluster_test','side_picture_cluster_native_test','outboard_runtime_diagnostic_test','map_context_diag_test','wide_map_receipt_test','wide_map_subtree_test',
        'communication_list_policy_test','hud_lens_show_interop_test','loader_modules_test','batch_math_capture_test','map_batch_receipt_test','general_gui_stream_test','picture_draw_source_test','deployment_background_test',
        'corrective_apply_test','position_compat_test','admission_decision_test')]
    if args.case and set(args.case)-{name for name,_ in cases}:
        parser.error('Unknown fixture: '+', '.join(sorted(set(args.case)-{name for name,_ in cases})))
    for name,source in cases:
        if args.case and name not in args.case:continue
        extra_includes=[]
        if name=='deployment_cursor_phase_test':
            production=component/'src/diagnostic_dll.cpp'
            text=production.read_text(encoding='utf-8-sig')
            begin,end='// CURSOR_PHASE_PRODUCER_BEGIN','// CURSOR_PHASE_PRODUCER_END'
            if text.count(begin)!=1 or text.count(end)!=1:
                raise RuntimeError('Production cursor phase extraction boundary changed')
            start=text.index(begin)+len(begin);stop=text.index(end,start)
            (out/'cursor_phase_producer.inc').write_text(text[start:stop],encoding='utf-8')
            extra_includes=['/I'+str(out)]
        if name=='wide_guard_runtime_test':
            production=component/'src/diagnostic_dll.cpp'
            text=production.read_text(encoding='utf-8-sig')
            begin,end='// WIDE_CONTEXT_GATE_BEGIN','// WIDE_CONTEXT_GATE_END'
            if text.count(begin)!=1 or text.count(end)!=1:
                raise RuntimeError('Production wide context extraction boundary changed')
            start=text.index(begin)+len(begin);stop=text.index(end,start)
            body=text[start:stop]
            (out/'wide_context_gate.inc').write_text(body,encoding='utf-8')
            extra_includes=['/I'+str(out)]
        if name in ('hud_scope_dispatch_test','parent_rect_read_test'):
            production=component/'src/diagnostic_dll.cpp'
            text=production.read_text(encoding='utf-8-sig')
            begin,end,stem=('static DWORD Observe(','static void ObserveSplit(','hud_scope_dispatch') if name=='hud_scope_dispatch_test' else (
                'static bool ReadParentRect(','static bool ReadByte(','parent_rect_read')
            if text.count(begin)!=1 or text.count(end)!=1:
                raise RuntimeError('Production '+stem+' extraction boundary changed')
            start=text.index(begin);stop=text.index(end,start)
            body=text[start:stop]
            extracted=out/('hud_scope_dispatch_observe.inc' if name=='hud_scope_dispatch_test' else 'parent_rect_read.inc')
            extracted.write_text(body,encoding='utf-8')
            (out/(stem+'-source.json')).write_text(json.dumps(dict(
                source=str(production),sourceSha256=hashlib.sha256(production.read_bytes()).hexdigest(),
                firstLine=text.count('\n',0,start)+1,lastLine=text.count('\n',0,stop),
                extracted=str(extracted),extractedSha256=hashlib.sha256(body.encode('utf-8')).hexdigest(),
                scope='Exact production function text; owned fixture only'),
                indent=2)+'\n',encoding='utf-8')
            extra_includes=['/I'+str(out)]
        exe=out/(name+'.exe')
        command=[compiler,'/nologo','/std:c++17','/MT','/O2','/W4','/EHsc','/volatile:ms',
            '/I'+str(component/'tests/fake_d3d9'),*extra_includes,
            '/Fe:'+str(exe),'/Fo:'+str(out/(name+'.obj')),source]
        if name=='root_paint_stack_test':
            assembler=shutil.which('ml.exe',path=next(v for k,v in env.items() if k.upper()=='PATH'))
            if not assembler:raise RuntimeError('ml.exe not found in the selected x86 tool environment')
            asm_obj=out/'root_paint_stack_fixture.obj'
            run('assemble-'+name,[assembler,'/nologo','/c','/safeseh','/Fo'+str(asm_obj),component/'tests/root_paint_stack_test.asm'])
            command.insert(5,'/Oy-')
            command.append(asm_obj)
        if name=='hud_scope_dispatch_test':
            # "dispatch" contains "patch", which can trigger Windows legacy
            # installer heuristics without an explicit execution-level manifest.
            command+=['/link','/MANIFEST:EMBED',"/MANIFESTUAC:level='asInvoker' uiAccess='false'"]
            (out/'hud_scope_dispatch-compile-command.json').write_text(
                json.dumps([str(item) for item in command],indent=2)+'\n',encoding='utf-8')
        run('compile-'+name,command)
        arguments=[exe]+([component/'tests/fixtures'] if name in ('corrective_apply_test','position_compat_test','vs11_position_rewrite_test') else [])
        if name=='general_gui_stream_test':
            arguments.append(component/'tests/fixtures/position_compat/bf2ori-vsFFP-vs_1_1-d3dx29.bin')
        # The native Windows launcher runs the owned fixture and preserves its
        # exit status. Some local environments reject Python's direct launch.
        script=fixture_powershell_script(arguments)
        if name=='hud_scope_dispatch_test':run(name,arguments)
        else:run(name,['powershell.exe','-NoLogo','-NoProfile','-NonInteractive','-WindowStyle','Hidden','-Command',script])
    if not args.case:
        run('loader-contract',[sys.executable,'-B',component/'tests/test_loader_contract.py'])
        run('loader-parser',[sys.executable,'-B',component/'tests/test_corrective_loader.py'])
        run('batch-integration',[sys.executable,'-B',component/'tests/test_batch_integration.py'])
        run('current-build-binding',[sys.executable,'-B',component/'tests/test_manifest.py'])
    (out/'RESULT.json').write_text(json.dumps(dict(status='PASS',
        scope='MSVC x86 coordinate/source/owned FakeCOM; no BF2, loader or visual acceptance',checks=results),indent=2)+'\n',encoding='utf-8')
    print('HUD_CORRECTIVE_CHECKS_PASSED',flush=True)

if __name__=='__main__':main()
