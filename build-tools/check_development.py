"""Select source checks or inspect the impact of changed paths. No EXE builds."""
import argparse
import hashlib
from pathlib import Path
from zipfile import BadZipFile, ZipFile
import json
import os
import runpy
import subprocess
import sys

import feature_relations
import source_package as package

ROOT = package.ROOT
AI = ROOT / 'work/ai-service'


def run(*args, cwd=ROOT):
    print('+', *args, flush=True)
    subprocess.run([sys.executable, '-X', 'utf8', '-B', *args], cwd=cwd, check=True)


def source():
    package.check()
    run('build-tools/test_source_package.py')
    run('build-tools/test_git_update.py')
    run('build-tools/test_release_gate.py')


def ai():
    # Only the packaging module is inert. Never import a product controller.
    recipe = runpy.run_path(str(AI / 'prepare_product_runtime.py'))
    inputs = recipe['verified_inputs'](AI)
    print('AI manifest entries:', len(inputs), 'required helpers:', len(recipe['RUNTIME_REQUIRED_SOURCES']))
    joint = (AI / recipe['ENTRY']).parent
    run('-m', 'unittest', 'test_session_guard', cwd=joint)


def compare_ai(path):
    """Compare a previous runtime with the current tracked source selection."""
    recipe = runpy.run_path(str(AI / 'prepare_product_runtime.py'))
    package.require_checkout()
    tracked = {p.removeprefix('work/ai-service/') for p in package.paths()
               if p.startswith('work/ai-service/')}
    selected = {n for n in tracked if n.startswith(('source/candidates/', 'runtime/python/', 'assets/ai-bridge/'))
                and recipe['selected'](AI / n, AI)}
    with ZipFile(path) as archive:
        members = set(archive.namelist())
        if len(members) != len(archive.namelist()):
            raise ValueError('Duplicate AI runtime member')
        manifest = json.loads(archive.read('PRODUCT_RUNTIME_MANIFEST.json'))
        index = {item['path']: item for item in manifest['files']}
        if len(index) != len(manifest['files']) or members != set(index) | {'PRODUCT_RUNTIME_MANIFEST.json'}:
            raise ValueError('AI runtime manifest membership mismatch')
        changed = []
        for name, item in index.items():
            data = archive.read(name)
            if len(data) != item['bytes'] or hashlib.sha256(data).hexdigest() != item['sha256']:
                raise ValueError('AI runtime content mismatch: ' + name)
            if name in selected and data != (AI / name).read_bytes():
                changed.append(name)
    print(json.dumps(dict(entry=manifest['entry'], tracked=len(tracked), selected=len(selected),
                          runtimeFiles=len(index), changed=sorted(changed),
                          selectedOnly=sorted(selected-index.keys()),
                          runtimeOnly=sorted(index.keys()-selected)), indent=2))


def build_tests():
    run('tests-495/test_build_release_report.py')
    run('tests-495/test_build_validation_tiers.py')


def inputs():
    run('build-tools/verify_buildkit.py')
    run('build-tools/test_feature_relations.py')


def zip_changes(path, root):
    """Compare an extracted source directory to its original ZIP without extracting or staging."""
    originals = {}
    top = None
    # Windows TEMP can use a short name while resolve() returns the long one.
    root = root.resolve()
    path = path.resolve()
    with ZipFile(path) as z:
        for item in z.infolist():
            if item.is_dir():
                continue
            prefix, _, name = item.filename.partition('/')
            if (not prefix or prefix in ('.', '..') or '\\' in item.filename or ':' in item.filename
                    or any(p in ('', '.', '..') for p in name.split('/')) or name in originals):
                raise ValueError('Invalid source ZIP path: ' + item.filename)
            if originals and prefix != top:
                raise ValueError('Expected a single top-level directory')
            top = prefix
            originals[name] = item
        if not {'START_HERE.md', 'work/bf2-native/project.json'} <= originals.keys():
            raise ValueError('Use the original BF2OE source ZIP, not the player package')
        local = {}
        for directory, dirs, names in os.walk(root):
            folder = Path(directory)
            ignored = {'__pycache__', '.git'}
            if folder == root:
                ignored.update(('temp', 'build-logs', 'dist', '.venv'))
            dirs[:] = [n for n in dirs if n not in ignored and not (folder/n).is_symlink()]
            for filename in names:
                entry = folder / filename
                if entry.is_symlink() or filename == '.git':
                    continue
                if entry == path or (entry.suffix.lower() == '.zip' and entry.samefile(path)):
                    continue
                local[entry.relative_to(root).as_posix()] = entry
        modified = [name for name in originals.keys() & local.keys()
                    if local[name].read_bytes() != z.read(originals[name])]
        return dict(modified=sorted(modified), added=sorted(local.keys() - originals.keys()),
                    deleted=sorted(originals.keys() - local.keys()))


