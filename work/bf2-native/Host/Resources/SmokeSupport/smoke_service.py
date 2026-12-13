"""Prepare a private per-mod smoke archive without modifying mod files.

The only persistent writes are below <game>/BF2OE/resources/smoke. The native
startup owner is responsible for mounting that archive to Objects. This tool
never equates a prepared archive with a successful game load or AI result.
"""
from __future__ import annotations

import base64
import json
import math
import msvcrt
import os
import pathlib
import re
import stat
import tempfile
import struct
import sys
import zipfile

import build_adaptive
import effect_ranges
import scalable_mesh
import smoke_filter

BUILTIN = ('e_hgr_SmokeGrenade', 'e_SmokeGrenade')
MOD_EFFECTS = (
    "e_smokegrenade2", "aatw_40mm_gl_smoke", "e_tanksmoke",
    "e_exp_mortar_smoke", "e_tanksmoke_darkIR", "e_tanksmoke_halfIR",
    "e_tanksmoke_IR",
)
BUILTIN_PATHS = {
    BUILTIN[0].casefold(): 'effects/weapons/misc/e_hgr_smokegrenade/',
    BUILTIN[1].casefold(): 'effects/vehicles/misc/e_smokegrenade/',
}
MARKER_PATH = 'BF2OE_Smoke/runtime.marker'
MARKER_BODY = b'BF2OE_SMOKE_OVERLAY_V1\n'
HOST_SETTINGS_PATH = 'BF2OE_Smoke/host-settings.json'
RUNTIME_SOURCES_PATH = 'BF2OE_Smoke/runtime.sources'
EMPTY_SCAN_MAGIC = b'BF2OE-EMPTY-7\0'
PREVIOUS_EMPTY_SCAN_MAGIC = b'BF2OE-EMPTY-6\0'
FILETIME_EPOCH = 116444736000000000
LEGACY_MARKERS = ('BF2OE_SMOKE_MANAGED_BEGIN', 'BF2OE_PW_HGR')
DECL = re.compile(rb'(?im)^\s*ObjectTemplate\.(?:create|activeSafe)\s+(GenericProjectile|GenericFireArm|EffectBundle)\s+([^\s]+)\s*\r?$')
NEXT = re.compile(rb'(?im)^\s*ObjectTemplate\.(?:create|activeSafe)\s+')
END_EFFECT = re.compile(rb'(?im)^\s*ObjectTemplate\.detonation\.endEffectTemplate\s+([^\s]+)')
PROJECTILE = re.compile(rb'(?im)^\s*ObjectTemplate\.projectileTemplate\s+([^\s]+)')
CHILD = re.compile(rb'(?im)^\s*ObjectTemplate\.addTemplate\s+([^\s]+)')
MOUNT = re.compile(r'(?im)^\s*fileManager\.mountArchive\s+(?:"([^"]+)"|([^\s]+))\s+Objects(?:\s|$)')
DOS_DEVICE = re.compile(r'(?i)^(?:con|prn|aux|nul|conin\$|conout\$|com[1-9]|lpt[1-9])(?:\..*)?$')


def valid_mod_name(value):
    return (isinstance(value, str) and 1 <= len(value) <= 128 and value not in ('.', '..') and value[0] != ' '
            and value[-1] not in (' ', '.') and not DOS_DEVICE.fullmatch(value)
            and all(32 <= ord(c) <= 126 and c not in '<>:"/\\|?*' for c in value))


def lexical_path(path):
    # Collapse dot segments without resolving an intentional mod junction.
    # Runtime uses the configured alias, so its source checks must use the
    # same alias rather than a formerly resolved target.
    return pathlib.Path(os.path.abspath(str(path)))


def find_config(mod, name):
    files = [p for p in mod.iterdir() if p.is_file() and p.name.casefold() == name.casefold()]
    if len(files) != 1:
        raise ValueError('模组归档配置缺失或大小写冲突: ' + name)
    return files[0]


def config_text(data):
    if data.startswith((b'\xff\xfe', b'\xfe\xff')):
        return data.decode('utf-16')
    if data.startswith(b'\xef\xbb\xbf'):
        return data.decode('utf-8-sig')
    try:
        return data.decode('mbcs')
    except (LookupError, UnicodeError):
        return data.decode('latin1')


