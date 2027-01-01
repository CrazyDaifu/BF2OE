"""Read CLI ManifestResource metadata without loading or executing the assembly."""
from pathlib import Path
from pathlib import PurePosixPath
import hashlib
import io
import json
import os
import re
import struct
import sys
import zipfile
import pefile

ROOT = Path(__file__).resolve().parent.parent
W = ROOT / 'work'
S = W / 'bf2-native'
O = W / 'artifacts/architecture-current/build'
CODED = {
 'ResolutionScope': (2,[0,26,35,1]), 'TypeDefOrRef': (2,[2,1,27]),
 'MemberRefParent': (3,[2,1,26,6,27]), 'HasConstant': (2,[4,8,23]),
 'HasCustomAttribute': (5,[6,4,1,2,8,9,10,0,14,23,20,17,26,27,32,35,38,39,40,42,44,43]),
 'CustomAttributeType': (3,[6,10]), 'HasFieldMarshal': (1,[4,8]),
 'HasDeclSecurity': (2,[2,6,32]), 'HasSemantics': (1,[20,23]),
 'MethodDefOrRef': (1,[6,10]), 'MemberForwarded': (1,[4,6]),
 'Implementation': (2,[38,35,39])}
# Column widths from ECMA-335 II.22, tables preceding ManifestResource.
SCHEMAS = [
 [2,'s','g','g','g'], ['ResolutionScope','s','s'], [4,'s','s','TypeDefOrRef','t4','t6'], ['t4'],
 [2,'s','b'], ['t6'], [4,2,2,'s','b','t8'], ['t8'], [2,2,'s'], ['t2','TypeDefOrRef'],
 ['MemberRefParent','s','b'], [2,'HasConstant','b'], ['HasCustomAttribute','CustomAttributeType','b'],
 ['HasFieldMarshal','b'], [2,'HasDeclSecurity','b'], [2,4,'t2'], [4,'t4'], ['b'], ['t2','t20'],
 ['t20'], [2,'s','TypeDefOrRef'], ['t2','t23'], ['t23'], [2,'s','b'], [2,'t6','HasSemantics'],
 ['t2','MethodDefOrRef','MethodDefOrRef'], ['s'], ['b'], [2,'MemberForwarded','s','t26'], [4,'t4'],
 [4,4], [4], [4,2,2,2,2,4,'b','s','s'], [4], [4,4,4], [2,2,2,2,4,'b','s','s','b'],
 [4,'t35'], [4,4,4,'t35'], [4,'s','b'], [4,4,'s','s','Implementation'], [4,4,'s','Implementation']]


def embedded(path):
    data = Path(path).read_bytes()
    pe = pefile.PE(data=data)
    cli = pe.get_offset_from_rva(pe.OPTIONAL_HEADER.DATA_DIRECTORY[14].VirtualAddress)
    md_rva, md_size = struct.unpack_from('<II', data, cli+8)
    resources_rva, resources_size = struct.unpack_from('<II', data, cli+24)
    md = pe.get_offset_from_rva(md_rva)
    if data[md:md+4] != b'BSJB':
        raise ValueError('Invalid CLI metadata signature')
    version_len = struct.unpack_from('<I', data, md+12)[0]
    at = md+16+version_len
    at = (at+3)&~3
    streams = struct.unpack_from('<H', data, at+2)[0]
    at += 4
    found = {}
    for _ in range(streams):
        offset, size = struct.unpack_from('<II', data, at)
        end = data.index(b'\0', at+8)
        name = data[at+8:end].decode('ascii')
        found[name] = data[md+offset:md+offset+size]
        at = (end+4)&~3
    tables = found.get('#~', found.get('#-'))
    if tables is None:
        raise ValueError('Missing metadata tables')
    heap_sizes = tables[6]
    valid = struct.unpack_from('<Q', tables, 8)[0]
    rows = [0]*64
    at = 24
    for table in range(64):
        if valid & (1<<table):
            rows[table] = struct.unpack_from('<I', tables, at)[0]
            at += 4
    def width(column):
        if isinstance(column,int): return column
        if column in ['s','g','b']:
            return 4 if heap_sizes & {'s':1,'g':2,'b':4}[column] else 2
        if column.startswith('t'): return 4 if rows[int(column[1:])] >= 65536 else 2
        bits, choices = CODED[column]
        return 4 if max(rows[t] for t in choices) >= (1<<(16-bits)) else 2
    for table in range(40):
        at += rows[table] * sum(width(c) for c in SCHEMAS[table])
    strings = found['#Strings']
    raw_resources = pe.get_data(resources_rva, resources_size)
    result = {}
    for _ in range(rows[40]):
        offset, flags = struct.unpack_from('<II', tables, at)
        name_width = width('s')
        index = int.from_bytes(tables[at+8:at+8+name_width],'little')
        implementation = int.from_bytes(tables[at+8+name_width:at+8+name_width+width('Implementation')],'little')
        name = strings[index:strings.index(b'\0',index)].decode('utf-8')
        at += 8+name_width+width('Implementation')
        if implementation:
            raise ValueError('Unexpected external manifest resource: '+name)
        size = struct.unpack_from('<I', raw_resources, offset)[0]
        value = raw_resources[offset+4:offset+4+size]
        if len(value)!=size or name in result: raise ValueError('Invalid manifest resource: '+name)
        result[name] = value
    return result


