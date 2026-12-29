"""Bounded 4.9.5 relationship gate. No game writes; existing registries stay authoritative."""
from pathlib import Path
import argparse, ast, base64, hashlib, importlib.util, json, re, sys, zipfile

ROOT = Path(__file__).resolve().parents[1]

def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))

def require(ok, message):
    if not ok:
        raise ValueError('Feature relation: ' + message)

def module(path, name):
    spec = importlib.util.spec_from_file_location(name, path)
    value = importlib.util.module_from_spec(spec); spec.loader.exec_module(value)
    return value

def graph(manifest, root=None):
    require(manifest['schema'] == 1, 'unknown relation schema')
    nodes = manifest['nodes']; ids = {n['id'] for n in nodes}
    require(len(ids) == len(nodes), 'duplicate node')
    by = {n['id']: n for n in nodes}; order = {n: [] for n in ids}
    writers = {}
    for node in nodes:
        require(bool(node['owner']), 'missing owner: ' + node['id'])
        if root:
            for kind in ('sources', 'tests'):
                for path in node[kind]:
                    require(not Path(path).is_absolute() and '..' not in Path(path).parts, 'unsafe registered path: ' + path)
                    require((root / path).is_file(), 'missing registered ' + kind + ': ' + path)
        for key in node.get('writes', []):
            writers.setdefault(key, []).append(node['id'])
        for edge in node.get('requires', []):
            target = by.get(edge['id'])
            if target is None and edge.get('optional'):
                continue
            require(target is not None, 'missing dependency: ' + edge['id'])
            require(target['interface'] == edge['interface'], 'wrong interface: ' + edge['id'])
        for dep in node.get('after', []):
            require(dep in ids, 'unknown order dependency: ' + dep); order[node['id']].append(dep)
    def visit(node, active, done):
        require(node not in active, 'order cycle: ' + node)
        if node in done: return
        for dep in order[node]: visit(dep, active | {node}, done)
        done.add(node)
    done = set()
    for node in ids: visit(node, set(), done)
    for key, owners in writers.items():
        if len(owners) > 1:
            require(manifest.get('sharedWrites', {}).get(key) == sorted(owners), 'undeclared shared writer: ' + key)
    for node in nodes:
        require(set(node.get('reads', [])) <= set(writers) | set(manifest.get('externalState', [])), 'unowned read: ' + node['id'])
    sources = {p for n in nodes for p in n['sources']}; tests = {p for n in nodes for p in n['tests']}
    for binding in manifest.get('fixtureBindings', []):
        require(binding['provider'] in sources and binding['fixture'] in tests, 'unregistered fixture binding')
    return len(nodes)

def layout_digest(registry):
    layout = {'fields': [(x['stableKey'], x['type'], x['nativeEncoding'].get('offset'), x['nativeEncoding'].get('member')) for x in registry['fields']], 'reserved': registry['reservedNativeSlots'], 'abi': registry['runtimeAbi']}
    return hashlib.sha256(json.dumps(layout,sort_keys=True,separators=(',',':')).encode()).hexdigest()