def mounted(root, mod, configs, probes=None):
    result, seen, missing, legacy = [], set(), [], False
    for config in configs:
        text = config_text(config.read_bytes())
        if any(s.casefold() in text.casefold() for s in LEGACY_MARKERS):
            legacy = True
        for match in MOUNT.finditer(text):
            value = (match.group(1) or match.group(2)).replace('\\', '/')
            relative = pathlib.Path(value)
            candidates = [lexical_path(mod / relative), lexical_path(root / 'mods' / 'bf2' / relative),
                          lexical_path(root / relative)]
            candidates = [p for p in candidates if p == root or root in p.parents]
            candidate = next((p for p in candidates if p.is_file()), None)
            if probes is not None:
                for path in candidates:
                    relative_probe = path.relative_to(root).as_posix()
                    probes.setdefault(relative_probe.casefold(), {'file': relative_probe, 'exists': path.is_file()})
                    # Lower-priority files cannot change the resolved source
                    # while the selected file remains available.
                    if path == candidate:
                        break
            if candidate is None:
                missing.append(value)
            elif candidate not in seen:
                seen.add(candidate)
                result.append(candidate)
    return result, missing, legacy


def scan(archives, names):
    requested = {x.casefold() for x in names}
    output = {n: [] for n in requested}
    for archive in archives:
        with zipfile.ZipFile(archive) as source:
            counts = {}
            for item in source.infolist():
                counts[item.filename.casefold()] = counts.get(item.filename.casefold(), 0) + 1
            for item in source.infolist():
                if not item.filename.casefold().endswith(('.con', '.tweak', '.inc')):
                    continue
                data = source.read(item)
                matches = list(DECL.finditer(data))
                for match in matches:
                    try:
                        name = match.group(2).decode('ascii')
                    except UnicodeDecodeError:
                        continue
                    if name.casefold() not in requested:
                        continue
                    if counts[item.filename.casefold()] != 1:
                        raise ValueError('模板资源路径大小写重复，无法确定内容: ' + item.filename)
                    following = NEXT.search(data, match.end())
                    segment = data[match.end():following.start() if following else len(data)]
                    end = END_EFFECT.search(segment)
                    projectile = PROJECTILE.search(segment)
                    output[name.casefold()].append({
                        'archive': archive, 'path': item.filename,
                        'type': match.group(1).decode('ascii'), 'name': name,
                        'effect': end.group(1).decode('ascii', 'ignore') if end else None,
                        'projectile': projectile.group(1).decode('ascii', 'ignore') if projectile else None,
                        'children': [x.decode('ascii', 'ignore') for x in CHILD.findall(segment)]})
    return output


def unique_names(values):
    result = {}
    for value in values:
        if value:
            result.setdefault(value.casefold(), value)
    return list(result.values())


def unique_effect(rows):
    if len({r['path'].casefold() for r in rows}) != 1:
        return None
    values = []
    for row in rows:
        with zipfile.ZipFile(row['archive']) as source:
            values.append(source.read(row['path']))
    return rows[0] if all(x == values[0] for x in values) else None


def add_content(target, name, value):
    path = pathlib.PurePosixPath(name)
    if path.is_absolute() or '..' in path.parts or not name or '\\' in name:
        raise ValueError('无效资源路径: ' + name)
    key = name.casefold()
    if key in target and target[key][1] != value:
        raise ValueError('效果资源路径冲突: ' + name)
    target[key] = (name, value)


def add_zip_content(target, path, prefix):
    with zipfile.ZipFile(path) as source:
        for item in source.infolist():
            if item.is_dir() or not item.filename.startswith(prefix):
                continue
            add_content(target, item.filename[len(prefix):], source.read(item))


class SourceSnapshot:
    """Owned per-entry evidence; never alters or hashes a mod archive."""
    def __init__(self, root):
        self.root = root
        self.records = {}
        self.total = 0

    def add(self, path, entry, data):
        path = lexical_path(path)
        try:
            relative = path.relative_to(self.root).as_posix()
        except ValueError:
            raise ValueError('烟雾来源位于游戏目录外: ' + str(path)) from None
        key = (relative.casefold(), entry.casefold() if entry else '')
        existing = self.records.get(key)
        if existing is not None:
            if existing['data'] != data:
                raise ValueError('烟雾来源在生成期间发生变化: ' + relative)
            return
        self.total += len(data)
        if len(self.records) >= 1024 or self.total > 8 * 1024 * 1024:
            raise ValueError('烟雾来源条目过多或过大，未准备资源。')
        self.records[key] = {'file': relative, 'entry': entry, 'data': data}

    def add_file(self, path, data):
        self.add(path, None, data)

    def add_entry(self, path, entry):
        with zipfile.ZipFile(path) as source:
            matches = [i for i in source.infolist() if i.filename.casefold() == entry.casefold()]
            if len(matches) != 1:
                raise ValueError('烟雾来源条目缺失或重名: ' + entry)
            self.add(path, matches[0].filename, source.read(matches[0]))

    def json_rows(self):
        return [{'file': row['file'], 'entry': row['entry'],
                 'data': base64.b64encode(row['data']).decode('ascii')}
                for _, row in sorted(self.records.items())]

    def verify_current(self):
        """Ensure copied source bytes did not change during overlay creation."""
        grouped = {}
        for row in self.records.values():
            grouped.setdefault(row['file'], []).append(row)
        for relative, rows in grouped.items():
            path = lexical_path(self.root / pathlib.Path(relative))
            if source_metadata(path) is None:
                raise ValueError('烟雾来源在生成期间消失: ' + relative)
            plain = [row for row in rows if row['entry'] is None]
            zipped = [row for row in rows if row['entry'] is not None]
            if plain:
                if len(plain) != 1 or zipped or path.read_bytes() != plain[0]['data']:
                    raise ValueError('烟雾来源在生成期间发生变化: ' + relative)
                continue
            with zipfile.ZipFile(path) as archive:
                index = {}
                for item in archive.infolist():
                    index.setdefault(item.filename.casefold(), []).append(item)
                for row in zipped:
                    matches = index.get(row['entry'].casefold(), [])
                    if len(matches) != 1 or archive.read(matches[0]) != row['data']:
                        raise ValueError('烟雾来源条目在生成期间发生变化: ' + relative + '!' + row['entry'])


