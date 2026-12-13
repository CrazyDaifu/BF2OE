"""Review committed paths without printing matching data. No push or tag operations."""
import argparse
import os
import tempfile
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys

import source_package as repo

PERSONAL = re.compile(rb'(?i)(?:[a-z]:[\\/]+users[\\/]+|/(?:home|Users)/)[^\\/\s]+[\\/]')
TOKEN = re.compile(rb'github_pat_[A-Za-z0-9_]{45,}|gh[pousr]_[A-Za-z0-9]{35,}|'
                   rb'-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----|'
                   rb'AKIA[0-9A-Z]{16}|sk-proj-[A-Za-z0-9_-]{40,}')
PRIVATE = re.compile(r'(?i)(?:^|/)(?:\.env(?:\..+)?|id_rsa|id_ed25519|[^/]+\.(?:key|pfx|p12|dmp|log))$')


def issues(name, data):
    if PRIVATE.search(name):
        yield 'private file'
    if TOKEN.search(data):
        yield 'credential pattern'
    if PERSONAL.search(data):
        upstream = name.startswith('work/ai-service/runtime/python/')
        expected = name.endswith(('/Lib/ntpath.py', '/Lib/venv/scripts/common/Activate.ps1'))
        if upstream and (expected or name.lower().endswith(('.pyd', '.dll', '.exe'))):
            yield 'bundled Python build/example path'
        else:
            yield 'user path'


def scan(commit, history=False):
    objects = {}
    if history:
        if repo.git('rev-parse', '--is-shallow-repository').strip() == b'true':
            raise ValueError('Fetch full history before scanning ancestors')
        for row in repo.git('rev-list', '--objects', commit).splitlines():
            oid, _, path = row.partition(b' ')
            objects[oid.decode()] = path.decode()
    else:
        for name, oid in repo.tree(commit).items():
            if PRIVATE.search(name):
                raise ValueError('Private file: ' + name)
            objects[oid] = name
    counts = Counter()
    # Stream one object at a time, never import files from the tree.
    with subprocess.Popen(['git', 'cat-file', '--batch'], cwd=repo.ROOT,
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        for oid, name in objects.items():
            proc.stdin.write(oid.encode() + b'\n')
            proc.stdin.flush()
            _, kind, size = proc.stdout.readline().split()
            data = proc.stdout.read(int(size))
            if proc.stdout.read(1) != b'\n':
                raise ValueError('Truncated Git object')
            if kind not in (b'blob', b'commit'):
                continue
            for issue in issues(name, data):
                counts[issue] += 1
                if not issue.startswith('bundled Python'):
                    print(issue, oid[:10], name or '(commit)')
        proc.stdin.close()
        if proc.wait():
            raise ValueError('Git object scan failed')
    print('Scanned', commit, 'including ancestors' if history else 'tree only', dict(counts))
    if any(not reason.startswith('bundled Python') for reason in counts):
        raise ValueError('Review the indicated paths before sharing this history')


def snapshot(destination, commit):
    """Copy only the approved tree into a fresh, independent bare repository."""
    if destination.is_relative_to(repo.ROOT):
        raise ValueError('Select an empty destination outside this checkout')
    if repo.git('status', '--porcelain', '--untracked-files=no'):
        raise ValueError('Commit your changes first')
    repo.check()
    # Use a separate index so neither the development tree nor its staged files change.
    files = repo.tree(commit)
    omitted = {n for n in files if repo.verifier.external_input(n)}
    with tempfile.TemporaryDirectory(prefix='bf2oe-index-') as folder:
        env = dict(os.environ, GIT_INDEX_FILE=str(Path(folder) / 'index'))
        def index(*args, data=None):
            return subprocess.check_output(['git', *args], cwd=repo.ROOT, env=env, input=data).strip()
        index('read-tree', commit)
        if omitted:
            index('update-index', '--force-remove', '-z', '--stdin',
                  data=b''.join(n.encode() + b'\0' for n in sorted(omitted)))
        note = '源码和项目素材。另备文件见[构建说明](docs/github-development/build-and-recovery.md)。\n'
        oid = index('hash-object', '-w', '--stdin', data=note.encode())
        index('update-index', '--add', '--cacheinfo', '100644,' + oid.decode() + ',SOURCE_ONLY.md')
        tree = index('write-tree')
    selected = repo.tree(tree.decode())
    if set(selected) != (set(files) - omitted) | {'SOURCE_ONLY.md'}:
        raise ValueError('Unexpected source selection')
    repo.verifier.check_contents(selected, lambda n: repo.git('show', tree.decode()+':'+n)
                                 if n == 'SOURCE_ONLY.md' else repo.read(n))
    print('Source only:', len(selected), 'files, omitted', len(omitted))
    pack = subprocess.check_output(['git', 'pack-objects', '--stdout', '--revs'],
                                   cwd=repo.ROOT, input=tree + b'\n')
    destination.mkdir(parents=True, exist_ok=False)

    def git(*args, data=None):
        return subprocess.check_output(['git', *args], input=data, cwd=destination).strip()

    git('init', '--bare', '-b', 'main', '-q')
    git('index-pack', '--stdin', data=pack)
    initial = git('-c', 'user.name=BF2OE', '-c', 'user.email=bf2oe@local.invalid',
                  'commit-tree', tree.decode(), '-m', 'BF2OE initial public source snapshot').decode()
    git('update-ref', 'refs/heads/main', initial)
    if git('rev-parse', 'HEAD^{tree}') != tree or git('rev-list', '--count', 'HEAD') != b'1':
        raise ValueError('Public tree verification failed')
    if git('fsck', '--full', '--no-reflogs', '--unreachable'):
        raise ValueError('Unexpected public history objects')
    print('Local bare repository:', destination, initial, 'tree:', tree.decode())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--history', action='store_true', help='Inspect all ancestors of HEAD')
    mode.add_argument('--snapshot', type=Path, help='Create a first-publication bare repository once')
    args = parser.parse_args()
    repo.require_checkout()
    commit = repo.git('rev-parse', 'HEAD').decode().strip()
    scan(commit, args.history)
    if args.snapshot:
        snapshot(args.snapshot.resolve(), commit)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