def reviewed_smoke_host_additions(registry):
    # These UI-only fields do not consume native config words. Keep the exact
    # previously reviewed native-layout digest and append chain intact. F-00's
    # coop-bot-cap marker is another reviewed host-only addition stripped here.
    expected = {
        'smoke.enabled': ('bool', False, 'SmokeEnabled'),
        'smoke.target-mod': ('string', 'bf2', 'SmokeTargetMod'),
        'smoke.user-names': ('string', '', 'SmokeUserNames'),
        'smoke.mesh-radius-meters': ('int', 200, 'SmokeMeshRadiusMeters'),
        'smoke.start-delay-ms': ('int', 1000, 'SmokeStartDelayMs'),
        'smoke.end-lead-ms': ('int', 1000, 'SmokeEndLeadMs'),
        'smoke.min-lifetime-ms': ('int', 4000, 'SmokeMinLifetimeMs'),
        'smoke.min-axis-mm': ('int', 3000, 'SmokeMinAxisMm'),
        'coop-bot-cap.enabled': ('bool', True, 'CoopBotCapEnabled'),
    }
    rows = [x for x in registry['fields'] if x['stableKey'] in expected]
    require(len(rows) == len(expected) and len({x['stableKey'] for x in rows}) == len(expected),
            'smoke host-only settings missing or duplicated')
    for row in rows:
        kind, default, prop = expected[row['stableKey']]
        require(row['type'] == kind and row['default'] == default and row['currentProperty'] == prop and
                row['nativeEncoding'] == {'kind':'host-only','offset':None,'bytes':0,'member':None},
                'smoke setting is not the reviewed host-only field: ' + row['stableKey'])
    return dict(registry, fields=[x for x in registry['fields'] if x['stableKey'] not in expected])

def approved_layout_append(registry, manifest):
    migration = manifest.get('approvedLayoutAppend')
    if migration is None:
        return 0
    rows = migration['addedFields']; prior = migration['previousRuntimeAbi']
    keys = [row['stableKey'] for row in rows]
    require(bool(rows) and len(keys) == len(set(keys)), 'invalid reviewed layout append')
    actual = {row['stableKey']: row for row in registry['fields']}
    require(len(actual) == len(registry['fields']), 'duplicate setting key in appended layout')
    for index, row in enumerate(rows):
        require(row['stableKey'] in actual, 'missing appended setting: ' + row['stableKey'])
        field = actual[row['stableKey']]; native = field['nativeEncoding']
        require(field['type'] == row['type'] and native.get('member') == row['member'] and
                native.get('offset') == row['offset'] == prior['configBytes'] + index * 4 and
                native.get('bytes') == 4, 'reviewed append slot changed: ' + row['stableKey'])
    require(registry['runtimeAbi'] == dict(configVersion=prior['configVersion'] + 1,
            configBytes=prior['configBytes'] + 4 * len(rows),
            configWords=prior['configWords'] + len(rows)), 'reviewed append ABI changed')
    prefix = dict(registry, fields=[row for row in registry['fields'] if row['stableKey'] not in keys],
                  runtimeAbi=prior)
    require(layout_digest(prefix) == migration['previousLayoutSHA256'],
            'pre-existing fields or reserved slots changed during tail append')
    previous = migration.get('previousAppend')
    return len(rows) + (approved_layout_append(prefix, {'approvedLayoutAppend': previous}) if previous else 0)