def verify_ai_service_archive(raw, build_identity):
    source=(O/'AiServiceInfo.g.cs').read_text(encoding='utf-8-sig')
    def one(pattern,label):
        matches=re.findall(pattern,source)
        if len(matches)!=1:raise ValueError('AIService generated '+label+' is missing or ambiguous')
        return matches[0]
    manifest_sha=one(r'ManifestSHA256="([0-9a-f]{64})"','manifest identity')
    archive_sha=one(r'ArchiveSHA256="([0-9a-f]{64})"','archive identity')
    archive_bytes=int(one(r'ArchiveBytes=(\d+);','archive length'))
    path_block=one(r'Paths=new string\[\]\{([^}]*)\};','deploy path list')
    generated_paths=[json.loads(value) for value in re.findall(r'"(?:\\.|[^"\\])*"',path_block)]
    if len(generated_paths)!=len(set(p.casefold() for p in generated_paths)):
        raise ValueError('AIService generated deploy path list contains duplicates')
    if len(raw)!=archive_bytes or hashlib.sha256(raw).hexdigest()!=archive_sha:
        raise ValueError('Embedded AIService archive differs from generated identity')
    try:
        with zipfile.ZipFile(io.BytesIO(raw)) as package:
            if package.testzip() is not None:raise ValueError('Embedded AIService archive CRC failure')
            infos=package.infolist();names=[item.filename for item in infos]
            if len(names)!=len(set(names)):raise ValueError('Embedded AIService archive has duplicate names')
            if 'PRODUCT_RUNTIME_MANIFEST.json' not in names:raise ValueError('Embedded AIService runtime manifest is missing')
            manifest_raw=package.read('PRODUCT_RUNTIME_MANIFEST.json')
            if hashlib.sha256(manifest_raw).hexdigest()!=manifest_sha:raise ValueError('Embedded AIService manifest identity mismatch')
            manifest=json.loads(manifest_raw)
            if manifest.get('schema')!='BF2OE_CANCELRACE_PRODUCT_RUNTIME_V1':raise ValueError('Embedded AIService manifest schema mismatch')
            if manifest.get('nativeTemplateSHA256')!=build_identity.get('RuntimeSHA256'):raise ValueError('Embedded AIService native identity mismatch')
            if manifest.get('liveBindingSHA256')!=build_identity.get('AiAsyncLiveBindingSHA256'):raise ValueError('Embedded AIService live binding identity mismatch')
            rows=manifest.get('files')
            if not isinstance(rows,list) or not rows:raise ValueError('Embedded AIService manifest file list is empty or invalid')
            expected={};folded=set()
            for row in rows:
                if not isinstance(row,dict):raise ValueError('Embedded AIService manifest row is invalid')
                name=row.get('path');size=row.get('bytes');digest=row.get('sha256')
                path=PurePosixPath(name) if isinstance(name,str) else None
                if (not name or path is None or path.is_absolute() or path.as_posix()!=name or '\\' in name or ':' in name or
                        any(part in ('','.','..') for part in path.parts) or type(size) is not int or size<0 or
                        not isinstance(digest,str) or not re.fullmatch(r'[0-9a-f]{64}',digest)):
                    raise ValueError('Embedded AIService manifest path/identity is invalid')
                key=name.casefold()
                if key in folded:raise ValueError('Embedded AIService manifest paths collide case-insensitively')
                folded.add(key);expected[name]=(size,digest)
            required=(
                'source/candidates/ai-native-policy-20261023/test_worker.py',
                'source/candidates/ai-portal-shadow-20261023/test_worker.py')
            if any(name not in expected for name in required):
                raise ValueError('Embedded AIService closure omitted a required runtime test_worker helper')
            if any(PurePosixPath(name).name=='qualification.py' for name in expected):
                raise ValueError('Development qualification code entered the AIService runtime archive')
            if set(names)!=set(expected)|{'PRODUCT_RUNTIME_MANIFEST.json'}:
                raise ValueError('Embedded AIService archive entries do not exactly match its manifest')
            for name,(size,digest) in expected.items():
                body=package.read(name)
                if len(body)!=size or hashlib.sha256(body).hexdigest()!=digest:
                    raise ValueError('Embedded AIService file identity mismatch: '+name)
            deploy_paths=sorted('BF2OE/AIService/'+name for name in expected)
            deploy_paths.append('BF2OE/AIService/PRODUCT_RUNTIME_MANIFEST.json')
            deploy_paths.sort()
            if generated_paths!=deploy_paths:
                raise ValueError('Generated AIService deploy paths differ from embedded manifest')
    except zipfile.BadZipFile as error:
        raise ValueError('Embedded AIService archive is not a valid ZIP') from error
    return dict(status='PASS_EMBEDDED_RUNTIME_CLOSURE',files=len(expected),requiredRuntimeHelpers=list(required),externalDirectoryRequired=False,
                manifestSHA256=manifest_sha,archiveSHA256=archive_sha,archiveBytes=archive_bytes)


