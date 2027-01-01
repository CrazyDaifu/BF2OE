"""Audit a git archive or GitHub source ZIP without executing its contents."""
import argparse
import hashlib
import json
import posixpath
import re
from io import BytesIO
from pathlib import PurePosixPath
from zipfile import ZipFile
import generate_settings_map
import release_metadata
import source_inputs

REQUIRED = (
    'SETUP_AND_BUILD.cmd', 'build-tools/prepare_python.ps1',
    'build-tools/test_default_projection.py', 'build-tools/verify_source_zip.py',
    'build-tools/generate_settings_map.py', 'START_HERE.md', 'AGENTS.md', 'BUILD.cmd', 'VERIFY.cmd', 'requirements-build.txt',
    'build-tools/select_python.cmd', 'build-tools/prepare_inputs.py', 'build-tools/verify_buildkit.py',
    'build-tools/build.py', 'build-tools/verify_resource_pack.py', 'tests-495/test_weapon_mainform_draft.py',
    'work/build_current_native.py', 'work/hud-product/package_product.py', 'work/custom-kit/build_ui_pack.py',
    'work/resource-pack/artifacts/0.4.0/resource_bindings.hpp',
    'work/resource-pack/artifacts/0.4.0/RESOURCE_PACK.json', 'work/bf2-native/Assets/SmokeSupport.zip',
    'work/ai-service/prepare_product_runtime.py', 'lens-mvp/source/component.cpp',
)
FIXED = (
    'diagnostics/PresentMon-2.3.1-x64.exe', 'work/bf2-native/Assets/SmokeSupport.zip',
    'work/bf2-native/Assets/BF2OE.CPython27.Runtime.Bundle.zip',
)
OUTPUTS = ('work/inputs/', 'work/artifacts/', 'build-logs/', 'dist/', 'temp/', '.venv/', '.git/',
           'work/native-error-wrapper/artifacts/', 'lens-mvp/output/', 'work/hud-product/component/build/',
           'work/ai-service/prepared/', 'work/ai-service/assets/ai-bridge/', 'work/ai-service/releases/',
           'work/evidence/current-custom-kit-integration.json', 'work/hud-product/product-binding.json', 'work/custom-kit/ui-pack-receipt.json')
STOCK = {'bf2.exe', 'bf2audio.dll', 'aidll.dll', 'objects_client.zip', 'objects_server.zip',
         'stock-bf2-150.gz', 'usrif_m4.collisionmesh'}


# Only historical SOURCE_ONLY archives (R167/R168) lack the supplemental files.
EXTERNAL = set(FIXED) - {'work/bf2-native/Assets/SmokeSupport.zip'} | {
    'work/audio-redux/openal-inputs/BF2OpenAL.dll',
    'work/audio-redux/openal-inputs/BF2OpenAL_EAXBase.dll',
    'build-tools/audio_frontend_recipe.json', 'build-tools/v022-stock-edits.json',
}


def external_input(name):
    return name in EXTERNAL or (name.startswith('work/ai-service/runtime/python/')
                                and name.rsplit('/', 1)[-1] not in ('LICENSE', 'LICENSE.txt', 'bf2ai_cancel_paths.py'))


OFFLINE = {
    'work/inputs/stock-bf2-150.gz',
    'work/inputs/BF2OE.resources.zip',
    'work/bf2-native/Assets/BF2AudioRedux-1.3.0.zip',
    'work/ai-service/releases/published/V022/AIDLL.dll',
    'work/bf2-native/Assets/BF2OE.AIDLL.V022.dll',
    'build-tools/python314-win64.zip',
}


def check_name(name):
    if name in OFFLINE:
        return
    path = PurePosixPath(name)
    if path.name.lower() in STOCK or '__pycache__' in path.parts or name.startswith(OUTPUTS):
        raise ValueError('Local input or output: ' + name)
    if name in FIXED or name in ('work/audio-redux/openal-inputs/BF2OpenAL.dll',
                                  'work/audio-redux/openal-inputs/BF2OpenAL_EAXBase.dll'):
        return
    if name == 'work/bf2-native/Assets/BF2OEMenu.zip':
        return
    if name.startswith('work/ai-service/runtime/python/') and path.suffix in ('.exe', '.dll'):
        return
    if re.fullmatch(r'work/bf2-native/Host/Resources/SmokeSupport/BF2OE_PW_HGR_(private_)?(client|server)\.zip', name):
        return
    if name.endswith('.generated.hpp') and name.startswith('work/hud-product/component/src/'):
        raise ValueError('Generated binding: ' + name)
    if path.suffix.lower() in {'.exe','.dll','.zip','.log','.obj','.lib','.pdb','.exp','.pyc','.tmp','.bak','.map'}:
        raise ValueError('Unexpected binary or output: ' + name)


def audit(archive, expected=None):
    files = {}
    roots = set()
    seen = set()
    for item in archive.infolist():
        if item.is_dir():
            continue
        root, _, name = item.filename.partition('/')
        roots.add(root)
        if not name or '\\' in item.filename or ':' in item.filename or name.startswith('/') or root in ('', '.', '..') or '..' in name.split('/') or name.casefold() in seen:
            raise ValueError('Invalid or duplicate source path: ' + item.filename)
        seen.add(name.casefold())
        check_name(name)
        files[name] = item
    if len(roots) != 1:
        raise ValueError('Expected one source directory')
    if expected is not None:
        if set(files) != set(expected):
            raise ValueError(f'Git tree mismatch: missing {sorted(expected.keys()-files.keys())}, extra {sorted(files.keys()-expected.keys())}')
        for name, oid in expected.items():
            data = archive.read(files[name])
            h = hashlib.new('sha1' if len(oid) == 40 else 'sha256')
            h.update(f'blob {len(data)}'.encode() + bytes([0]) + data)
            if h.hexdigest() != oid:
                raise ValueError('Git blob mismatch: ' + name)
    links = check_contents(files, lambda name: archive.read(files[name]))
    bad = archive.testzip()
    if bad:
        raise ValueError('CRC failure: ' + bad)
    print(f'Source ZIP OK: {len(files)} files, {links} local links')
    return dict(files=len(files), localLinks=links)