def settings(registry, native, header, csharp=None):
    abi = registry['runtimeAbi']; fields = [f for f in registry['fields'] if f['nativeEncoding'].get('offset') is not None]
    slots = {f['nativeEncoding']['offset']: (f['nativeEncoding']['member'], int(f['default'])) for f in fields}
    for item in registry['reservedNativeSlots']:
        require(item['offset'] not in slots and item['value'] == 0 and item['bytes'] == 4, 'reserved slot reused')
        slots[item['offset']] = (item['member'], 0)
    require(len(slots) == len(fields) + len(registry['reservedNativeSlots']), 'duplicate field offset')
    require(set(slots) == set(range(8, abi['configBytes'], 4)), 'field layout coverage')
    require(abi['configWords'] * 4 == abi['configBytes'], 'config byte count')
    require(native['Offsets'] == {f['currentProperty']: f['nativeEncoding']['offset'] for f in fields}, 'wrong generated field offset')
    for key, rkey in [('ConfigVersion','configVersion'),('ConfigBytes','configBytes'),('ConfigWords','configWords')]:
        require(native[key] == abi[rkey], 'native ABI version/size mismatch')
    values = [843269698, abi['configVersion']] + [slots[k][1] for k in sorted(slots)]
    require(native['Defaults'] == values, 'native defaults mismatch')
    members = re.search(r'struct Config\s*\{\s*u32\s+([^;]+);', header)
    require(members is not None and [x.strip() for x in members[1].split(',')] == ['magic','version'] + [slots[k][0] for k in sorted(slots)], 'C++ config member layout')
    init = re.search(r'RuntimeConfig\s*=\s*\{([^}]+)\}', header)
    require(init is not None and [int(x.strip()) for x in init[1].split(',')] == [v & 0xffffffff for v in values], 'C++ defaults layout')
    if csharp is not None:
        for name, value in [('ConfigVersion', abi['configVersion']), ('ConfigBytes', abi['configBytes']), ('ConfigWordCount', abi['configWords'])]:
            require(re.search(r'\b' + name + r'\s*=\s*' + str(value) + r'\b', csharp) is not None, 'C# ABI constant: ' + name)
        assignments = re.findall(r'words\[(\d+)\]=([^;]+);', csharp)
        require(len(assignments) == abi['configWords'], 'C# config word count/duplicates')
        words = dict(assignments)
        require(words.get('0') == '0x32434642' and words.get('1') == 'ConfigVersion', 'C# config header')
        for f in fields:
            prop = 'QuickGrenade' if f['currentProperty'] == 'GrenadeReturn' else f['currentProperty']
            expected = '(s.' + prop + '?1u:0u)' if f['type'] == 'bool' else 'unchecked((uint)s.' + prop + ')'
            require(words.get(str(f['nativeEncoding']['offset']//4)) == expected, 'C# wrong field: ' + f['stableKey'])
        for f in registry['reservedNativeSlots']:
            require(words.get(str(f['offset']//4)) == '0u', 'C# reserved slot reused')
    return len(slots)

def resources(path):
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist(); require(len(names) == len(set(names)), 'duplicate resource archive entry')
        manifest = json.loads(archive.read('meta/manifest.json')); assets = manifest['assets']
        ids = {a['id'] for a in assets}; require(len(ids) == len(assets), 'duplicate resource id')
        for asset in assets:
            path = asset['path']; require(not path.startswith('/') and '..' not in Path(path).parts, 'unsafe resource path')
            require(path in names, 'missing resource: ' + path)
            raw = archive.read(path)
            require(len(raw) == asset['bytes'] and hashlib.sha256(raw).hexdigest() == asset['sha256'].lower(), 'resource identity: ' + path)
            require({d for d in asset.get('dependencies', []) if not d.startswith('mod:')} <= ids, 'missing resource dependency: ' + asset['id'])
        return len(assets)

def patches(catalog, baseline):
    require(len(baseline) == catalog['BaselineLength'], 'baseline size')
    require(hashlib.sha256(baseline).hexdigest() == catalog['BaselineSHA256'], 'baseline identity')
    sites = catalog['OwnedSites']
    for i, site in enumerate(sites):
        start, length = site['Offset'], site['Length']
        require(0 <= start < start + length <= len(baseline), 'patch bounds')
        # Native catalog encodes patterns as base64; host static additions use hex.
        patterns = [bytes.fromhex(p) if len(p) == length*2 and re.fullmatch('[0-9a-fA-F]+',p) else base64.b64decode(p, validate=True) for p in site['Patterns']]
        require(all(len(p) == length for p in patterns), 'patch pattern length')
        require(baseline[start:start+length] in patterns, 'patch baseline mismatch: ' + site['Group'])
        for other in sites[i+1:]:
            require(max(start, other['Offset']) >= min(start+length, other['Offset']+other['Length']), 'overlapping active patch ranges')
    edit_spans = []
    for edit in catalog.get('Edits', []):
        start = edit['Offset']; before = base64.b64decode(edit['Before'], validate=True); after = base64.b64decode(edit['After'], validate=True)
        require(before and len(before) == len(after) and 0 <= start < start+len(before) <= len(baseline), 'actual edit bounds')
        require(baseline[start:start+len(before)] == before, 'actual edit baseline mismatch')
        require(all(max(start,a) >= min(start+len(before),b) for a,b in edit_spans), 'overlapping actual edits')
        edit_spans.append((start,start+len(before)))
    # Conditional sites are alternatives at one owned site, not separate simultaneous writers.
    for patch in catalog['Conditional']:
        before, after = bytes.fromhex(patch['Before']), bytes.fromhex(patch['After'])
        require(len(before) == len(after) and len(before) > 0, 'conditional patch length')
        if patch['Offset'] < len(baseline):
            require(baseline[patch['Offset']:patch['Offset']+len(before)] in (before,after), 'conditional baseline mismatch')
    return len(sites)

def fixture_bindings(manifest, root):
    """Check declared source-borrowing links, not fixture execution or arbitrary semantics."""
    for binding in manifest.get('fixtureBindings', []):
        provider = (root / binding['provider']).read_text(encoding='utf-8-sig')
        fixture = (root / binding['fixture']).read_text(encoding='utf-8-sig')
        constants = {n.value for n in ast.walk(ast.parse(fixture)) if isinstance(n, ast.Constant) and isinstance(n.value, str)}
        require(binding['provider'] in constants, 'fixture lost production provider: ' + binding['fixture'])
        for signature in binding['providerSignatures']:
            require(signature in provider and signature in constants, 'fixture/provider signature drift: ' + signature)
    return len(manifest.get('fixtureBindings', []))

def impact(manifest, changed):
    # Paths are repository-relative, including Windows CLI spelling. Unknown files
    # remain visible rather than implying that an empty set proves no impact.
    changed = {p.replace('\\', '/').removeprefix('./') for p in changed}
    nodes = manifest['nodes']; reasons = {}; mapped = set()
    for node in nodes:
        matches = changed & (set(node['sources']) | set(node['tests']))
        if matches:
            mapped |= matches
            reasons[node['id']] = [{'kind':'changed-source' if p in node['sources'] else 'changed-test', 'path':p} for p in sorted(matches)]
    affected = set(reasons)
    while True:
        touched = {key: sorted(n['id'] for n in nodes if n['id'] in affected and key in n.get('writes', [])) for key in {key for n in nodes if n['id'] in affected for key in n.get('writes', [])}}
        additions = {}
        for node in nodes:
            if node['id'] in affected: continue
            why = [{'kind':'requires', 'node':e['id']} for e in node.get('requires', []) if e['id'] in affected]
            why += [{'kind':'after', 'node':dep} for dep in node.get('after', []) if dep in affected]
            why += [{'kind':'shared-state', 'state':key, 'writers':touched[key]} for key in sorted(set(node.get('reads', [])) | set(node.get('writes', []))) if key in touched]
            if why: additions[node['id']] = why
        if not additions: break
        affected.update(additions); reasons.update(additions)
    tests = sorted({t for n in nodes if n['id'] in affected for t in n['tests']})
    return {'affected':sorted(affected), 'tests':tests, 'reasons':dict(sorted(reasons.items())),
            'unmapped':sorted(changed-mapped),
            'coverageNotes':{n['id']:n['coverageNote'] for n in nodes if n['id'] in affected and n.get('coverageNote')},
            'reviewRequired':[r for r in manifest.get('reviewRequired', []) if affected & set(r.get('nodes', []))],
            'testRequirements':{t:manifest['testRequirements'][t] for t in tests if t in manifest.get('testRequirements', {})},
            'note':'Review known consumers; consumers need not all change. Unmapped paths require manual impact review, not automatic failure. Listed tests are recommendations, not executed/passed results.'}

def fixed_guard_value(expression, fixed):
    """Conservative constant folding: unknown optional settings stay unknown.
    This proves a required operand suffices; it does not enable optional settings.
    """
    tree = ast.parse(expression.replace('||', ' or ').replace('&&', ' and '), mode='eval')
    def value(node):
        if isinstance(node, ast.Expression): return value(node.body)
        if isinstance(node, ast.Constant) and type(node.value) in (int, bool): return node.value
        if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name) and node.value.id == 's': return fixed.get(node.attr)
        if isinstance(node, ast.BoolOp):
            items = [value(x) for x in node.values]
            if isinstance(node.op, ast.Or):
                if any(x is not None and bool(x) for x in items): return True
                return None if None in items else False
            if isinstance(node.op, ast.And):
                if any(x is not None and not bool(x) for x in items): return False
                return None if None in items else True
        if isinstance(node, ast.Compare) and len(node.ops) == 1:
            left, right = value(node.left), value(node.comparators[0])
            if left is None or right is None: return None
            if isinstance(node.ops[0], ast.Eq): return left == right
            if isinstance(node.ops[0], ast.NotEq): return left != right
        raise ValueError('Unsupported fixed-feature guard expression')
    return value(tree)

def fixed_contracts(registry, contracts):
    policy = registry['fixedFeaturePolicy']; rows = policy['fields']
    fields = {f['stableKey']: f for f in registry['fields']}
    approved = {'mouse-fix.mode','prone-reload.enabled','fire-ads.enabled','fine-rpm.enabled','aim-mode-switch.enabled','large-address.enabled','mcx-chamber.enabled','modern-reload.enabled','hold-reload-idle.enabled','equipment-lifecycle.enabled','coop-bot-cap.enabled'}
    require(len(rows) == len(approved) and {r['key'] for r in rows} == approved, 'approved fixed feature keys required')
    fixed = {}
    for row in rows:
        require(row['key'] in fields, 'unknown fixed feature field')
        field = fields[row['key']]
        require((field['type'] == 'bool' and row['value'] is True) or (field['type'] == 'int' and type(row['value']) is int and row['value'] == 1), 'invalid fixed availability value')
        encoding = field['nativeEncoding']
        if row['key'] == 'large-address.enabled':
            require(encoding.get('offset') is None and encoding['kind'] == 'pe-coff-characteristics-flag' and encoding.get('mask') == 32 and field['persist'], 'large-address lost its persisted PE flag')
        elif row['key'] == 'coop-bot-cap.enabled':
            require(encoding.get('offset') is None and encoding['kind'] == 'host-only' and field['persist'], 'coop-bot-cap lost its persisted host-only marker')
        else:
            require(encoding.get('offset') is not None and field['persist'], 'fixed feature lost existing ABI/key')
        fixed[field['currentProperty']] = row['value']
    folded = []
    for row in registry['sharedDispatchExpressions']:
        expression = row.get('fixedFeatureSourceExpression')
        # Some non-folded host-only entries have only the current expression.
        # Folded entries still must retain their original source expression below.
        source_expression = row.get('sourceExpression', row['currentCv90Expression'])
        references = set(re.findall(r'\bs\.(\w+)', source_expression))
        if references & set(fixed) and fixed_guard_value(source_expression, fixed) is True:
            require(expression is not None, 'required fixed dispatch not registered: ' + row['group'])
        if expression is None: continue
        group = contracts['Groups'].get(row['group'], {})
        require(expression == row.get('sourceExpression') and row['currentCv90Expression'] == 'true', 'fixed dispatch projection drift: ' + row['group'])
        require(fixed_guard_value(expression, fixed) is True, 'fixed dispatch requires an optional consumer: ' + row['group'])
        require(bool(row.get('declaredFeatureOwners')) and set(row['declaredFeatureOwners']) == set(group.get('Owners', [])), 'fixed shared hook owner drift: ' + row['group'])
        folded.append(row['group'])
    require(folded and 'native-startup' not in folded, 'optional renderer startup must not be fixed')
    return {'fields':len(fixed), 'groups':sorted(folded)}

def shared_contracts(registry, contracts, reviewed):
    rows = {row['group']: row for row in registry['sharedDispatchExpressions']}
    require(len(rows) == len(registry['sharedDispatchExpressions']), 'duplicate dispatch group')
    for row in rows.values():
        if row.get('mandatoryInfrastructure'):
            group = contracts['Groups'].get(row['group'], {})
            require(row['currentCv90Expression'] == 'true' and group.get('MandatoryInfrastructure') is True, 'mandatory shared hook disabled: ' + row['group'])
            require(set(row['declaredFeatureOwners']) == set(group.get('Owners', [])), 'mandatory shared hook owner drift: ' + row['group'])
    require(len(reviewed) == len(set(reviewed)), 'duplicate reviewed conditional group')
    for name in reviewed:
        require(name in rows and name in contracts['Groups'], 'missing conditional shared group: ' + name)
        row, group = rows[name], contracts['Groups'][name]
        require(not row.get('mandatoryInfrastructure') and not group.get('MandatoryInfrastructure'), 'conditional group made mandatory: ' + name)
        expression = re.sub(r'\s+', '', row['currentCv90Expression'])
        require('s.' in expression and expression not in ('true','false'), 'conditional group lost consumer guards: ' + name)
        require(expression == re.sub(r'\s+', '', row['sourceExpression']), 'conditional dispatch projection drift: ' + name)
        require(bool(row.get('declaredFeatureOwners')) and set(row['declaredFeatureOwners']) == set(group.get('Owners', [])), 'conditional shared hook owner drift: ' + name)
    return len(reviewed)

def check(root=ROOT, built=False):
    root = Path(root); source = root/'work/bf2-native'; manifest = read(root/'build-tools/feature-relations.json')
    result = {'status':'PASS', 'scope':'declared relationships only: ' + ', '.join(manifest['scope']), 'nodes':graph(manifest,root)}
    result['fixtureBindings'] = fixture_bindings(manifest, root)
    output = root/'work/artifacts/architecture-current/build'
    csharp = (output/'SettingsRegistry.g.cs').read_text(encoding='utf-8-sig') if built else None
    registry = read(source/'settings-registry.json')
    previous_layout = reviewed_smoke_host_additions(registry)
    require(layout_digest(previous_layout) == manifest['preservedLayoutSHA256'], 'preserved settings layout changed; explicit ABI migration review required')
    result['reviewedHostOnlySettings'] = len(registry['fields']) - len(previous_layout['fields'])
    result['reviewedLayoutAppend'] = approved_layout_append(previous_layout, manifest)
    contracts = read(source/'feature-contracts.json')
    result['fixedAvailability'] = fixed_contracts(registry, contracts)
    result['reviewedConditionalGroups'] = shared_contracts(registry, contracts, manifest.get('reviewedConditionalGroups', []))
    result['settingsSlots'] = settings(registry, read(source/'native-config-generated.json'), (root/'work/native/runtime_config.generated.hpp').read_text(), csharp)
    result['resourceAssets'] = resources((output if built else root/'work/inputs')/'BF2OE.resources.zip')
    if built:
        catalog = module(source/'catalog_pack.py','relation_catalog_pack').Reader((output/'catalog.bfc').read_bytes()).expand()
        result['ownership'] = module(source/'verify_feature_contracts.py','relation_ownership').validate(catalog,read(source/'feature-contracts.json'))
        result['patchSites'] = patches(catalog,(root/'work/artifacts/bf2-native-v440/baseline.exe').read_bytes())
    return result

if __name__ == '__main__':
    parser=argparse.ArgumentParser(); parser.add_argument('--built',action='store_true'); parser.add_argument('--changed',nargs='*'); args=parser.parse_args()
    print(json.dumps(impact(read(ROOT/'build-tools/feature-relations.json'),args.changed) if args.changed is not None else check(built=args.built),indent=2))
