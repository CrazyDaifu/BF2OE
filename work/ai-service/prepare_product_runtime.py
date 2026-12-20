"""Final-build AI source/binary/resource closure. Importing this module is inert.

The caller must first compose and verify the actual unified native template.
This builder compiles the resident owners/publisher and selected workers, never runs them,
and stages exact unchanged input binaries from the authenticated user package.
Fixture qualifications remain development checks, never startup dependencies.
"""
from pathlib import Path
import ast
import hashlib
import importlib.util
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

INPUT_MANIFEST_SHA256='b9047c38a2b2cbeb3263e350c396de5595a20c79d290562c402d5c4ba5fc4c8d'
ENTRY='source/candidates/ai-joint-cancel-race-20261024/product_controller.py'
REBUILT=frozenset((
    'source/candidates/ai-resident-owner-20261024/local/observer_timed.exe',
    'source/candidates/ai-resident-owner-20261024/cluster/observer_timed.exe',
    'source/candidates/ai-shared-batch-lock-20261024/shared_access.dll',
    'source/candidates/ai-cluster-goal-terminal-20261024/cluster_checks.dll',
    'source/candidates/ai-owned-cost-host-20261024/native_mailbox.dll',
    'source/candidates/ai-worker-material-20261024/local_worker.exe',
    'source/candidates/ai-worker-cluster-cut-20261024/cluster_worker.exe',
    'source/candidates/ai-boundary-cost-20261021/clock_probe.exe',
    'source/candidates/ai-cluster-pending-20261023/snapshot.exe',
    'source/candidates/ai-native-plan-20261024/native_plan.dll',
    'source/candidates/ai-owned-cost-snapshot-20261024/snapshot.exe',
    'source/candidates/ai-path-expanded-20261023/clock_bridge.dll',
    'source/candidates/ai-aidll-bridge-20261024/output/AIDLL.dll',
    'assets/ai-bridge/AIDLL.dll'))
# These two test_worker modules are imported by the production local lane's
# legacy run.py/local_runtime.py helper chain. Keep this exact allowlist rather
# than weakening the general test/fixture exclusion below.
RUNTIME_REQUIRED_SOURCES=frozenset((
    'source/candidates/ai-native-policy-20261023/test_worker.py',
    'source/candidates/ai-portal-shadow-20261023/test_worker.py'))


def digest(body):return hashlib.sha256(body).hexdigest()
def encoded(value):return (json.dumps(value,ensure_ascii=False,sort_keys=True,separators=(',',':'))+'\n').encode('utf-8')
def copy_stage_input(source,target):
    try:
        shutil.copyfile(source,target)
    except PermissionError:
        # Some Windows environments deny a Python-created runtime DLL while
        # allowing the native copy operation. Never overwrite an existing file.
        if os.name!='nt' or target.exists():raise
        import ctypes
        copy=ctypes.WinDLL('kernel32',use_last_error=True).CopyFileW
        copy.argtypes=(ctypes.c_wchar_p,ctypes.c_wchar_p,ctypes.c_int)
        copy.restype=ctypes.c_int
        if not copy(str(source),str(target),1):raise ctypes.WinError(ctypes.get_last_error())
    if target.read_bytes()!=source.read_bytes():raise ValueError('staged runtime copy differs: '+str(target))
def machine(body):
    if body[:2]!=b'MZ':raise ValueError('runtime dependency is not PE')
    offset=struct.unpack_from('<I',body,60)[0]
    if body[offset:offset+4]!=b'PE\0\0':raise ValueError('runtime dependency PE signature')
    return struct.unpack_from('<H',body,offset+4)[0]