def plan(paths, since, original_zip=None):
    layers = {}
    if original_zip:
        layers = zip_changes(original_zip, ROOT)
        paths = sorted(name for group in layers.values() for name in group)
    elif not paths:
        package.require_checkout()
        staged = package.changed('--cached')
        unstaged = package.changed()
        other = package.paths('--others', '--exclude-standard')
        committed = set()
        if since:
            base = package.git('rev-parse', '--verify', '--end-of-options', since + '^{commit}').decode().strip()
            committed = package.changed(base, 'HEAD')
        paths = sorted(committed | staged | unstaged | other)
        layers = dict(committed=sorted(committed), staged=sorted(staged), unstaged=sorted(unstaged),
                      untracked=sorted(other), partiallyStaged=sorted(staged & unstaged))
    manifest = feature_relations.read(ROOT / 'build-tools/feature-relations.json')
    report = feature_relations.impact(manifest, paths)
    groups = ['source'] if paths else []
    for group, prefixes in (
        ('ai', ('tests/bots/', 'work/ai-service/', 'work/ai-parent-integration/', 'build-tools/prepare_ai_inputs.py')),
        ('build', ('build-tools/', 'tests-495/test_build_', 'tests/compatibility/', 'BUILD.cmd', 'VERIFY.cmd',
                   'CHANGELOG.md', 'work/bf2-native/project.json')),
        ('inputs', ('work/bf2-native/', 'work/native/', 'work/resource-pack/', 'build-tools/feature')),
    ):
        if any(p.replace('\\', '/').removeprefix('./').startswith(prefixes) for p in paths):
            groups.append(group)
    print(json.dumps(dict(paths=paths, suggestedGroups=groups, **layers, **report), ensure_ascii=False, indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='group', required=True)
    actions = {
        'source': (source, 'Git checkout: metadata, package contents and negative fixtures'),
        'ai': (ai, 'Offline AI manifest, dynamic imports and session guard'),
        'build': (build_tests, 'Mocked reporting and build tier tests only'),
        'inputs': (inputs, 'After stock input import: preflight and feature relations'),
    }
    for name, (_, help_text) in actions.items():
        commands.add_parser(name, help=help_text)
    compare = commands.add_parser('ai-diff', help='Compare a built AIService.runtime.zip to Git inputs')
    compare.add_argument('archive', type=Path)
    query = commands.add_parser('plan', help='Suggest checks without executing tests')
    query.add_argument('paths', nargs='*', help='Explicit repository-relative paths')
    base = query.add_mutually_exclusive_group()
    base.add_argument('--since', help='Compare working files to this commit instead of HEAD')
    base.add_argument('--original-zip', type=Path, help='Compare an extracted project to the original source ZIP')
    args = parser.parse_args()
    if args.group == 'ai-diff':
        compare_ai(args.archive)
    elif args.group == 'plan':
        if args.paths and (args.since or args.original_zip):
            parser.error('Choose explicit paths, --since or --original-zip')
        plan(args.paths, args.since, args.original_zip)
    else:
        actions[args.group][0]()
        print('PASS', args.group)


if __name__ == '__main__':
    try:
        main()
    except (OSError, KeyError, ValueError, BadZipFile, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
