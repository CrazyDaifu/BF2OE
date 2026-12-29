"""Shared player notes and source-only release metadata. No compiler or game."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STATE = 'docs/github-development/current-state.md'
PROJECT = 'work/bf2-native/project.json'
RAW_SHADERS = {'GPUMaskZoomPS', 'GPUMaskZoomLivePS', 'GPUMaskZoomSeedPS', 'GPUMaskZoomTransitionPS'}
BUILD_TARGET = re.compile(r'BF2OE_(R[1-9][0-9]*)(S[1-9][0-9]*)?')


COMPONENT_BUILD_STEPS = {
    'host': ('hostSha256', ('host-compile',)),
    'nativeRuntime': ('nativeSha256', ('native-compile-and-runtime-abi', 'native carrier and HUD component build')),
    'hudDll': ('hudDllSha256', ('native-compile-and-runtime-abi', 'native carrier and HUD component build')),
    'hudLoader': ('hudLoaderSha256', ('native-compile-and-runtime-abi', 'native carrier and HUD component build')),
    'lens': ('lensSha256', ('lens-shaders-and-dll-compile',)),
    'aiRuntime': ('aiServiceArchiveSHA256', ('same-build-ai-service-compile-and-resource-closure', 'AI runtime preparation')),
}


def build_target(project):
    """Return (release round, full build label) from the output directory name."""
    match = BUILD_TARGET.fullmatch(project.get('BuildOutputSubdirectory') or '')
    if not match:
        raise ValueError('Expected BF2OE_R<number> or BF2OE_R<number>S<number> in project.json')
    round_name = match[1]
    return round_name, round_name + (match[2] or '')


def round_name(project):
    """Release round used by CHANGELOG.md sections and Git tags."""
    return build_target(project)[0]


def build_label(project):
    """Visible build identity: R180 for original builds, R180S1 for feature builds."""
    return build_target(project)[1]


def player_notes(changelog, revision, label=None):
    label = revision if label is None else label
    if not re.fullmatch(re.escape(revision) + r'(?:S[1-9][0-9]*)?', label):
        raise ValueError('Build label does not match release round ' + revision)
    sections = re.split(r'^## ', changelog.replace('\r\n', '\n'), flags=re.M)[1:]
    if not sections or sections[0].partition('\n')[0].strip() != revision:
        raise ValueError(f'CHANGELOG.md must start with ## {revision}')
    numbers = [int(match[1]) for part in sections
               if (match := re.fullmatch(r'R([1-9][0-9]*)', part.partition('\n')[0].strip()))]
    if any(a <= b for a, b in zip(numbers, numbers[1:])):
        raise ValueError('Duplicate or out-of-order R number in CHANGELOG.md')
    current = sections[0].partition('\n')[2].strip()
    if not current:
        raise ValueError('Empty release notes for ' + revision)
    previous = '\n\n'.join('### ' + part.strip() for part in sections[1:])
    return (f'# BF2OE {label}\n\n## 本版改动\n\n{current}\n\n'
            f'## 此前版本\n\n{previous}\n\n'
            f'本包对应 BF2OE_{label}。实际构建检查、复用组件和产物身份见构建结果及校验报告。\n')


def shaders(read):
    recipe = read('build-tools/build.py').decode('utf-8-sig')
    rows = re.findall(r"\('([^']+\.hlsl)', '([^']+\.hpp)', '([^']+)'\)", recipe)
    if not rows or not RAW_SHADERS <= {symbol for _, _, symbol in rows}:
        raise ValueError('Check compile_lens_shaders recipe')
    return [(s, h) for s, h, _ in rows] + [
        (s, h.replace('.hpp', '_raw.hpp')) for s, h, symbol in rows if symbol in RAW_SHADERS]


def render(read):
    project = json.loads(read(PROJECT))
    revision = round_name(project)
    label = build_label(project)
    player_notes(read('CHANGELOG.md').decode('utf-8-sig'), revision, label)
    registry = json.loads(read('work/bf2-native/settings-registry.json'))
    abi = json.loads(read('work/bf2-native/native-config-generated.json'))
    for key in ('ConfigVersion', 'ConfigWords', 'ConfigBytes'):
        if project['Native' + key] != abi[key]:
            raise ValueError('project.json disagrees with generated ABI: ' + key)
    if project['SettingsSemanticsVersion'] != registry['settingsSemanticsVersion']:
        raise ValueError('Settings semantics mismatch')
    recipes = shaders(read)
    base = project['BuildOutputSubdirectory']
    title = 'R168 · 中英双语版 / English & Chinese' if revision == 'R168' else revision
    kit = base + ('_Standalone_Hotfix.zip' if revision == 'R168' else '_Source.zip')
    return f"""# BF2OE {label} 开发基线

本页由 [release_metadata.py](../../build-tools/release_metadata.py) 生成。修改配置后运行 `python -X utf8 -B build-tools/source_package.py sync`。

| 项目 | 当前值 |
| --- | --- |
| 构建标识（窗口、测试回执及构建报告） | {label} |
| CHANGELOG 轮次及 Git 标签 | {revision} |
| Release 标题 | {title} |
| Release 附件 | {base}.exe、{kit} |
| 玩家包（仅本地构建） | dist/{base}/{base}_Full.zip |
| 包内程序 | {base}/{base}.exe |
| 本地导出文件 | {base}_Source.zip |
| 内部 ProgramVersion | {project['ProgramVersion']} |
| 设置语义版本 | {registry['settingsSemanticsVersion']} |
| 持久键 | {registry['counts']['persistedCanonicalKeys']} |
| 原生配置 | CV{abi['ConfigVersion']}，{abi['ConfigWords']} DWORD，{abi['ConfigBytes']} 字节 |
| Lens 着色器 | {len(set(s for s, _ in recipes))} 份 HLSL 输入，{len(recipes)} 个生成头（含 {len(RAW_SHADERS)} 个原始区域变体） |

[更新内容](../../CHANGELOG.md) · [功能索引](feature-overview.md) · [设置对照](settings-map.md) · [发版流程](package-checklist.md)

表中名称由配置推导。提交号和实际验证结果见归档时生成的外部记录。
"""


def check(read):
    if read(STATE).decode('utf-8-sig').replace('\r\n', '\n') != render(read):
        raise ValueError('Stale current-state.md: run build-tools/source_package.py sync')