def selected(path,root):
    relative=path.relative_to(root)
    if any(part in ('__pycache__','fixture-results') or '-fixture-' in part for part in relative.parts):return False
    if relative.as_posix()=='source/candidates/ai-aidll-bridge-20261024/build_bridge.py':return False
    if relative.as_posix() in RUNTIME_REQUIRED_SOURCES:return path.suffix.lower()=='.py'
    if relative.as_posix() in (
        'source/candidates/ai-worker-transport-20261024/worker_execution_observation.hpp',
        'source/candidates/ai-worker-transport-20261024/graph_registry.hpp',
        'source/candidates/ai-cluster-goal-terminal-20261024/cluster_checks.cpp',
        'source/candidates/ai-owned-cost-host-20261024/native_mailbox.cpp'):return True
    if path.name=='qualification.py' or path.name.startswith(('test_','fixture_','VALIDATION','RESULT')):return False
    return path.suffix.lower() in ('.py','.dll','.pyd','.exe','.json','.zip','._pth','.txt','.pem')


def verify_runtime_source_closure(service,inputs):
    """Verify the narrowly allowlisted local runtime imports against source evidence."""
    for relative in sorted(RUNTIME_REQUIRED_SOURCES):
        path=service/relative
        row=inputs.get('reference/'+relative)
        if not path.is_file() or row is None:
            raise ValueError('required authenticated runtime helper is missing: '+relative)
        if not selected(path,service):
            raise ValueError('required runtime helper is excluded by source selection: '+relative)
        body=path.read_bytes()
        if row.get('bytes')!=len(body) or row.get('sha256')!=digest(body):
            raise ValueError('required runtime helper differs from authenticated input: '+relative)

    # Static import-edge checks intentionally inspect source only. Do not
    # import the controller or helpers here: run.py starts controller logic.
    edges={
        'source/candidates/ai-joint-cancel-race-20261024/lane.py':(
            "sys.path.insert(0, str(HERE.parent/'ai-local-controller-20261023'))",
            "run = load('bridge_local_runtime', HERE/'local_runtime.py')",
            "run = load('joint_cluster_runtime', HERE/'cluster_runtime.py')"),
        'source/candidates/ai-local-controller-20261023/run.py':(
            "POLICY=HERE.parent/'ai-native-policy-20261023'",
            "policy = load('native_policy_helpers', POLICY/'test_worker.py')"),
        'source/candidates/ai-joint-cancel-race-20261024/local_runtime.py':(
            "POLICY=HERE.parent/'ai-native-policy-20261023'",
            "policy=load('native_policy_helpers',POLICY/'test_worker.py')"),
        'source/candidates/ai-native-policy-20261023/test_worker.py':(
            "PORTAL=HERE.parent/'ai-portal-shadow-20261023'",
            "spec=importlib.util.spec_from_file_location('portal_test_helpers',PORTAL/'test_worker.py')")}
    for relative,required in edges.items():
        source=(service/relative).read_text(encoding='utf-8-sig')
        compact=''.join(source.split())
        for edge in required:
            if ''.join(edge.split()) not in compact:
                raise ValueError('runtime import edge changed; re-audit closure: '+relative+' :: '+edge)
    for relative in ('source/candidates/ai-cluster-pending-20261023/run.py',
                     'source/candidates/ai-joint-cancel-race-20261024/cluster_runtime.py'):
        if 'test_worker.py' in (service/relative).read_text(encoding='utf-8-sig'):
            raise ValueError('cluster lane acquired an unaudited test_worker dependency: '+relative)


def stage_owner_binding_sources(binding_source,binding_dest,generated_header):
    """Stage the current AIL2 consumer closure alongside the generated binding."""
    binding_source=Path(binding_source);binding_dest=Path(binding_dest)
    binding_dest.mkdir(parents=True,exist_ok=True)
    names=('product_parent_adapter.hpp','live_binding_core.hpp','live_binding_windows.hpp',
           'ail2_owner_snapshot.hpp','ail2_owner_snapshot_windows.hpp','ail2_claimed_rpc.hpp',
           'test_live_file_hash.cpp')
    staged=[]
    for name in names:
        source=binding_source/name
        if not source.is_file():
            raise FileNotFoundError('current AIL2 owner binding source is missing: '+str(source))
        target=binding_dest/name
        shutil.copyfile(source,target)
        staged.append(target)
    generated=binding_dest/'live_binding.generated.hpp'
    generated.write_text(generated_header,encoding='utf-8')
    staged.append(generated)
    return tuple(staged)


