"""Compare branches offline. Fetch/apply only the configured upstream on explicit request."""
import argparse
import json
import subprocess

import source_package as repo


def head(ref):
    return repo.git('rev-parse', '--verify', '--end-of-options', ref + '^{commit}').decode().strip()


def current_branch():
    branch = repo.git('rev-parse', '--abbrev-ref', 'HEAD').decode().strip()
    if branch == 'HEAD':
        raise ValueError('当前为分离 HEAD。请指定要比较的提交，更新时先切回本地分支。')
    return branch


def upstream(fetch):
    branch = current_branch()
    info = repo.git('for-each-ref', '--format=%(refname)%00%(upstream)%00%(upstream:remotename)',
                    'refs/heads/' + branch).decode()
    for row in info.splitlines():
        ref, tracking, remote = row.split('\0')
        if ref == 'refs/heads/' + branch and tracking and remote:
            if fetch and remote != '.':
                subprocess.run(['git', 'fetch', '--quiet', '--no-tags', '--no-recurse-submodules', '--', remote],
                               cwd=repo.ROOT, check=True)
            return tracking
    if not fetch:
        return None
    raise ValueError(f'{branch} 没有配置上游。可用 UPDATE.cmd 分支名或提交号 做本地比较。')


def review(target):
    before, after = head('HEAD'), head(target)
    bases = repo.git('merge-base', '--all', before, after).decode().splitlines()
    if len(bases) != 1:
        raise ValueError('没有唯一共同基线，请人工核对分支历史。')
    base = bases[0]
    incoming = repo.changed(base, after)
    local = repo.changed(base, before)
    staged, unstaged = repo.changed('--cached'), repo.changed()
    tracked = repo.paths()
    # Include ignored local outputs if an incoming commit starts tracking their path.
    others = {p for p in incoming - tracked if (repo.ROOT / p).exists() or (repo.ROOT / p).is_symlink()}
    if before == after:
        state = 'current'
    elif base == after:
        state = 'ahead'
    elif base == before:
        state = 'fast-forward'
    else:
        state = 'diverged'
    return dict(target=target, state=state, head=before, incomingCommit=after, mergeBase=base,
                incoming=sorted(incoming), localCommitsChanged=sorted(local),
                staged=sorted(staged), unstaged=sorted(unstaged),
                overlaps=sorted(incoming & (local | staged | unstaged | others)))


def apply(report):
    if report['state'] in ('ahead', 'current'):
        return
    if report['state'] != 'fast-forward':
        raise ValueError('分支已分叉，保留双方提交。请由主会话整合。')
    if report['staged'] or report['unstaged'] or report['overlaps']:
        raise ValueError('有本地改动或路径重叠，已保留现场。')
    if head('HEAD') != report['head'] or repo.git('status', '--porcelain', '--untracked-files=no'):
        raise ValueError('检查期间本地状态已变化，请重新核对。')
    subprocess.run(['git', 'merge', '--quiet', '--ff-only', '--no-autostash', '--no-overwrite-ignore',
                    report['incomingCommit']], cwd=repo.ROOT, check=True)
    print('更新完成。查看建议测试：python -X utf8 -B build-tools/check_development.py plan --since',
          report['head'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('ref', nargs='?', help='Local branch, tag or commit for offline comparison')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--fetch', action='store_true', help='Fetch configured upstream and preview')
    mode.add_argument('--apply', action='store_true', help='Fetch and fast-forward configured upstream only')
    args = parser.parse_args()
    if args.ref and (args.fetch or args.apply):
        parser.error('An explicit ref is for offline comparison only.')
    repo.require_checkout()
    branch = current_branch() if args.apply else None
    target = args.ref or upstream(args.fetch or args.apply)
    if not target:
        print('当前分支未配置上游，列出本地工作树。指定分支名或提交号可比较差异。')
        print(repo.git('worktree', 'list').decode(), end='')
        return
    report = review(target)
    print(json.dumps(report, ensure_ascii=False, indent=2), flush=True)
    if args.apply:
        if current_branch() != branch or upstream(False) != target:
            raise ValueError('检查期间分支或上游已变化，请重新核对。')
        apply(report)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))