def check_contents(files, read):
    source_only = 'SOURCE_ONLY.md' in files
    if 'PUBLIC_BUILD.md' in files:
        if source_only:
            raise ValueError('Conflicting public package markers')
        for name in EXTERNAL | OFFLINE | {'build-tools/ai-python.sha256'}:
            if name not in files or not read(name):
                raise ValueError('Missing build input: ' + name)
        runtime = 'work/ai-service/runtime/python/'
        paths = sorted(n for n in files if n.startswith(runtime))
        fingerprint = hashlib.sha256()
        for name in paths:
            fingerprint.update(name.encode() + b'\0' + hashlib.sha256(read(name)).digest())
        if fingerprint.hexdigest() != read('build-tools/ai-python.sha256').decode().strip():
            raise ValueError('AI Python runtime tree differs from build-tools/ai-python.sha256')
    if source_only:
        for name in files:
            if external_input(name) or name.lower().endswith(('.exe', '.dll', '.pyd')):
                raise ValueError('Unexpected external input in public source: ' + name)
    if source_only or 'PUBLIC_BUILD.md' in files:
        for name in ('THIRD_PARTY_NOTICES.md', 'licenses/BF2-CPython-LICENSE.txt',
                     'work/bf2-native/Host/Resources/SmokeSupport/vendor/LICENSE',
                     'work/native/third_party/tinf/tinf.h', 'diagnostics/PresentMon-LICENSE.txt'):
            if name not in files or not read(name):
                raise ValueError('Missing component notice: ' + name)
    source_inputs.check(files, read)
    if release_metadata.STATE in files:
        release_metadata.check(read)

    def verify(name, row):
        if source_only and external_input(name):
            return
        body = read(name)
        if len(body) != row['bytes'] or hashlib.sha256(body).hexdigest() != row['sha256']:
            raise ValueError('Input mismatch: ' + name)
    generate_settings_map.check(read)
    # Older published projects used HOTFIX.md for the same instructions.
    if not source_only and not any(n in files and read(n).strip() for n in ('docs/BUILD.md', 'HOTFIX.md')):
        raise ValueError('Missing standalone build instructions')
    for name in REQUIRED:
        if source_only and name in ('SETUP_AND_BUILD.cmd', 'build-tools/prepare_python.ps1'):
            continue
        if not (source_only and external_input(name)) and not read(name):
            raise ValueError('Empty input: ' + name)
    packaged = json.loads(read('docs/github-development/recovery-inputs.json'))['packagedInputs']
    if 'PUBLIC_BUILD.md' in files:
        required = OFFLINE | {n for n in files if n.startswith('build-tools/wheels/')}
        if not required.issubset({r['path'] for r in packaged}):
            raise ValueError('Unpinned offline build input')
    for row in packaged:
        verify(row['path'], row)
    runtime = set()
    for row in json.loads(read('work/ai-service/development/PACKAGE_MANIFEST.json'))['files']:
        key = 'work/ai-service/' + row['path'].removeprefix('reference/')
        runtime.add(key)
        verify(key, row)
    for name in files:
        if name.startswith('work/ai-service/runtime/python/') and name.endswith(('.dll', '.exe', '.pyd')) and name not in runtime:
            raise ValueError('Unregistered Python binary: ' + name)
    for name, row in json.loads(read('build-tools/resource_pack_r24.json'))['members'].items():
        if row['kind'] != 'collision':
            verify('work/resource-pack/r24-source/' + row['kind'] + '/' + name, row)
    ui = 'work/custom-kit/ui-source/'
    expected = set(json.loads(read('work/custom-kit/zip-metadata.json')))
    # build_ui_pack uses default metadata for the two editable documentation files.
    expected.update(('BF2OECKXP/meta/ui-contract.json', 'BF2OECKXP/CUSTOMIZATION.md'))
    members = {name[len(ui):] for name in files if name.startswith(ui)}
    if members != expected:
        raise ValueError('Review UI source and ZIP metadata: ' + repr(sorted(members ^ expected)[:5]))
    links = 0
    for name in files:
        if name.endswith('.zip'):
            with ZipFile(BytesIO(read(name))) as nested:
                allowed = {'BF2AudioRedux/BF2Audio.dll'} if name == 'work/bf2-native/Assets/BF2AudioRedux-1.3.0.zip' else set()
                if nested.testzip() or any(PurePosixPath(n).name.lower() in STOCK and n not in allowed for n in nested.namelist()):
                    raise ValueError('Unexpected embedded content: ' + name)
        if not name.endswith('.md'):
            continue
        text = re.sub(r'`[^`]*`', '', read(name).decode('utf-8-sig'))
        for dest in re.findall(r'\]\(([^)]+)\)', text):
            target = dest.split('#')[0].strip('<>')
            if not target or target.startswith(('https://','http://','mailto:')):
                continue
            key = posixpath.normpath(posixpath.join(posixpath.dirname(name), target))
            if key not in files and not any(f.startswith(key + '/') for f in files):
                raise ValueError(f'Broken link in {name}: {target}')
            links += 1
    return links


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('zip')
    with ZipFile(parser.parse_args().zip) as archive:
        audit(archive)