def _compile(command,cwd,environment,log):
    with log.open('wb') as stream:
        result=subprocess.run(command,cwd=cwd,env=environment,stdout=stream,stderr=subprocess.STDOUT)
    if result.returncode:raise RuntimeError('AI dependency compile failed; exact log: '+str(log))


def verify_bridge_inputs(branch,producer=None):
    """Reject stale output/product/service bridge pairs before compiling or staging."""
    branch=Path(branch);service=branch/'work/ai-service';assets=branch/'work/bf2-native/Assets'
    if producer is None:
        path=branch/'work/ai-parent-integration/produce_binding.py'
        spec=importlib.util.spec_from_file_location('_prepare_bridge_producer',path)
        producer=importlib.util.module_from_spec(spec);spec.loader.exec_module(producer)
    source=service/'source/candidates/ai-aidll-bridge-20261024/output'
    body=(source/'AIDLL.dll').read_bytes();abi_raw=(source/'ABI.json').read_bytes()
    abi=json.loads(abi_raw.decode('utf-8-sig'))
    producer.validate_bridge(body,abi,(assets/'BF2OE.AIDLL.V022.dll').read_bytes())
    for image,metadata in ((assets/'BF2OE.AIDLL.Async004E.dll',assets/'BF2OE.AIDLL.Async004E.ABI.json'),
                           (service/'assets/ai-bridge/AIDLL.dll',service/'assets/ai-bridge/ABI.json')):
        if image.read_bytes()!=body or metadata.read_bytes()!=abi_raw:
            raise ValueError('bridge source/product/service identity mismatch: '+str(image))
    return dict(sha256=digest(body),bytes=len(body),abiSHA256=digest(abi_raw))


def verified_inputs(service):
    raw_manifest=(service/'development/PACKAGE_MANIFEST.json').read_bytes()
    if digest(raw_manifest)!=INPUT_MANIFEST_SHA256:raise ValueError('original CancelRace input manifest identity mismatch')
    inputs={row['path']:row for row in json.loads(raw_manifest)['files']}
    verify_runtime_source_closure(service,inputs)
    return inputs

