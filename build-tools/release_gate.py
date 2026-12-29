"""Pair a committed source ZIP, tagged release and full-build report. Never publishes."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from zipfile import BadZipFile, ZipFile

import release_metadata as meta
import source_package as repo

# These are regenerated in an isolated build after the clean input commit is captured.
GENERATED = {
    'diagnostics/u10-layout.json',
    'work/runtime-abi-check.json',
    'work/ai-service/source/candidates/ai-aidll-bridge-20261024/bridge_layout.hpp',
} | {
    'work/bf2-native/' + name + '.json' for name in (
        'ai-enhancement-component', 'current-catalog-definition', 'feature-contracts',
        'hud-product-component', 'lens-mvp-component', 'native-error-wrapper', 'project')}
GUIDES = ('guide.md', 'guide.en.md', 'troubleshooting.md')
BLANK_TEMPLATE = 'weapon-template.ini'
ENGLISH_BLANK_TEMPLATE = 'weapon-template.en.ini'
MANUALS = {
    'HUD宽屏修复说明.md': 'docs/HUD_USER_GUIDE.md',
    'AI性能采样说明.md': 'docs/AI_PERFORMANCE_USER_GUIDE.md',
    'AudioRedux使用说明.html': 'docs/AudioRedux_1.3.0.html',
    '武器动作系统使用说明.html': 'work/bf2-native/Tutorials/weapon-actions.html',
}
DIAGNOSTICS = ('Collect-AIPerformance.ps1', 'AIPerformance.Cpu.ps1', 'AIPerformance.Stacks.ps1',
               'AIPerformance.wprp', 'AIPerformance.Frames.ps1', 'AIPerformance.Collision.ps1',
               'PresentMon-2.3.1-x64.exe', 'PresentMon-LICENSE.txt', 'PresentMon-README.md')
U10 = ('Collect-U10Actions.ps1', 'Summarize-U10Movement.ps1', 'README.md')
LAYOUT = 'diagnostics/u10-layout.json'


def build_start():
    if not (repo.ROOT / '.git').exists() or os.environ.get('BF2OE_PUBLISHED_WEAPON_HELP_DIR'):
        return None
    try:
        commit = repo.git('rev-parse', 'HEAD').decode().strip()
        if not repo.git('status', '--porcelain', '--untracked-files=all'):
            return commit
    except (OSError, subprocess.CalledProcessError):
        pass
    return None


def build_finish(commit):
    if not commit:
        return None
    try:
        if (repo.git('rev-parse', 'HEAD').decode().strip() == commit
                and not (repo.changed(commit) - GENERATED)
                and not repo.paths('--others', '--exclude-standard')):
            return commit
    except (OSError, subprocess.CalledProcessError):
        pass
    return None


def offline_guide(text):
    links = {'../HUD_USER_GUIDE.md': 'HUD宽屏修复说明.md',
             '../AI_PERFORMANCE_USER_GUIDE.md': 'AI性能采样说明.md',
             '../../README.md': '使用说明.txt', '../../README.en.md': '使用说明.txt'}
    def replace(m):
        label, path = m.groups()
        if path in links:
            return '[' + label + '](' + links[path] + ')'
        return label if path.startswith('../') else m.group()
    return re.sub(r'\[([^\]]+)\]\(([^)]+)\)', replace, text)


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def check_report(report, revision, commit, label=None):
    label = revision if label is None else label
    prefix = 'BF2OE_' + label
    if not commit or (report.get('buildRound'), report.get('outputSubdirectory'),
                      report.get('sourceCommit')) != (label, prefix, commit):
        raise ValueError('Build revision or clean source commit differs from the release')
    check_components(report)


def check_components(report):
    profile = report.get('validationProfile')
    if profile not in ('core', 'full') or report.get('status') != 'COMPILED_' + profile.upper() + '_CHECKS_PASSED_GAMEPLAY_PENDING':
        raise ValueError('A successful full product build is required')
    passed, skipped = report['passedChecks'], report['skippedChecks']
    if not isinstance(passed, list) or not isinstance(skipped, list) or not all(
            isinstance(name, str) and name.strip() for name in passed + skipped):
        raise ValueError('Invalid validation results')
    if len(set(passed + skipped)) != len(passed) + len(skipped):
        raise ValueError('Duplicate or contradictory validation results')
    required = {'source-preflight-and-settings-projection', 'host-compile', 'embedded-content-and-final-package'}
    if not required.issubset(passed) or (profile == 'full' and skipped):
        raise ValueError('Incomplete validation results')
    for key, (field, steps) in meta.COMPONENT_BUILD_STEPS.items():
        component = report['componentSources'][key]
        if component['source'] != 'built':
            raise ValueError('Reused component: ' + key)
        if (component.get('producer') != steps[0] or steps[0] not in passed
                or component.get('sha256') != report.get(field)
                or not re.fullmatch('[0-9a-f]{64}', report.get(field, ''))):
            raise ValueError('Inconsistent producer or hash: ' + key)


def player_inputs(source):
    """Derive static player files from the already verified source ZIP."""
    members = {p.split('/', 1)[1]: p for p in source.namelist() if not p.endswith('/')}
    def read(name):
        if name not in members:
            raise ValueError('Missing packaging input: ' + name)
        return source.read(members[name])
    files = {name: read(path) for name, path in MANUALS.items()}
    files['ProfileTemplates/README.md'] = read('ProfileTemplates/README.md').replace(
        b'../work/bf2-native/Tutorials/weapon-actions.html', '../武器动作系统使用说明.html'.encode())
    for name in (BLANK_TEMPLATE, ENGLISH_BLANK_TEMPLATE):
        path = 'ProfileTemplates/' + name
        files[path] = read(path)
    for name in members:
        if name.startswith(('ProfileTemplates/WeaponOverlay/', 'diagnostics/AudioRedux/', 'licenses/AudioRedux/')):
            files[name] = read(name)
    for name in DIAGNOSTICS + U10:
        files['diagnostics/' + name] = read('diagnostics/' + name)
    for name in GUIDES:
        text = read('docs/user/' + name).decode('utf-8-sig').replace('\r\n', '\n')
        files[name] = offline_guide(text).encode()
    return files


def check_player(path, report, revision, commit, notes, inputs, label=None):
    label = revision if label is None else label
    prefix = 'BF2OE_' + label
    if path.name != prefix + '_Full.zip' or digest(path) != report['zipSha256']:
        raise ValueError('Full ZIP name or checksum mismatch')
    with ZipFile(path) as z:
        seen = set()
        for item in z.infolist():
            root, _, name = item.filename.partition('/')
            if (root != prefix or not name or name.casefold() in seen or '\\' in name or ':' in name
                    or any(part in ('', '.', '..') for part in name.split('/'))
                    or (item.external_attr >> 16) & 0o170000 == 0o120000):
                raise ValueError('Invalid player archive member: ' + item.filename)
            seen.add(name.casefold())
            if (name.lower().endswith(('.log', '.dmp', '.tmp', '.bak', '.pdb', '.zip', '.obj', '.lib'))
                    or any(p.casefold() in ('temp', 'logs', 'build-logs', '.git') for p in name.split('/'))):
                raise ValueError('Local diagnostics or build output: ' + name)
        actual = {i.filename.split('/', 1)[1] for i in z.infolist()}
        expected = set(inputs) | {prefix + '.exe', 'BF2OE.ProfileCheck.exe', '使用说明.txt',
                                  'BUILD-INFO.json', '更新说明.md', LAYOUT}
        if actual != expected:
            raise ValueError(f'Player files differ: missing {sorted(expected-actual)}, extra {sorted(actual-expected)}')
        def read(name):
            return z.read(prefix + '/' + name)
        if json.loads(read('BUILD-INFO.json')) != dict(round=label, sourceCommit=commit):
            raise ValueError('Player build identity mismatch')
        if hashlib.sha256(read(prefix + '.exe')).hexdigest() != report['hostSha256']:
            raise ValueError('Player EXE mismatch')
        if read('更新说明.md').decode('utf-8-sig').replace('\r\n', '\n') != notes:
            raise ValueError('Player notes differ from CHANGELOG.md')
        if hashlib.sha256(read('BF2OE.ProfileCheck.exe')).hexdigest() != report['profileCheckSha256']:
            raise ValueError('Profile checker mismatch')
        if json.loads(read(LAYOUT))['nativeSHA256'] != report['nativeSha256']:
            raise ValueError('Diagnostic layout does not match native template')
        if read('使用说明.txt').decode('utf-8-sig').partition('\n')[0].strip() != 'BF2OE ' + label:
            raise ValueError('Player instructions revision mismatch')
        for name, body in inputs.items():
            content = read(name)
            if name in GUIDES:
                content = content.replace(b'\r\n', b'\n')
            if content != body:
                raise ValueError('Player input differs from source: ' + name)
        if z.testzip():
            raise ValueError('Player ZIP CRC failure')


def identity(tag):
    repo.require_checkout()
    commit = repo.git('rev-parse', 'HEAD').decode().strip()
    project = json.loads(repo.git('show', commit + ':' + meta.PROJECT))
    revision = meta.round_name(project)
    label = meta.build_label(project)
    if tag and int(revision[1:]) <= 166:
        raise ValueError('R166 and earlier were already delivered before release provenance was introduced')
    if tag and (tag != revision or repo.git('rev-parse', '--verify', 'refs/tags/' + tag + '^{commit}').decode().strip() != commit):
        raise ValueError('Tag must match both the R number and HEAD')
    notes = meta.player_notes(repo.git('show', commit + ':CHANGELOG.md').decode('utf-8-sig'), revision, label)
    return revision, label, commit, notes


def check_embedded_build(exe, report, revision, project):
    # Import only on Windows when checking a real clean build. CI rehearses without PE dependencies.
    from verify_embedded import embedded
    resources = embedded(exe)
    identity = json.loads(resources['build-identity'])
    if (identity['CandidateRevision'] != meta.build_label(project) or identity['RuntimeSHA256'] != report['nativeSha256']
            or identity['ConfigVersion'] != project['NativeConfigVersion']
            or identity['ConfigBytes'] != project['NativeConfigBytes']):
        raise ValueError('Embedded native identity mismatch')
    for member, field in [('BF2OE.HudCorrective.dll', 'hudDllSha256'),
                          ('BF2OE.HudCorrectiveLoader.exe', 'hudLoaderSha256'),
                          ('BF2OE.LensMVP.dll', 'lensSha256'),
                          ('AIService.runtime.zip', 'aiServiceArchiveSHA256'),
                          ('BF2OE.ProfileCheck.exe', 'profileCheckSha256')]:
        if hashlib.sha256(resources[member]).hexdigest() != report[field]:
            raise ValueError('Embedded component mismatch: ' + member)


def prepare(args, revision, commit, notes, label=None):
    label = revision if label is None else label
    public_checkout = 'PUBLIC_BUILD.md' in repo.tree(commit)
    exe = getattr(args, 'exe', None)
    rehearsal = getattr(args, 'source_check_only', False)
    if public_checkout:
        if (args.player and not exe) or (rehearsal and (exe or args.report or args.player)):
            raise ValueError('Unexpected public release inputs')
        if not rehearsal:
            if not exe or not args.report:
                raise ValueError('Public release requires --exe and --report')
            report = json.loads(args.report.read_bytes().decode('utf-8-sig'))
            if report.get('sourceCommit') or args.player:
                check_report(report, revision, commit, label)
                if not args.player:
                    raise ValueError('Clean release requires --player for local verification')
            else:
                check_components(report)
            prefix = 'BF2OE_' + label
            project = json.loads(repo.git('show', commit + ':' + meta.PROJECT))
            if (report['buildRound'] != label or report['outputSubdirectory'] != prefix
                    or (not args.player and report['nativeSha256'] != project['NativeSHA256'])
                    or exe.name != prefix + '.exe' or digest(exe) != report['hostSha256']):
                raise ValueError('Executable or build identity mismatch')
    else:
        if exe or rehearsal:
            raise ValueError('Public options require the public checkout')
        if not args.player or not args.report:
            raise ValueError('Use the public source-only checkout for source releases')
        report = json.loads(args.report.read_bytes())
        check_report(report, revision, commit, label)
    if args.source.name != 'BF2OE_' + label + '_Source.zip':
        raise ValueError('Source ZIP name mismatch')
    with ZipFile(args.source) as z:
        if z.comment != commit.encode() or not all(n.startswith('BF2OE_' + label + '/') for n in z.namelist()):
            raise ValueError('Source ZIP commit or root mismatch')
    repo.verify(args.source, commit)
    if public_checkout:
        if args.player:
            # The clean compiler regenerates project.json and the layout after HEAD is captured.
            # Match the installed bytes to the build receipt, EXE and local Full ZIP.
            with ZipFile(args.source) as source:
                check_player(args.player, report, revision, commit, notes, player_inputs(source), label)
            check_embedded_build(exe, report, revision, project)
        assets = (args.source,) if rehearsal else (exe, args.source)
        body = notes.split('## 此前版本', 1)[0].partition('## 本版改动')[2].strip() + '\n'
        if not body.strip():
            raise ValueError('Missing current changelog section')
        if not rehearsal:
            download = f'https://github.com/CrazyDaifu/BF2OE/releases/download/{revision}'
            body = (f'**Windows · BF2 1.5 B420 x86 · 单人游戏 / Single-player**\n\n'
                    f'- [玩家 / Players · {exe.name}]({download}/{exe.name})\n'
                    f'- [完整工程 / Standalone project · {args.source.name}]({download}/{args.source.name})\n\n'
                    '首次启动默认中文。右上角切换语言，重启后沿用上次选择。\n\n'
                    'Select **English** in the upper-right corner on first launch. The app remembers your choice.\n\n'
                    '解压工程后运行 `SETUP_AND_BUILD.cmd`。构建只需 Windows C++ 工具链。\n\n'
                    'Extract the kit and run `SETUP_AND_BUILD.cmd` with the Windows C++ toolchain. '
                    'No game or Python installation is needed to build.\n\n' + body)
    else:
        with ZipFile(args.source) as source:
            check_player(args.player, report, revision, commit, notes, player_inputs(source), label)
        assets = (args.player, args.source)
        skipped = '、'.join(report['skippedChecks']) or '无'
        body = notes.split('## 此前版本', 1)[0].rstrip()
        body += (f"\n\n提交 {commit}。通过 {len(report['passedChecks'])} 项构建检查，"
                 f"未运行项目为 {skipped}。构建检查不包含游戏内表现。\n")
    checksums = ''.join(digest(p) + '  ' + p.name + '\n' for p in assets)
    args.out.mkdir(parents=True, exist_ok=False)
    destination = args.out
    if public_checkout and not rehearsal:
        destination = args.out / 'assets'
        destination.mkdir()
        body += '\n## SHA-256\n\n```text\n' + checksums + '```\n'
    else:
        # Local CI rehearsal and internal package verification only.
        (args.out / 'SHA256SUMS.txt').write_text(checksums, encoding='utf8', newline='\n')
    for p in assets:
        copy = destination / p.name
        shutil.copyfile(p, copy)
        if digest(copy) + '  ' + p.name + '\n' not in checksums:
            raise ValueError('File changed during staging: ' + p.name)
    (args.out / 'RELEASE.md').write_text(body, encoding='utf8', newline='\n')
    print('Local release files:', args.out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tag', help='Require a local tag matching the revision and commit')
    parser.add_argument('--source-check-only', action='store_true')
    for name in ('source', 'player', 'report', 'out', 'exe'):
        parser.add_argument('--' + name, type=Path)
    args = parser.parse_args()
    assets = (args.source, args.player, args.report, args.out, args.exe, args.source_check_only)
    if any(assets) and not (args.source and args.out and args.tag):
        parser.error('Preparing attachments requires --tag --source --out')
    revision, label, commit, notes = identity(args.tag)
    print('Source identity:', revision, label, commit, 'tag checked' if args.tag else 'tag not checked')
    if args.out:
        prepare(args, revision, commit, notes, label)
    else:
        print('No player package or build result checked.')


if __name__ == '__main__':
    try:
        main()
    except (ValueError, KeyError, OSError, BadZipFile, subprocess.CalledProcessError) as exc:
        raise SystemExit('Release check failed: ' + str(exc))
