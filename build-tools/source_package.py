"""Maintain BF2OE source metadata and export a verified, immutable Git snapshot."""
import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import subprocess
import tempfile
from zipfile import BadZipFile, ZipFile

import generate_settings_map
import release_metadata as meta
import verify_source_zip as verifier

ROOT = meta.ROOT


def git(*args):
    return subprocess.check_output(['git', *args], cwd=ROOT)


def paths(*args):
    return set(git('ls-files', '-z', *args).decode().split('\0')) - {''}


def require_checkout():
    if not (ROOT / '.git').exists():
        raise ValueError('No Git checkout here. For a downloaded ZIP see GITHUB.md. '
                         'Do not initialize or push the extracted directory.')
    if git('rev-parse', '--show-prefix').strip():
        raise ValueError('This source directory is inside another Git repository. Use a separate checkout.')


def changed(*args):
    data = git('diff', '--no-renames', '--name-only', '-z', *args, '--')
    return set(data.decode().split('\0')) - {''}


def read(name):
    return (ROOT / name).read_bytes()


def sync():
    outputs = {meta.STATE: meta.render(read), generate_settings_map.OUTPUT: generate_settings_map.render(read)}
    for name, data in outputs.items():
        path = ROOT / name
        if not path.exists() or path.read_text(encoding='utf-8-sig') != data:
            path.write_text(data, encoding='utf-8', newline='\n')
            print('Updated', name)


def check_index():
    # Snapshot the index, including partially staged files, without a commit or checkout.
    require_checkout()
    oid = git('write-tree').decode().strip()
    raw = git('archive', '--format=zip', '--prefix=source/', oid)
    with ZipFile(BytesIO(raw)) as archive:
        verifier.audit(archive, tree(oid))
    print('Index checked:', oid)


def check():
    require_checkout()
    tracked = paths()
    other = paths('--others', '--exclude-standard')
    pending = sorted(f for f in other if not f.lower().endswith('.md'))
    if other:
        print('Untracked, excluded from Git archive:', *sorted(other), sep='\n  ')
    if pending:
        raise ValueError('Review untracked inputs before export: ' + ', '.join(pending))
    for name in tracked:
        verifier.check_name(name)
        if not (ROOT / name).is_file():
            raise ValueError('Missing tracked file: ' + name)
    links = verifier.check_contents(tracked, read)
    print(f'Working sources OK: {len(tracked)} files, {links} local links')
    if changed('--cached') and changed():
        check_index()


def tree(commit):
    result = {}
    for row in git('ls-tree', '-rz', commit).split(b'\0'):
        if row:
            info, name = row.decode().split('\t', 1)
            mode, kind, oid = info.split()
            if kind != 'blob' or mode not in ('100644', '100755'):
                raise ValueError('Expected regular source file: ' + name)
            result[name] = oid
    return result


def verify(path, commit):
    with ZipFile(path) as archive:
        return verifier.audit(archive, tree(commit))


def export(directory):
    commit = git('rev-parse', 'HEAD').decode().strip()
    check()
    if (git('status', '--porcelain', '--untracked-files=no')
            or git('rev-parse', 'HEAD').decode().strip() != commit):
        raise ValueError('Commit tracked changes before exporting HEAD')
    project = json.loads(git('show', commit + ':' + meta.PROJECT))
    revision = meta.round_name(project)
    label = meta.build_label(project)
    prefix = project['BuildOutputSubdirectory']
    target = directory / (prefix + '_Source.zip')
    receipt = target.with_suffix('.json')
    directory.mkdir(parents=True, exist_ok=True)
    if target.exists() or receipt.exists():
        raise FileExistsError('Archive or receipt already exists: ' + str(target))
    # Publish only after checking every Git blob.
    with tempfile.TemporaryDirectory(prefix='bf2oe-source-') as work:
        path = Path(work) / target.name
        git('archive', '--format=zip', '--prefix=' + prefix + '/', '-o', str(path), commit)
        with ZipFile(path) as archive:
            if archive.comment.decode() != commit:
                raise ValueError('Archive commit mismatch')
            stats = verifier.audit(archive, tree(commit))
        data = path.read_bytes()
        record = dict(round=revision, buildLabel=label, sourceCommit=commit, file=target.name,
                      sha256=hashlib.sha256(data).hexdigest(), **stats)
        with target.open('xb') as out:
            out.write(data)
        with receipt.open('x', encoding='utf-8') as out:
            json.dump(record, out, indent=2)
            out.write('\n')
        print(target, record['sha256'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('sync', help='Refresh current-state.md and settings-map.md')
    commands.add_parser('check', help='Check working sources and any separate staged version').add_argument(
        '--staged', action='store_true', help='Only check the tree prepared for the next commit')
    commands.add_parser('export', help='Export clean HEAD').add_argument(
        '--output-dir', type=Path, default=ROOT.parent)
    verify_cmd = commands.add_parser('verify', help='Compare ZIP contents to a Git commit')
    verify_cmd.add_argument('zip', type=Path)
    verify_cmd.add_argument('--commit', default='HEAD')
    args = parser.parse_args()
    if args.command == 'sync':
        sync()
    elif args.command == 'check':
        if args.staged:
            check_index()
        else:
            check()
    elif args.command == 'export':
        export(args.output_dir.resolve())
    else:
        verify(args.zip, git('rev-parse', '--verify', '--end-of-options',
                             args.commit + '^{commit}').decode().strip())


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, BadZipFile, subprocess.CalledProcessError) as error:
        raise SystemExit('Source package check failed: ' + str(error))