def verify_cpython27_bundle(body):
    manifest=json.loads((S/'Assets/BF2OE.CPython27.asset-manifest.json').read_text(encoding='utf-8-sig'))
    generated=manifest.get('generated',{})
    if len(body)!=generated.get('bundleBytes') or hashlib.sha256(body).hexdigest()!=generated.get('bundleSha256','').lower():
        raise ValueError('Embedded CPython 2.7 bundle differs from the source asset manifest identity')
    expected={row['path']:row for row in generated.get('bundledEntries',[])}
    with zipfile.ZipFile(io.BytesIO(body)) as archive:
        if archive.testzip() is not None:
            raise ValueError('Embedded CPython 2.7 bundle CRC failure')
        names=archive.namelist()
        if len(names)!=len(expected) or set(names)!=set(expected):
            raise ValueError('Embedded CPython 2.7 bundle entry set differs from its asset manifest')
        for name,row in expected.items():
            entry=archive.read(name)
            if len(entry)!=row['bytes'] or hashlib.sha256(entry).hexdigest()!=row['sha256'].lower():
                raise ValueError('Embedded CPython 2.7 bundle entry identity mismatch: '+name)
    return dict(status='PASS',entries=len(expected),bytes=len(body),sha256=generated['bundleSha256'],runtime='Python 2.7.12 x86; isolated import only')


