"""Explicit Windows compile-only entry; NEVER Host build, game/helper launch or deploy.
Reuses existing reviewed native pipeline; no import triggers a build.
Requires a fresh SOURCE handoff tree and installed x86 MSVC/Python dependencies.
SEC_IMAGE checks in the existing native pipeline map image bytes but do not execute.
"""
from pathlib import Path
import argparse, hashlib, importlib.util, json, os, struct, subprocess, sys


def compile_only(branch, closure):
    if os.name != 'nt':raise RuntimeError('Windows compile-only entry; not executed on this host')
    branch,closure=Path(branch).resolve(),Path(closure).resolve()
    sys.path.insert(0,str(branch/'build-tools'))
    spec=importlib.util.spec_from_file_location('existing_bf2_build',branch/'build-tools/build.py')
    b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
    # Deliberately do not call worker(), supervisor(), build_host() or BUILD.cmd.
    b.find_tools();b.check_dependencies();b.recover_baseline();b.materialize_ui_source()
    affinity=branch/'work/affinity';out=affinity/'payload';out.mkdir(exist_ok=True)
    # Rebuild the existing affinity source dependency; never ship its old EXE as fresh.
    b.run([b.tool('cl'),'/nologo','/c','/O2','/MT','/GS-','/GR-','/Zl','/W4','/utf-8','/Fo'+str(out/'AffinityPayload.obj'),str(affinity/'AffinityPayload.cpp')])
    b.run([b.tool('link'),'/nologo','/MACHINE:X86','/NODEFAULTLIB','/SUBSYSTEM:WINDOWS,6.01','/ENTRY:PayloadEntry','/NOIMPLIB','/BASE:0xC00000','/DYNAMICBASE:NO','/FIXED:NO','/INCREMENTAL:NO','/OPT:REF','/OPT:ICF','/DEF:'+str(affinity/'Payload.def'),'/OUT:'+str(out/'AffinityPayload.exe'),str(out/'AffinityPayload.obj')])
    b.build_native() # includes all original append stages and final error-wrapper integration
    here=branch/'work/ai-parent-integration';sys.path.insert(0,str(here))
    from produce_binding import produce,header
    from stage_binding_sources import stage
    artifacts=branch/'work/artifacts/bf2-native-v440';assets=branch/'work/bf2-native/Assets'
    m=produce(artifacts/'runtime-template.exe',artifacts/'runtime.json',branch/'work/native/runtime_config.generated.hpp',assets/'BF2OE.AIDLL.Async004E.dll',assets/'BF2OE.AIDLL.Async004E.ABI.json')
    # Check the NEW final bytes, not copied historical runtime metadata/receipts.
    abi=json.loads((branch/'work/bf2-native/native-config-generated.json').read_text())
    registry=json.loads((branch/'work/bf2-native/settings-registry.json').read_text())
    if (abi['ConfigVersion'],abi['ConfigBytes'],abi['ConfigWords'])!=(134,680,170):raise RuntimeError('AI Config134/680/170 required')
    if registry['runtimeAbi']['configVersion']!=134 or registry['counts']['persistedCanonicalKeys']!=173:raise RuntimeError('AI registry identity mismatch')
    from produce_binding import PE
    pe=PE((artifacts/'runtime-template.exe').read_bytes())
    actual=struct.unpack('<170I',pe.read(m['config']['rva'],680))
    if actual!=tuple(x&0xffffffff for x in abi['Defaults']):raise RuntimeError('final loaded-layout config differs from generated defaults')
    ai=json.loads((branch/'work/bf2-native/ai-enhancement-component.json').read_text())
    resource_identities=[]
    for file,prefix in [('BF2OE.AIDLL.V022.dll','component'),('BF2OE.AIDLL.Async004E.dll','asyncComponent')]:
        source=branch/ai['componentSource'] if prefix=='component' else assets/file
        body=source.read_bytes();digest=hashlib.sha256(body).hexdigest()
        if len(body)!=ai[prefix+'Bytes'] or digest!=ai[prefix+'Sha256']:raise RuntimeError('RP private AI asset identity mismatch')
        resource_identities.append(dict(file=file,bytes=len(body),sha256=digest))
    if ai['asyncComponentRelativePath']!=m['bridge']['relativePath'] or ai['asyncComponentSha256']!=m['bridge']['sha256']:raise RuntimeError('RP15 private bridge route/identity mismatch')
    generated=branch/'work/artifacts/ai-live-binding-v2'
    if generated.exists():raise RuntimeError('use fresh closure; generated binding destination exists')
    generated.mkdir(parents=True)
    raw=(json.dumps(m,sort_keys=True,separators=(',',':'))+'\n').encode()
    (generated/'live_binding.json').write_bytes(raw);(generated/'live_binding.generated.hpp').write_text(header(m));(generated/'live_binding.sha256').write_text(hashlib.sha256(raw).hexdigest()+'\n')
    stage(closure,generated)
    owner=closure/'ai-bridge-owner-20261024';outputs=[]
    import pefile
    for lane in ('local','cluster'):
        binary=owner/lane/'observer_timed.exe'
        if binary.exists():raise RuntimeError('refuse pre-existing owner binary')
        command=[b.tool('cl'),'/nologo','/std:c++17','/O2','/W4','/WX','/EHsc','/MT',
            '/DBF2OE_PRODUCT_PARENT_ADAPTER_HEADER="product-binding/product_parent_adapter.hpp"',
            '/DBF2OE_AI_BINDING_HEADER="live_binding.generated.hpp"',
            str(owner/lane/'observer_timed.cpp'),'/Fe:'+str(binary),'/Fo:'+str(owner/lane/'observer_timed.obj'),'/link','/LARGEADDRESSAWARE','bcrypt.lib']
        b.run(command,owner)
        pe=pefile.PE(str(binary));
        if pe.FILE_HEADER.Machine!=0x14c:raise RuntimeError('owner must be x86')
        pe.close();body=binary.read_bytes();outputs.append(dict(lane=lane,path=str(binary),bytes=len(body),sha256=hashlib.sha256(body).hexdigest()))
    receipt=dict(status='COMPILED_NOT_EXECUTED',native_sha256=hashlib.sha256((artifacts/'runtime-template.exe').read_bytes()).hexdigest(),metadata_sha256=hashlib.sha256(raw).hexdigest(),owners=outputs,config_version=134,config_bytes=680,resource_identities=resource_identities,host_built=False,game_started=False,helpers_executed=False,deployed=False,
        test_scope='First later live candidate: loaded map only; explicit STOP plus original-owner confirmed retirement before leaving/reloading map. Automatic cross-map lifecycle not qualified.')
    (branch/'build-logs/ai-compile-only.json').write_text(json.dumps(receipt,indent=2)+'\n')
    return receipt

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--branch',required=True);p.add_argument('--service-closure',required=True);p.add_argument('--execute-compile-only',action='store_true');a=p.parse_args()
    if not a.execute_compile_only:p.error('explicit --execute-compile-only required; this compiles but never runs product binaries')
    print(json.dumps(compile_only(a.branch,a.service_closure),indent=2))