def prepare(branch,cl32,environment=None):
    """Called explicitly by the final build after its native binding step."""
    branch=Path(branch).resolve();service=branch/'work/ai-service'
    producer_path=branch/'work/ai-parent-integration/produce_binding.py'
    spec=importlib.util.spec_from_file_location('_final_ai_binding_producer',producer_path)
    producer=importlib.util.module_from_spec(spec);spec.loader.exec_module(producer)
    bridge_identity=verify_bridge_inputs(branch,producer)
    artifacts=branch/'work/artifacts/bf2-native-v440'
    output=branch/'work/artifacts/architecture-current/build'
    logs=branch/'build-logs/ai-service';logs.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ if environment is None else environment)
    inputs=verified_inputs(service)
    native=(artifacts/'runtime-template.exe').read_bytes()
    native_meta=json.loads((artifacts/'runtime.json').read_text(encoding='utf-8-sig'))
    abi=json.loads((branch/'work/bf2-native/native-config-generated.json').read_text(encoding='utf-8-sig'))
    if native_meta['template_sha256']!=digest(native):raise ValueError('compose the final native template before AI binding')
    query=native_meta['aiSettingsQuery']
    if (abi['ConfigVersion'],abi['ConfigBytes'])!=(query['configVersion'],query['configBytes']) or \
            abi['ConfigWords']!=len(abi['Defaults']) or abi['ConfigBytes']!=abi['ConfigWords']*4:
        raise ValueError('AI config ABI differs between the generated schema and native query')
    assets=branch/'work/bf2-native/Assets'
    binding=producer.produce(artifacts/'runtime-template.exe',artifacts/'runtime.json',
        branch/'work/native/runtime_config.generated.hpp',assets/'BF2OE.AIDLL.Async004E.dll',assets/'BF2OE.AIDLL.Async004E.ABI.json',
        link_map=artifacts/'payload.map')
    fields={'parentOffset':'AiEnhancementEnabled','childOffset':'AiAsyncEnabled','debugOffset':'AiAsyncDebugEnabled'}
    if any(binding['config'][offset]!=abi['Offsets'][field] for offset,field in fields.items()):
        raise ValueError('AI flag offsets differ between native header and generated settings')
    if any(abi['Defaults'][binding['config'][key]//4]!=0 for key in ('childOffset','debugOffset')):
        raise ValueError('async/debug must remain OFF in the default template')
    binding_raw=encoded(binding);binding_sha=digest(binding_raw)
    candidates=service/'source/candidates';joint=candidates/'ai-joint-cancel-race-20261024'
    owner=candidates/'ai-resident-owner-20261024'
    components_path = joint / 'runtime_components.py'
    spec = importlib.util.spec_from_file_location('_source_ai_components', components_path)
    source_components = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(source_components)
    product_binaries = frozenset('source/candidates/' + relative
        for relative in source_components.PRODUCT_BINARIES)
    if not product_binaries.issubset(REBUILT):
        raise ValueError('AI product binary lacks a current build input: ' +
            ', '.join(sorted(product_binaries - REBUILT)))
    (joint/'live_binding.json').write_bytes(binding_raw)
    (joint/'product_binding_identity.py').write_text("# Independently pinned by final source packager; never selected by CLI.\nLIVE_BINDING_SHA256 = "+repr(binding_sha)+'\n',encoding='utf-8')
    binding_dest=owner/'product-binding';binding_dest.mkdir(parents=True,exist_ok=True)
    binding_source=branch/'work/ai-parent-integration'
    stage_owner_binding_sources(binding_source,binding_dest,producer.header(binding))
    compiled=[]
    common=['/nologo','/std:c++17','/utf-8','/O2','/W4','/WX','/EHsc','/MT']
    for lane in ('local','cluster'):
        binary=owner/lane/'observer_timed.exe'
        command=[str(cl32),*common,'/DBF2OE_AI_BINDING_HEADER="live_binding.generated.hpp"',
            str(owner/lane/'observer_timed.cpp'),'/Fe:'+str(binary),'/Fo:'+str(logs/(lane+'.obj')),
            '/link','/LARGEADDRESSAWARE','bcrypt.lib']
        log=logs/(lane+'-owner.log');_compile(command,owner,env,log)
        if machine(binary.read_bytes())!=0x14c:raise ValueError('owner must be x86')
        compiled.append(dict(path=binary.relative_to(service).as_posix(),sha256=digest(binary.read_bytes()),log=str(log),executed=False))
    # Build the two implementations selected by runtime_components, including
    # their common observation header. No stale development EXE can satisfy it.
    for folder,stem in (('ai-worker-material-20261024','local_worker'),
                        ('ai-worker-cluster-cut-20261024','cluster_worker')):
        worker=candidates/folder;binary=worker/(stem+'.exe')
        command=[str(cl32),*common,'/fp:strict',str(worker/(stem+'.cpp')),
            '/Fe:'+str(binary),'/Fo:'+str(logs/(stem+'.obj')),
            '/link','/LARGEADDRESSAWARE']
        log=logs/(stem+'.log');_compile(command,worker,env,log)
        if machine(binary.read_bytes())!=0x14c:raise ValueError('selected worker must be x86')
        compiled.append(dict(path=binary.relative_to(service).as_posix(),sha256=digest(binary.read_bytes()),log=str(log),executed=False))
    # Exercise only the new independent offline regressions. Do not invoke the
    # stale owner qualification receipt gate or start a product/controller.
    hash_test=binding_dest/'test_live_file_hash.cpp'
    hash_exe=logs/'test-live-file-hash.exe'
    command=[str(cl32),*common,'/DBF2OE_AI_BINDING_HEADER="live_binding.generated.hpp"',
        str(hash_test),'/Fe:'+str(hash_exe),'/Fo:'+str(logs/'test-live-file-hash.obj'),
        '/link','/LARGEADDRESSAWARE','bcrypt.lib']
    hash_compile_log=logs/'test-live-file-hash-compile.log'
    _compile(command,binding_dest,env,hash_compile_log)
    targeted_tests=[]
    with tempfile.TemporaryDirectory(prefix='aih-',dir=str(logs)) as test_temp:
        test_env=dict(env,TEMP=test_temp,TMP=test_temp)
        result=subprocess.run([str(hash_exe)],cwd=str(binding_dest),env=test_env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        hash_log=logs/'test-live-file-hash.log';hash_log.write_text(result.stdout,encoding='utf-8')
        if result.returncode:raise RuntimeError('AI file-hash offline regression failed; exact log: '+str(hash_log))
        if list(Path(test_temp).iterdir()):raise RuntimeError('AI file-hash offline regression left temporary files behind.')
        print(result.stdout,flush=True)
        targeted_tests.append(dict(name='live-file-hash',status='PASS',scope='128 repeated file hashes and 128 injected post-BCryptCreateHash exceptions; isolated fixture only; not executed as a product owner'))
        journal_test=joint/'test_native_call_journal.py'
        journal_result=subprocess.run([sys.executable,'-B',str(journal_test)],cwd=str(joint),env=test_env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        journal_log=logs/'test-native-call-journal.log';journal_log.write_text(journal_result.stdout,encoding='utf-8')
        if journal_result.returncode:raise RuntimeError('AI native-call journal offline regression failed; exact log: '+str(journal_log))
        if list(Path(test_temp).iterdir()):raise RuntimeError('AI native-call journal regression left temporary files behind.')
        print(journal_result.stdout,flush=True)
        targeted_tests.append(dict(name='native-call-journal',status='PASS',scope='2 journal state-transition tests; isolated Python fixtures only; no product/controller started'))
    env64=dict(env)
    for key in tuple(env64):
        if key.upper() in ('PATH','LIB','LIBPATH'):
            env64[key]=env64[key].replace('HostX86\\x86','HostX86\\x64').replace('\\lib\\x86','\\lib\\x64').replace('\\Lib\\x86','\\Lib\\x64').replace('\\um\\x86','\\um\\x64').replace('\\ucrt\\x86','\\ucrt\\x64')
    cl64=Path(cl32).parents[1]/'x64/cl.exe'
    publisher=candidates/'ai-shared-batch-lock-20261024';binary=publisher/'shared_access.dll'
    command=[str(cl64),*common,'/LD',str(publisher/'shared_access.cpp'),'/Fe:'+str(binary),'/Fo:'+str(logs/'publisher.obj'),
             '/link','/IMPLIB:'+str(logs/'shared_access.lib')]
    log=logs/'publisher.log';_compile(command,publisher,env64,log)
    if machine(binary.read_bytes())!=0x8664:raise ValueError('Python publisher DLL must be x64')
    compiled.append(dict(path=binary.relative_to(service).as_posix(),sha256=digest(binary.read_bytes()),log=str(log),executed=False))
    checks=candidates/'ai-cluster-goal-terminal-20261024';binary=checks/'cluster_checks.dll'
    command=[str(cl64),*common,'/LD',str(checks/'cluster_checks.cpp'),'/Fe:'+str(binary),
        '/Fo:'+str(logs/'cluster_checks.obj'),'/link','/IMPLIB:'+str(logs/'cluster_checks.lib')]
    log=logs/'cluster_checks.log';_compile(command,checks,env64,log)
    if machine(binary.read_bytes())!=0x8664:raise ValueError('Cluster projection helper must be x64')
    compiled.append(dict(path=binary.relative_to(service).as_posix(),sha256=digest(binary.read_bytes()),log=str(log),executed=False))
    local_codec=candidates/'ai-owned-cost-host-20261024';binary=local_codec/'native_mailbox.dll'
    command=[str(cl64),*common,'/LD',str(local_codec/'native_mailbox.cpp'),'/Fe:'+str(binary),
        '/Fo:'+str(logs/'local_mailbox.obj'),'/link','/IMPLIB:'+str(logs/'local_mailbox.lib')]
    log=logs/'local_mailbox.log';_compile(command,local_codec,env64,log)
    if machine(binary.read_bytes())!=0x8664:raise ValueError('Local preparation helper must be x64')
    compiled.append(dict(path=binary.relative_to(service).as_posix(),sha256=digest(binary.read_bytes()),log=str(log),executed=False))
    # Discovery uses both native snapshot helpers and the QPC/TSC probe.
    # Python uses the matching x64 clock bridge and numerical audit helper.
    helper_specs = (
        ('clock-probe', 'ai-boundary-cost-20261021/clock_probe.cpp',
            'ai-boundary-cost-20261021/clock_probe.exe', 0x14c, []),
        ('cluster-snapshot', 'ai-cluster-pending-20261023/snapshot.cpp',
            'ai-cluster-pending-20261023/snapshot.exe', 0x14c, []),
        ('local-snapshot', 'ai-owned-cost-snapshot-20261024/snapshot.cpp',
            'ai-owned-cost-snapshot-20261024/snapshot.exe', 0x14c, []),
        ('worker-clock', 'ai-async-policy-20261023/clock_bridge.cpp',
            'ai-path-expanded-20261023/clock_bridge.dll', 0x8664, ['/LD']),
        ('numerical-oracle', 'ai-native-plan-20261024/native_plan.cpp',
            'ai-native-plan-20261024/native_plan.dll', 0x8664, ['/LD', '/fp:strict']),
    )
    for name, source_name, binary_name, expected_machine, options in helper_specs:
        source = candidates / source_name
        binary = candidates / binary_name
        if expected_machine == 0x14c:
            compiler, helper_env = cl32, env
            link_flags = ['/MANIFEST:EMBED', "/MANIFESTUAC:level='asInvoker' uiAccess='false'"]
        else:
            compiler, helper_env = cl64, env64
            link_flags = ['/IMPLIB:' + str(logs / (name + '.lib'))]
        log = logs / (name + '.log')
        command = [str(compiler), *common, *options, str(source), '/Fe:' + str(binary),
            '/Fo:' + str(logs / (name + '.obj')), '/link', *link_flags]
        _compile(command, source.parent, helper_env, log)
        body = binary.read_bytes()
        if machine(body) != expected_machine:
            raise ValueError('AI helper architecture mismatch: ' + binary_name)
        compiled.append(dict(path=binary.relative_to(service).as_posix(),
            sha256=digest(body), log=str(log), executed=False))
    rows=[];sources={}
    for folder in ('source/candidates','runtime/python','assets/ai-bridge'):
        for path in sorted((service/folder).rglob('*')):
            if not path.is_file() or not selected(path,service):continue
            relative=path.relative_to(service).as_posix()
            is_binary = path.suffix.lower() in ('.exe', '.dll', '.pyd')
            if is_binary and folder == 'source/candidates' and relative not in product_binaries:
                continue
            body=path.read_bytes()
            if is_binary and relative not in REBUILT:
                key='reference/'+relative if relative.startswith('source/candidates/') else relative
                original=inputs.get(key)
                if original is None or original['bytes']!=len(body) or original['sha256']!=digest(body):
                    raise ValueError('unchanged runtime binary differs from original authenticated input: '+relative)
            rows.append(dict(path=relative,bytes=len(body),sha256=digest(body)));sources[relative]=path
    if not product_binaries.issubset(sources):
        raise ValueError('AI runtime omitted a required product binary: ' +
            ', '.join(sorted(product_binaries - sources.keys())))
    if not RUNTIME_REQUIRED_SOURCES.issubset(sources):
        raise ValueError('runtime source closure omitted required local helpers')
    if machine(sources['runtime/python/python.exe'].read_bytes())!=0x8664:raise ValueError('private Python must be x64')
    for relative in ('source/candidates/ai-worker-material-20261024/local_worker.exe','source/candidates/ai-worker-cluster-cut-20261024/cluster_worker.exe'):
        if machine(sources[relative].read_bytes())!=0x14c:raise ValueError('workers must be x86')
    manifest=dict(schema='BF2OE_CANCELRACE_PRODUCT_RUNTIME_V1',entry=ENTRY,compactAbi=1,telemetrySchema=2,
        nativeTemplateSHA256=digest(native),liveBindingSHA256=binding_sha,files=rows,
        fixtureQualification='development-only-not-startup-admission',
        validationScope='original native freshness gates retained; compact outcomes are not independent full content audit',
        crossMapQualified=False,gameplayValidated=False)
    raw=encoded(manifest);manifest_sha=digest(raw)
    stage=service/'prepared'/manifest_sha/'AIService'
    for relative,source in sources.items():
        target=stage/relative;target.parent.mkdir(parents=True,exist_ok=True)
        if target.exists() and target.read_bytes()!=source.read_bytes():raise ValueError('content-addressed stage identity changed')
        if not target.exists():copy_stage_input(source,target)
    (stage/'PRODUCT_RUNTIME_MANIFEST.json').write_bytes(raw)
    # Invoke only the file-list AST, never import run.py (which is a controller).
    spec=importlib.util.spec_from_file_location('_staged_ai_components',stage/'source/candidates/ai-joint-cancel-race-20261024/runtime_components.py')
    components=importlib.util.module_from_spec(spec);spec.loader.exec_module(components)
    here=stage/'source/candidates/ai-joint-cancel-race-20261024'
    function=next(n for n in ast.parse((here/'run.py').read_text(encoding='utf-8-sig')).body if isinstance(n,ast.FunctionDef) and n.name=='identity')
    namespace=dict(Path=Path,HERE=here,SOURCES=dict(local='ai-path-expanded-20261023',cluster='ai-cluster-pending-20261023'),hashlib=hashlib,runtime_components=components)
    exec(compile(ast.Module(body=[function],type_ignores=[]),'staged_identity_file_list','exec'),namespace)
    current=namespace['identity'](development=False)
    index={row['path']:row['sha256'] for row in rows}
    if any(index['source/candidates/'+name.replace('\\','/')]!=value for name,value in current.items()):raise ValueError('staged product identity mismatch')
    output.mkdir(parents=True,exist_ok=True)
    archive=output/'AIService.runtime.zip'
    with zipfile.ZipFile(archive,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as package:
        entries=[(row['path'],stage/row['path']) for row in rows]
        entries.append(('PRODUCT_RUNTIME_MANIFEST.json',stage/'PRODUCT_RUNTIME_MANIFEST.json'))
        for name,path in sorted(entries):
            info=zipfile.ZipInfo(name,(2020,1,1,0,0,0));info.compress_type=zipfile.ZIP_DEFLATED
            info.external_attr=0o100644<<16
            package.writestr(info,path.read_bytes())
    archive_bytes=archive.read_bytes();archive_sha=digest(archive_bytes)
    paths=['BF2OE/AIService/'+row['path'] for row in rows]
    paths.append('BF2OE/AIService/PRODUCT_RUNTIME_MANIFEST.json')
    paths.sort()
    path_source=','.join(json.dumps(value,ensure_ascii=True) for value in paths)
    info_source=('namespace BF2Patcher { internal static class AiServiceInfo { internal const string ManifestSHA256="'+manifest_sha+'"; '
        'internal const string ArchiveSHA256="'+archive_sha+'"; internal const int ArchiveBytes='+str(len(archive_bytes))+'; '
        'internal static readonly string[] Paths=new string[]{'+path_source+'}; } }\n')
    (output/'AiServiceInfo.g.cs').write_text(info_source,encoding='utf-8')
    receipt=dict(stage=str(stage),manifestSHA256=manifest_sha,nativeTemplateSHA256=digest(native),liveBindingSHA256=binding_sha,bridgeIdentity=bridge_identity,
        files=len(rows),productIdentityInputs=len(current),archiveSHA256=archive_sha,archiveBytes=len(archive_bytes),targetedTests=targeted_tests,
        archivePath=str(archive),compiled=compiled,runtimeExecuted=False,gameplayValidated=False)
    (output/'ai-service-build.json').write_bytes(encoded(receipt))
    (logs/'closure-build.json').write_bytes(encoded(receipt))
    return receipt
