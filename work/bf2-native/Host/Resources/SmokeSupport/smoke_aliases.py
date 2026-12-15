"""Read BF2 Objects archives once per application and resolve exact smoke aliases.

The host retains every user-entered direct name. This result supplements it
only when a mod defines a unique route to a declared EffectBundle.
"""
import json
import re
import sys
import zipfile
from pathlib import Path

import smoke_service as service

NAME = re.compile(r'[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,127}')
ERRORS = (ValueError, OSError, zipfile.BadZipFile, NotImplementedError, RuntimeError)


def _references(pattern, segment):
    result = set()
    for token in pattern.findall(segment):
        value = token.decode('ascii', 'replace')
        result.add(value.casefold() if NAME.fullmatch(value) else '')
    return result


def _index(archive):
    # Keep just the three kinds of declarations; the .con and .tweak halves
    # of an object can be in different archives or use different case.
    result = {}
    with zipfile.ZipFile(archive) as z:
        for item in z.infolist():
            if not item.filename.lower().endswith(('.con', '.inc', '.tweak')):
                continue
            if item.file_size > 16 * 1024 * 1024:
                raise ValueError('oversize-script')
            data = z.read(item)
            lower = data.lower()
            if not any(t in lower for t in (b'genericfirearm', b'genericprojectile', b'effectbundle')):
                continue
            for match in service.DECL.finditer(data):
                kind = match[1].decode('ascii').lower()
                label = match[2].decode('ascii', 'replace')
                if not NAME.fullmatch(label):
                    continue
                key = label.lower()
                if kind == 'effectbundle':
                    result.setdefault(key, []).append((kind, label, (), ()))
                    continue
                end = service.NEXT.search(data, match.end())
                segment = data[match.end():end.start() if end else len(data)]
                refs = service.PROJECTILE if kind == 'genericfirearm' else service.END_EFFECT
                children = _references(service.CHILD, segment) if kind == 'genericprojectile' else ()
                result.setdefault(key, []).append((kind, label, _references(refs, segment), children))
    return result


def _effect(index, name):
    rows = index.get(name.lower(), ())
    if not rows:
        return None
    kinds = {row[0] for row in rows}
    if kinds == {'effectbundle'}:
        return None
    if kinds == {'genericfirearm'}:
        refs = set().union(*(row[2] for row in rows))
        if len(refs) != 1 or '' in refs:
            raise ValueError('projectile-reference')
        rows = index.get(refs.pop(), ())
    if not rows or any(row[0] != 'genericprojectile' for row in rows):
        raise ValueError('projectile-definition')
    refs = set().union(*(row[2] for row in rows))
    if not refs:
        refs = {child for row in rows for child in row[3]
                if any(r[0] == 'effectbundle' for r in index.get(child, ()))}
    if len(refs) != 1 or '' in refs:
        raise ValueError('effect-reference')
    effects = index.get(refs.pop(), ())
    if not effects or any(row[0] != 'effectbundle' for row in effects):
        raise ValueError('effect-definition')
    return effects[0][1]


def resolve(request):
    names = request['names']
    if not isinstance(names, list) or len(names) > 256 or not all(
            isinstance(n, str) and NAME.fullmatch(n) for n in names):
        raise ValueError('invalid-names')
    builtin = {n.lower() for n in service.BUILTIN + service.MOD_EFFECTS}
    names = [n for n in service.unique_names(names) if n.lower() not in builtin]
    aliases, issues = [], []
    result = {'aliases': aliases, 'issues': issues}
    if not names:
        return result
    root = Path(request['game_root']).resolve(strict=True)
    folder = root / 'mods'
    if not folder.resolve().is_relative_to(root):
        raise ValueError('redirected-mods')
    mods = request.get('mods')
    if mods is not None and (not isinstance(mods, list) or not all(
            isinstance(m, str) and 0 < len(m) <= 128 and Path(m).name == m for m in mods)):
        raise ValueError('invalid-mods')
    selected = None if mods is None else {m.casefold() for m in mods}
    cache = {}
    for mod in sorted(folder.iterdir(), key=lambda p: p.name.casefold()):
        if selected is not None and mod.name.casefold() not in selected:
            continue
        try:
            if not mod.resolve().is_relative_to(root) or not mod.is_dir():
                continue
            configs = [mod / (side + 'Archives.con') for side in ('Server', 'Client')]
            configs = [p for p in configs if p.resolve().is_relative_to(root) and p.is_file()]
            if not configs:
                continue
            archives, missing, _ = service.mounted(root, mod, configs)
            if missing:
                issues.append(dict(mod=mod.name, name='', reason='missing-archive'))
            index = {}
            for archive in archives:
                source = archive.resolve(strict=True)
                if not source.is_relative_to(root):
                    raise ValueError('redirected-archive')
                if source not in cache:
                    cache[source] = _index(source)
                for key, rows in cache[source].items():
                    index.setdefault(key, []).extend(rows)
        except ERRORS:
            issues.append(dict(mod=mod.name, name='', reason='unreadable-mod'))
            continue
        for name in names:
            try:
                target = _effect(index, name)
            except ValueError as exc:
                issues.append(dict(mod=mod.name, name=name, reason=str(exc)))
                continue
            if target:
                aliases.append(dict(mod=mod.name, name=name, effect=target))
    return result


if __name__ == '__main__':
    request = json.loads(Path(sys.argv[1]).read_text(encoding='utf-8-sig'))
    with Path(sys.argv[2]).open('x', encoding='utf-8') as output:
        json.dump(resolve(request), output, ensure_ascii=False)