def source_metadata(path):
    """Match the native GetFileAttributesExW regular-file admission."""
    try:
        info = path.lstat()
    except FileNotFoundError:
        return None
    # Windows GetFileAttributesExW returns the final path's reparse attribute
    # even when os.stat/is_file would follow it. Do not create a ready overlay
    # that the native startup gate must reject.
    if getattr(info, 'st_file_attributes', 0) & 0x400 or stat.S_ISLNK(info.st_mode):
        raise ValueError('烟雾来源是重解析文件，原生挂载不支持: ' + str(path))
    if not stat.S_ISREG(info.st_mode):
        raise ValueError('烟雾来源路径不是普通文件: ' + str(path))
    return info


def source_times(paths):
    result = []
    for path in paths:
        info = path.stat()
        result.append((str(path), info.st_size, info.st_mtime_ns))
    return result


def runtime_sources(root, source_rows, probes):
    """Build native startup's bounded, stored source-metadata guard.

    This is an approximate stale-source signal (existence/size/mtime), not a
    content proof. Exact entry comparison remains available in Host Pending.
    """
    paths = {}
    for row in probes:
        actual = lexical_path(root / pathlib.Path(row['file'])).is_file()
        if actual != row['exists']:
            raise ValueError('烟雾来源搜索顺序在扫描期间发生变化，请重试。')
    for row in source_rows:
        paths.setdefault(row['file'].casefold(), row['file'])
    for row in probes:
        paths.setdefault(row['file'].casefold(), row['file'])
    if not paths or len(paths) > 512:
        raise ValueError('烟雾来源文件数量超过原生检查上限。')
    result = bytearray(b'SMKSRC1\0' + struct.pack('<I', len(paths)))
    snapshots = []
    for _, relative in sorted(paths.items()):
        if ('\\' in relative or relative.startswith('/') or ':' in relative or '\0' in relative or
                any(part in ('', '.', '..') for part in relative.split('/'))):
            raise ValueError('烟雾来源路径不符合原生检查格式: ' + relative)
        encoded = relative.encode('utf-16-le')
        units = len(encoded) // 2
        if not 1 <= units <= 500:
            raise ValueError('烟雾来源路径长度超过原生检查上限。')
        path = lexical_path(root / pathlib.Path(relative))
        info = source_metadata(path)
        exists = info is not None
        size = info.st_size if exists else 0
        stamp = FILETIME_EPOCH + info.st_mtime_ns // 100 if exists else 0
        if size < 0 or stamp < 0:
            raise ValueError('烟雾来源元数据无效: ' + relative)
        result.extend(struct.pack('<HHQQ', units, int(exists), size, stamp))
        result.extend(encoded)
        snapshots.append((path, exists, size, stamp))
    if len(result) > 65536:
        raise ValueError('烟雾来源元数据超过原生检查上限。')
    for path, existed, size, stamp in snapshots:
        current = source_metadata(path)
        now_exists = current is not None
        if (now_exists != existed or (now_exists and
                (current.st_size != size or FILETIME_EPOCH + current.st_mtime_ns // 100 != stamp))):
            raise ValueError('烟雾来源元数据在扫描期间发生变化，请重试。')
    return bytes(result)


def patch_builtin(data, effect_name, stem, seconds):
    """Keep the tested R2 lifecycle for a vanilla smoke effect.

    The generic builder deliberately preserves negative TTL for parented
    effects. The two builtin BF2 smoke effects are special: the accepted R2
    explicitly extends the authored -1 root lifetime to the particle-based
    estimate so its fixed mesh does not disappear after the default 0.5 s.
    """
    patched, _ = build_adaptive.patch_effect(data, effect_name, stem, seconds)
    matches = [m for m in build_adaptive.DECL.finditer(patched)
               if m.group(1).decode('ascii').casefold() == effect_name.casefold()]
    if len(matches) != 2:
        raise ValueError('原版效果挂载声明异常: ' + effect_name)
    first = matches[0]
    following = build_adaptive.NEXT.search(patched, matches[1].end())
    end = following.start() if following else len(patched)
    section = patched[first.start():end]
    negative = list(build_adaptive.TTL.finditer(section))
    if len(negative) > 1:
        raise ValueError('原版效果寿命声明不唯一: ' + effect_name)
    if negative:
        value = format(seconds, '.3f').rstrip('0').rstrip('.').encode('ascii')
        section = build_adaptive.TTL.sub(lambda m: m.group(1) + b'CRD_NONE/' + value + b'/0/0', section, count=1)
    return patched[:first.start()] + section + patched[end:]


def raw_read(path):
    return path.read_bytes() if path.is_file() else None


def redirected(path):
    # Path.is_symlink alone does not identify Windows directory junctions.
    return path.is_symlink() or (hasattr(path, 'is_junction') and path.is_junction())


def atomic_write(path, data):
    temp = path.with_name(path.name + '.bf2oe-smoke-tmp')
    with temp.open('xb') as output:
        output.write(data)
        output.flush()
        os.fsync(output.fileno())
    try:
        os.replace(temp, path)
    finally:
        if temp.exists():
            temp.unlink()


def recover(pending, paths):
    if not pending.exists():
        return
    if redirected(pending) or not pending.is_dir():
        raise ValueError('烟雾事务记录路径无效: ' + str(pending))
    state = pending / 'state.json'
    if not state.is_file():
        allowed = {f'{prefix}{i}' for prefix in ('old', 'new') for i in range(len(paths))} | {'state.json.bf2oe-smoke-tmp'}
        if any(not p.is_file() or p.name not in allowed for p in pending.iterdir()):
            raise ValueError('烟雾事务记录不完整，请保留: ' + str(pending))
        for entry in pending.iterdir():
            entry.unlink()
        pending.rmdir()
        return
    metadata = json.loads(state.read_text(encoding='utf8'))
    if metadata.get('schema') != 1 or len(metadata.get('items', [])) != len(paths):
        raise ValueError('烟雾事务记录无效: ' + str(pending))
    previous = []
    for index, (path, item) in enumerate(zip(paths, metadata['items'])):
        if item.get('path') != str(path):
            raise ValueError('烟雾事务路径不一致: ' + str(pending))
        old = (pending / ('old' + str(index))).read_bytes() if item['old'] else None
        new = (pending / ('new' + str(index))).read_bytes() if item['new'] else None
        if raw_read(path) not in (old, new):
            raise ValueError('烟雾事务期间自有文件被修改，请保留: ' + str(path))
        temporary = path.with_name(path.name + '.bf2oe-smoke-tmp')
        if temporary.exists():
            if raw_read(temporary) not in (old, new):
                raise ValueError('烟雾临时文件已修改: ' + str(temporary))
            temporary.unlink()
        previous.append(old)
    for path, old in zip(paths, previous):
        if raw_read(path) == old:
            continue
        if old is None:
            if path.exists():
                path.unlink()
        else:
            atomic_write(path, old)
    for entry in pending.iterdir():
        entry.unlink()
    pending.rmdir()


def commit(pending, changes, expected):
    paths = [p for p, _ in changes]
    if len(paths) != len(expected):
        raise ValueError('烟雾事务快照无效。')
    for path, value in zip(paths, expected):
        if raw_read(path) != value:
            raise ValueError('烟雾资源在准备期间已更改: ' + str(path))
    pending.mkdir()
    try:
        items = []
        for i, ((path, new), old) in enumerate(zip(changes, expected)):
            if old is not None:
                (pending / ('old' + str(i))).write_bytes(old)
            if new is not None:
                (pending / ('new' + str(i))).write_bytes(new)
            items.append({'path': str(path), 'old': old is not None, 'new': new is not None})
        atomic_write(pending / 'state.json', json.dumps({'schema': 1, 'items': items}).encode('utf8'))
        for (path, new), old in zip(changes, expected):
            if raw_read(path) != old:
                raise ValueError('烟雾资源在提交期间已更改: ' + str(path))
            if new == old:
                continue
            if new is None:
                if path.exists():
                    path.unlink()
            else:
                atomic_write(path, new)
    except BaseException:
        if (pending / 'state.json').exists():
            recover(pending, paths)
        else:
            for entry in pending.iterdir():
                entry.unlink()
            pending.rmdir()
        raise
    for entry in pending.iterdir():
        entry.unlink()
    pending.rmdir()


def prepare_overlay(root, mod, names, temp, *, mesh_cache=None, global_names=False, min_duration=smoke_filter.MIN_DURATION, min_axis_size=smoke_filter.MIN_AXIS_SIZE):
    thresholds = dict(min_duration=min_duration, min_axis_size=min_axis_size)
    smoke_filter.classify("", None, None, **thresholds)
    server = find_config(mod, 'ServerArchives.con')
    client = find_config(mod, 'ClientArchives.con')
    configs = (server, client)
    before = [p.read_bytes() for p in configs]
    probes = {}
    archives, missing, legacy = mounted(root, mod, configs, probes)
    archive_stamps = source_times(archives)
    sources = SourceSnapshot(root)
    for path, body in zip(configs, before):
        sources.add_file(path, body)
    remembered = set()
    def remember(rows):
        for row in rows:
            key = row['archive'], row['path']
            if key not in remembered:
                sources.add_entry(*key)
                remembered.add(key)
    lookup = unique_names([*BUILTIN, *MOD_EFFECTS, *names])
    found = scan(archives, lookup)
    if global_names:
        lookup = [name for name in lookup if name in BUILTIN or found[name.casefold()]]
    def load_missing(names):
        needed = {name.casefold() for name in names if name} - found.keys()
        if needed:
            found.update(scan(archives, needed))

    load_missing(row['projectile'] for name in lookup for row in found[name.casefold()]
                 if row['type'].casefold() == 'genericfirearm')
    projectiles_by_name = {}
    effect_names = set()
    for name in lookup:
        rows = found[name.casefold()]
        firearms = [r for r in rows if r['type'].casefold() == 'genericfirearm']
        if firearms:
            refs = unique_names(r['projectile'] for r in firearms)
            if len(refs) != 1:
                raise ValueError(name + '：烟弹的投射物缺失或不唯一。')
            rows = found[refs[0].casefold()]
        projectiles = [r for r in rows if r['type'].casefold() == 'genericprojectile']
        if firearms and not projectiles:
            raise ValueError(name + '：引用的投射物未找到: ' + refs[0])
        projectiles_by_name[name] = projectiles
        explicit = unique_names(r['effect'] for r in projectiles)
        effect_names.update(explicit or [c for r in projectiles for c in r['children']])
    load_missing(effect_names)
    status, targets, entries = [], {}, {}
    if legacy:
        status.append('检测到旧版模组烟雾挂载；未修改或清除该挂载，请检查可能的覆盖。')
    for name in lookup:
        rows = found[name.casefold()]
        remember(rows)
        active = [r for r in rows if r['type'].casefold() == 'effectbundle' and r['path'].casefold().endswith('.tweak')]
        projectiles = projectiles_by_name[name]
        if projectiles:
            remember(projectiles)
            refs = unique_names(r['effect'] for r in projectiles)
            if not refs:
                child_names = {c for row in projectiles for c in row['children']}
                candidates = {c.casefold(): found[c.casefold()] for c in child_names}
                for matches in candidates.values():
                    remember(matches)
                refs = unique_names(row['name'] for matches in candidates.values() for row in matches
                                    if row['type'].casefold() == 'effectbundle' and row['path'].casefold().endswith('.tweak'))
            if len(refs) != 1:
                raise ValueError(name + '：投射物效果缺失或不唯一。')
            ref = refs[0]
            matches = found[ref.casefold()]
            remember(matches)
            active = [r for r in matches if r['type'].casefold() == 'effectbundle' and r['path'].casefold().endswith('.tweak')]
        if not active:
            if name in MOD_EFFECTS:
                continue
            if name in BUILTIN:
                status.append(name + '：未找到对应效果，未覆盖')
                continue
            raise ValueError(name + '：未找到对应效果或投射物。')
        if len(active) > 1:
            one = unique_effect(active)
            active = [one] if one else active
        if len(active) != 1:
            if name in BUILTIN or name in MOD_EFFECTS:
                status.append(name + '：存在同名模板冲突，未覆盖')
                continue
            raise ValueError(name + '：同名效果存在多份定义。')
        row = active[0]
        if name in BUILTIN:
            canonical = BUILTIN_PATHS[name.casefold()]
            if not row['path'].casefold().startswith(canonical):
                status.append(name + '：非原版同名效果，未覆盖')
                continue
        with zipfile.ZipFile(row['archive']) as source:
            data = source.read(row['path'])
        sources.add(row['archive'], row['path'], data)
        if b'bf2oe_smoke_' in data.lower():
            status.append(name + '：检测到历史手工烟雾资源，本工具不覆盖')
            continue
        targets.setdefault((row['archive'], row['name'].casefold()), []).append((name, row['name'], row['path']))

    adaptive = {}
    builtin_mesh = None
    for index, ((archive, effect_key), rows) in enumerate(targets.items(), 1):
        effect_name = rows[0][1]
        # The two default vanilla effects keep the R2 bounds and lifetime.
        builtin = next((x for x in BUILTIN if x.casefold() == effect_key
                        and rows[0][2].casefold().startswith(BUILTIN_PATHS[x.casefold()])), None)
        if builtin:
            with zipfile.ZipFile(archive) as source:
                body = source.read(rows[0][2])
                blocks = effect_ranges.blocks(source)
                reports = [x for x in effect_ranges.report_blocks(blocks)
                           if x['effect'].casefold() == effect_key and x['path'].casefold() == rows[0][2].casefold()]
                for effect in reports:
                    for child in effect['children']:
                        for definition in child['definitions']:
                            sources.add(archive, definition['path'], source.read(definition['path']))
            if len(reports) != 1:
                status.append(effect_name + '：效果定义不唯一，未覆盖')
                continue
            index_by_name = {}
            for block in blocks:
                index_by_name.setdefault(block['name'].casefold(), []).append(block)
            seconds, reason = build_adaptive.duration(reports[0], index_by_name)
            fixed, fixed_reason = build_adaptive.fixed_effect_duration(reports[0])
            half = (6.5, 6.75, 6.5)
            authored_size = build_adaptive.estimate_effect(reports[0], center_on_layers=False).get('half_extents')
            size_for_filter = [min(a, b) for a, b in zip(half, authored_size)] if authored_size else None
            decision = smoke_filter.classify(effect_name, size_for_filter, seconds, **thresholds)
            authored_ttl = [value.strip().casefold() for value in reports[0].get('effect_ttl', [])]
            if fixed is None and authored_ttl != ['crd_none/-1/0/0']:
                status.append(effect_name + '：效果寿命声明不明确，未覆盖')
                continue
            if fixed is not None and smoke_filter.classify(effect_name, half, fixed, **thresholds)['decision'] != 'include':
                status.append(effect_name + '：效果时长不符合筛选，未覆盖')
                continue
            if decision['decision'] != 'include':
                checks = decision['failed'] + decision['unknown']
                status.append(effect_name + '：未通过生成条件（' + ', '.join(checks) + '）；未覆盖')
                continue
            stem = 'bf2oe_smoke_hgr_t1' if builtin == BUILTIN[0] else 'bf2oe_smoke_vehicle_t1'
            patched = patch_builtin(body, effect_name, stem, round(seconds + 0.05, 3))
            folder = 'BF2OE_Smoke/' + stem + '/'
            add_content(entries, rows[0][2], patched)
            add_content(entries, folder + 'init.con',
                        ('rem BF2OE smoke collision\r\nCollisionManager.createTemplate ' + stem + '\r\n').encode('ascii'))
            if builtin_mesh is None:
                builtin_mesh = scalable_mesh.generate_bytes(half, scratch_root=pathlib.Path(temp), cache=mesh_cache)
            add_content(entries, folder + 'Meshes/' + stem + '.collisionmesh', builtin_mesh)
            for original, _, _ in rows:
                status.append(original + '：已生成固定 R2 范围（运行加载待验证）')
        else:
            adaptive.setdefault(archive, {})[effect_key] = rows
    for index, (archive, group) in enumerate(adaptive.items(), 1):
        output = pathlib.Path(temp) / ('smoke-candidate-' + str(index) + '.zip')
        optional = [key for key, rows in group.items() if global_names or all(name in MOD_EFFECTS for name, _, _ in rows)]
        report = build_adaptive.build(archive, output, 'u' + str(index), chosen=list(group), optional_effects=optional, mesh_cache=mesh_cache, **thresholds)
        generated = {effect['effect'].casefold() for change in report['changes'] for effect in change['effects']}
        for key, rows in group.items():
            if key not in generated:
                reason = next((item['reason'] for item in report['skipped']
                               if item['effect'].casefold() == key and 'create-only' not in item['reason']), '参数不足')
                if not global_names and any(original not in MOD_EFFECTS for original, _, _ in rows):
                    raise ValueError(rows[0][0] + '：' + reason + '；未应用。')
                status.append(rows[0][0] + '：' + reason + '；未覆盖')
            else:
                status.extend(original + '：已生成估算范围（运行加载待验证）' for original, _, _ in rows)
        if not generated:
            continue
        with zipfile.ZipFile(output) as candidate:
            for change in report['changes']:
                sources.add(archive, change['path'], candidate.read('original/' + change['path']))
        with zipfile.ZipFile(archive) as source:
            for effect in effect_ranges.report(source, generated):
                key = effect['effect'].casefold()
                if key not in generated or effect['path'].casefold() != group[key][0][2].casefold():
                    continue
                for child in effect['children']:
                    for definition in child['definitions']:
                        sources.add(archive, definition['path'], source.read(definition['path']))
        add_zip_content(entries, output, 'patched/')
        add_zip_content(entries, output, 'new/')
    if [p.read_bytes() for p in configs] != before or source_times(archives) != archive_stamps:
        raise ValueError('模组归档或配置在扫描期间发生变化，请重试。')
    if missing:
        status.append('模组有 ' + str(len(missing)) + ' 个声明归档缺失，覆盖可能不完整。')
    if not entries:
        return None, status
    add_content(entries, MARKER_PATH, MARKER_BODY)
    source_rows = sources.json_rows()
    probe_rows = [value for _, value in sorted(probes.items())]
    host_settings = {'schema': 2, 'generatorRevision': 6,
                     'minLifetimeMs': round(min_duration*1000), 'minAxisMm': round(min_axis_size*1000), 'mod': mod.name.lower(),
                     'names': sorted({name.lower() for name in names}), 'sources': source_rows,
                     'probes': probe_rows}
    add_content(entries, HOST_SETTINGS_PATH,
                json.dumps(host_settings, ensure_ascii=True, separators=(',', ':')).encode('ascii'))
    runtime_guard = runtime_sources(root, source_rows, probe_rows)
    # The metadata and the copied script bytes must describe the same source
    # snapshot. A later change is caught by the native startup metadata gate.
    sources.verify_current()
    if ([p.read_bytes() for p in configs] != before or source_times(archives) != archive_stamps
            or runtime_sources(root, source_rows, probe_rows) != runtime_guard):
        raise ValueError('烟雾来源在生成期间发生变化，请重试。')
    add_content(entries, RUNTIME_SOURCES_PATH, runtime_guard)
    overlay = pathlib.Path(temp) / 'smoke-overlay.zip'
    if len(entries) > 1024 or any(len(name.encode('utf-8')) >= 512 for name, _ in entries.values()):
        raise ValueError('烟雾资源项数或路径长度超过原生挂载上限。')
    with zipfile.ZipFile(overlay, 'x', zipfile.ZIP_DEFLATED, allowZip64=False) as output:
        for _, (name, data) in sorted(entries.items()):
            output.writestr(name, data, compress_type=zipfile.ZIP_STORED if name in (MARKER_PATH, RUNTIME_SOURCES_PATH) else zipfile.ZIP_DEFLATED)
    if overlay.stat().st_size > 64 * 1024 * 1024:
        raise ValueError('烟雾资源包超过 64 MiB，未应用。')
    with zipfile.ZipFile(overlay) as verify:
        if verify.testzip() is not None or verify.read(MARKER_PATH) != MARKER_BODY:
            raise ValueError('烟雾资源包校验失败。')
    return overlay.read_bytes(), status


def empty_scan_key(root, mod, min_ms, axis_mm, names):
    configs = [find_config(mod, side+'Archives.con') for side in ('Server','Client')]
    probes = {}
    mounted(root, mod, configs, probes)
    rows = [{'file': p.relative_to(root).as_posix()} for p in configs]
    guard = runtime_sources(root, rows, list(probes.values()))
    return (EMPTY_SCAN_MAGIC + mod.name.lower().encode('ascii') + b'\0' +
            (','.join(sorted(n.lower() for n in names))).encode('ascii') + b'\0' + struct.pack('<II',min_ms,axis_mm) + guard)


def main(request, temp, mesh_cache=None):
    root = pathlib.Path(request['game_root']).resolve()
    modname = request['mod']
    if not valid_mod_name(modname):
        raise ValueError('模组名称包含非 ASCII、保留字符或不支持的路径形式，无法按模组安全挂载。')
    mod = lexical_path(root / 'mods' / modname)
    if mod.parent != lexical_path(root / 'mods') or not mod.is_dir():
        raise ValueError('模组路径无效。')
    names = request['names']
    if not isinstance(names, list) or any(not isinstance(n, str) for n in names):
        raise ValueError('烟雾名称列表无效。')
    own_base = root / 'BF2OE'
    resource_base = own_base / 'resources'
    output_dir = resource_base / 'smoke'
    # Validate every existing parent before mkdir, so an existing junction
    # cannot cause even a temporary write outside the selected game root.
    for parent in (own_base, resource_base, output_dir):
        if redirected(parent):
            raise ValueError('烟雾私有资源目录存在重定向: ' + str(parent))
        if parent.exists() and not parent.resolve().is_relative_to(root):
            raise ValueError('烟雾私有资源目录指向游戏目录外: ' + str(parent))
    receipt_dir = output_dir / '_receipts'
    lock_dir = output_dir / '_locks'
    pending_dir = output_dir / '_pending'
    for parent in (receipt_dir, lock_dir, pending_dir):
        if redirected(parent) or (parent.exists() and not parent.resolve().is_relative_to(output_dir.resolve())):
            raise ValueError('烟雾私有资源目录存在重定向: ' + str(parent))
    own = output_dir / (modname.lower() + '.zip')
    receipt = receipt_dir / (modname.lower() + '.zip')
    pending = pending_dir / (modname.lower() + '.pending')
    if not request['enabled'] and not any(os.path.lexists(p) for p in (own, receipt, pending)):
        return '当前模组没有修改器管理的烟雾资源。'
    output_dir.mkdir(parents=True, exist_ok=True)
    if not output_dir.resolve().is_relative_to(root):
        raise ValueError('烟雾私有资源目录指向游戏目录外。')
    for parent in (receipt_dir, lock_dir, pending_dir):
        parent.mkdir(exist_ok=True)
        if redirected(parent) or not parent.resolve().is_relative_to(output_dir.resolve()):
            raise ValueError('烟雾私有资源目录存在重定向: ' + str(parent))
    lock_path = lock_dir / (modname.lower() + '.lock')
    for path in (own, receipt, lock_path, pending):
        if redirected(path) or (path.exists() and not path.resolve().is_relative_to(output_dir.resolve())):
            raise ValueError('烟雾私有资源路径存在重定向: ' + str(path))
    with lock_path.open('a+b') as lock:
        lock.seek(0, os.SEEK_END)
        if lock.tell() == 0:
            lock.write(b'\0')
            lock.flush()
        lock.seek(0)
        try:
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise ValueError('当前模组烟雾资源正在由另一个修改器处理。')
        try:
            paths = [own, receipt]
            recover(pending, paths)
            old = [raw_read(path) for path in paths]
            if (old[0] is None) != (old[1] is None) or (old[0] is not None and old[0] != old[1]):
                raise ValueError('已有烟雾私有资源缺少收据或被修改，拒绝覆盖。')
            if not request['enabled']:
                if old[0] is not None:
                    commit(pending, [(own, None), (receipt, None)], old)
                return '已关闭所选模组的私有烟雾资源；未修改模组文件或历史手工资源。'
            min_ms, axis_mm = request.get('min_lifetime_ms',4000), request.get('min_axis_mm',3000)
            cache = receipt_dir / (modname.lower() + '.empty')
            check_empty = None
            if request.get('global_names'):
                check_empty = empty_scan_key(root, mod, min_ms, axis_mm, names)
                if old[0] is None and not redirected(cache) and cache.is_file() and cache.stat().st_size == len(check_empty) and cache.read_bytes()==check_empty:
                    return '来源和过滤条件未变，跳过上次未匹配的模组。'
            body, status = prepare_overlay(root, mod, names, temp, mesh_cache=mesh_cache, global_names=request.get("global_names",False),
                min_duration=min_ms / 1000.0, min_axis_size=axis_mm / 1000.0)
            if body is None:
                if old[0] is not None and (not request.get('global_names') or any('声明归档缺失' in line for line in status)):
                    raise ValueError('没有可生成的烟幕资源；保留此前私有资源。' + '\n' + '\n'.join(status))
                if request.get('global_names'):
                    if check_empty != empty_scan_key(root, mod, min_ms, axis_mm, names):
                        raise ValueError('模组来源在判断空结果期间发生变化，请重试。')
                    if old[0] is not None:
                        commit(pending, [(own,None), (receipt,None)], old)
                    if not redirected(cache):
                        mod_key = modname.lower().encode('ascii') + b'\0'
                        owned_prefixes = (EMPTY_SCAN_MAGIC + mod_key, PREVIOUS_EMPTY_SCAN_MAGIC + mod_key)
                        if not cache.exists() or (cache.is_file() and cache.stat().st_size<=102400 and cache.read_bytes().startswith(owned_prefixes)):
                            atomic_write(cache,check_empty)
                    return '没有符合条件的烟效。'
                raise ValueError('\n'.join(status + ['没有可生成的烟幕资源。请核对所选模组和烟雾名称后重试。']))
            commit(pending, [(own, body), (receipt, body)], old)
            return '\n'.join(status + ['已准备 BF2OE 私有资源包；实际挂载与遮蔽需要游戏验证。'])
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def run_request(request, temp):
    if 'mods_to_prepare' not in request:
        return main(request, temp)
    results, errors = [], []
    mesh_cache = {}
    for name in request['mods_to_prepare']:
        try:
            with tempfile.TemporaryDirectory(dir=temp) as work:
                message = main(dict(request, mod=name, global_names=True), work, mesh_cache)
            results.append(name + '：' + message)
        except (OSError, ValueError, zipfile.BadZipFile, KeyError) as error:
            errors.append(name + '：' + str(error))
    if errors:
        results.extend(errors)
        raise ValueError('\n'.join(results))
    return '\n'.join(results)


if __name__ == '__main__':
    try:
        request = json.loads(pathlib.Path(sys.argv[1]).read_text(encoding='utf8'))
        print(run_request(request, sys.argv[2]))
    except Exception as error:
        print(str(error), file=sys.stderr)
        raise SystemExit(1)