def main(host):
    expected = {
      'BF2OE.HudCorrective.dll':S/'Assets/BF2OE.HudCorrective.dll',
      'BF2OE.HudCorrectiveLoader.exe':S/'Assets/BF2OE.HudCorrectiveLoader.exe',
      'BF2OE.AudioRedux.1.3.0.zip':S/'Assets/BF2AudioRedux-1.3.0.zip',
      'BF2OE.ProfileCheck.exe':S/'Assets/BF2OE.ProfileCheck.exe',
      'lens-marker-help.png':S/'Assets/lens-marker-help.png',
      'catalog.bfc':O/'catalog.bfc', 'stock-bf2-150-gzip':O/'stock-bf2-150.gz',
      'BF2OE.resources.zip':O/'BF2OE.resources.zip',
      'BF2OEMenu.zip':O/'BF2OEMenu.zip',
      'AIService.runtime.zip':O/'AIService.runtime.zip',
      'SmokeSupport.zip':S/'Assets/SmokeSupport.zip',
      'BF2OE.CustomKit.Experimental.zip':W/'custom-kit/BF2OE.CustomKit.Experimental.zip',
      'bf2oe-progression-runner':W/'custom-kit/bf2oe_progression_runner.py', 'app.ico':S/'Assets/app.ico',
      'BF2OE.LensMVP.dll':S/'Assets/BF2OE.LensMVP.dll', 'BF2OE.AIDLL.V022.dll':ROOT/json.loads((S/'ai-enhancement-component.json').read_text(encoding='utf-8'))['componentSource'], 'BF2OE.AIDLL.Async004E.dll':S/'Assets/BF2OE.AIDLL.Async004E.dll', 'bf2oe-cpython27-runtime-bundle':S/'Assets/BF2OE.CPython27.Runtime.Bundle.zip',
      'build-identity':O/'build-identity.json','cpu-sets-tool':S/'CpuSets/tools/bf2_default_cpu_sets.ps1',
      'cpu-sets-evidence':S/'CpuSets/reports/a2/current-image-callsite-20260930-001.txt'}
    for name in ('Collect-AIPerformance.ps1','AIPerformance.Cpu.ps1','AIPerformance.Stacks.ps1','AIPerformance.wprp',
                 'AIPerformance.Frames.ps1','AIPerformance.Collision.ps1','PresentMon-2.3.1-x64.exe','PresentMon-LICENSE.txt'):
        expected['ai-monitor-'+name]=ROOT/'diagnostics'/name
    published_help = os.environ.get('BF2OE_PUBLISHED_WEAPON_HELP_DIR')
    tutorials = Path(published_help) / 'Tutorials' if published_help else S / 'Tutorials'
    expected['weapon-actions-html']=tutorials/'weapon-actions.html'
    expected['weapon-actions-html-en']=tutorials/'weapon-actions.en.html'
    expected['weapon-actions-codes']=tutorials/'weapon-actions-codes.json'
    actual = embedded(host)
    if set(actual)!=set(expected):
        raise ValueError('Resource set mismatch: missing='+repr(set(expected)-set(actual))+' extra='+repr(set(actual)-set(expected)))
    for name,path in expected.items():
        if actual[name]!=path.read_bytes(): raise ValueError('Embedded resource bytes differ: '+name)
    with zipfile.ZipFile(io.BytesIO(actual['SmokeSupport.zip'])) as smoke:
        if smoke.testzip() is not None or not {'smoke_service.py','build_adaptive.py','vendor/LICENSE'}.issubset(smoke.namelist()):
            raise ValueError('Embedded smoke support ZIP is incomplete or corrupt')
    cpython=verify_cpython27_bundle(actual['bf2oe-cpython27-runtime-bundle'])
    identity=json.loads((O/'build-identity.json').read_text(encoding='utf-8-sig'))
    ai_closure=verify_ai_service_archive(actual['AIService.runtime.zip'],identity)
    report = dict(status='PASS_STATIC_EMBEDDED_BYTES', resources=len(actual), assemblyExecuted=False,aiServiceRuntime=ai_closure,cpythonRuntime=cpython,
                  items={name:dict(bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest()) for name,raw in actual.items()})
    (ROOT/'build-logs/embedded-resources.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    print('Static embedded resource verification PASS:',len(actual),'resources; assembly not executed')

if __name__=='__main__': main(Path(sys.argv[1]))
