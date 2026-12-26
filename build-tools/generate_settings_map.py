"""Generate or check the cross-reference for features, saved keys and the current native ABI."""
import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOCS = 'docs/github-development/'
HOST = 'work/bf2-native/'
OUTPUT = DOCS + 'settings-map.md'


def render(read):
    def load(name):
        return json.loads(read(HOST + name + '.json'))
    registry = load('settings-registry')
    contracts = load('feature-contracts')
    abi = load('native-config-generated')
    predicates = registry['featurePredicates']
    modules = set(contracts['FeatureIds'])
    fixed = {item['key']: item['value'] for item in registry['fixedFeaturePolicy']['fields']}
    fields = [f for f in registry['fields'] if f['persist']]
    by_key = {f['stableKey']: f for f in fields}
    if len(fields) != len(by_key) or len(fields) != registry['counts']['persistedCanonicalKeys']:
        raise ValueError('Duplicate key or registry count drift')
    if modules != {row['Id'] for row in load('current-catalog-definition')['Modules']}:
        raise ValueError('Catalog and contract module IDs differ')
    predicate_only = {'smoke', 'generic-holster'}
    if 'game-observation.debug-hotkeys.enabled' in by_key:
        predicate_only.add('debug-hotkeys')
    if set(predicates) != modules | predicate_only:
        raise ValueError('Review predicate-only features')
    for filename in ('feature-overview.md', 'feature-routes.md'):
        text = read(DOCS + filename).decode('utf-8-sig')
        labels = ' '.join(line.split('|')[1] for line in text.splitlines() if line.startswith('|'))
        missing = set(predicates) - set(re.findall(r'`([a-z0-9-]+)`', labels))
        if missing:
            raise ValueError(f'{filename}: missing {sorted(missing)}')
    for key, value in fixed.items():
        if by_key[key]['default'] != value:
            raise ValueError('Fixed setting conflicts with default: ' + key)
    version = registry['runtimeAbi']['configVersion']
    relations = json.loads(read('build-tools/feature-relations.json'))
    interface = f"registry-v{registry['registryVersion']}/internal-cv{version}"
    for node in relations['nodes']:
        for entry in [node, *node['requires']]:
            if entry['id'] == 'settings' and entry['interface'] != interface:
                raise ValueError('Stale settings interface: ' + entry['interface'])
    if not version == abi['ConfigVersion'] == contracts['ConfigVersion']:
        raise ValueError('ABI version mismatch')
    lines = [
        '# 设置与原生写入对照', '',
        '从 [技术路线](feature-routes.md) 选功能，再用稳定键或 C# 属性搜索本页。生成源为 [设置注册表](../../work/bf2-native/settings-registry.json) 和 [功能合同](../../work/bf2-native/feature-contracts.json)。',
        '', f"共 {len(predicates)} 个启用条件，{len(modules)} 个目录模块，{len(fields)} 个持久键，{len(fixed)} 个固定键。原生配置 CV{version}，偏移单位为字节。", '',
        '## 功能如何启用', '',
        '条件按注册表原值表示。固定项会归一化。实际行为还取决于父项、互斥模式、当前对象和资源。写入组按合同 Owners 反查，同组内多个功能需联合回归。横线表示没有直接登记的组。', '',
        '| 功能 ID | 条件 | 新草稿 | 写入组 |', '| --- | --- | --- | --- |']
    def literal(value):
        return json.dumps(value, ensure_ascii=False)
    for feature, rule in sorted(predicates.items()):
        key = rule['key']
        op, = set(rule) - {'key'}
        sign = {'eq': '==', 'ne': '!='}[op]
        default = by_key[key]['default']
        enabled = (default == rule[op]) == (op == 'eq')
        label = ('固定' if key in fixed else '') + ('开' if enabled else '关')
        owners = [name for name, group in contracts['Groups'].items() if feature in group['Owners']]
        lines.append(f"| `{feature}` | `{key} {sign} {literal(rule[op])}` | {label} | {', '.join(owners) or '—'} |")
    lines += ['', '## 持久键如何传递', '',
              '默认值使用保存单位。原生列为成员名和偏移，横线表示没有直接 DWORD 槽，仍可能经静态条件、宿主或资源生效。归属列沿用注册表，包含共用字段。', '',
              '仅保存或保留原生偏移的例子见 [兼容键及保留槽](host-and-settings.md#兼容键及保留槽)。', '',
              '| 稳定键 | C# 属性 | 默认值 | 原生成员 @ 偏移 | 归属 |', '| --- | --- | --- | --- | --- |']
    for field in sorted(fields, key=lambda f: f['stableKey']):
        key, prop = field['stableKey'], field['currentProperty']
        enc = field['nativeEncoding']
        offset = enc.get('offset')
        if offset != abi['Offsets'].get(prop) or set(field['featureIds']) - set(predicates):
            raise ValueError('Offset or owner mismatch: ' + key)
        native = '—' if offset is None else f"`{enc['member']}` @ {offset}"
        lines.append(f"| `{key}` | `{prop}` | `{literal(field['default'])}` | {native} | {', '.join(field['featureIds'])} |")
    lines += ['', '由 [generate_settings_map.py](../../build-tools/generate_settings_map.py) 生成。修改注册表后更新投影，再运行该脚本。传入 `--check` 只核对，不写入。']
    return '\n'.join(lines) + '\n'


def check(read):
    if read(OUTPUT).decode('utf-8-sig').replace('\r\n', '\n') != render(read):
        raise ValueError('Refresh settings-map.md with build-tools/generate_settings_map.py')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    def local(name):
        return (ROOT / name).read_bytes()
    if parser.parse_args().check:
        check(local)
    else:
        (ROOT / OUTPUT).write_text(render(local), encoding='utf-8', newline='\n')
    print('OK', OUTPUT)
