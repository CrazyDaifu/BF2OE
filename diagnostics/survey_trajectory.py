"""Collect explicit scalar fields in mounted BF2 Objects archives. No script execution."""
import argparse
import json
import math
from pathlib import Path
import re
import zipfile

mount = re.compile(r'(?im)^\s*fileManager\.mountArchive\s+"?([^"\r\n]+?)"?\s+Objects\s*$')
line_re = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(activeSafe|active|create|velocity|drag|gravityModifier|projectileTemplate)[ \t]+([^\r\n]+)')


def blocks(data):
    # Ignore multiline comments. This remains a text survey, not an interpreter.
    data = re.sub(rb'(?ims)^[ \t]*beginrem\b.*?(?:^[ \t]*endrem\b|\Z)', b'', data)
    block = None
    for match in line_re.finditer(data):
        key, value = match[1].lower().decode(), match[2].decode('latin1').strip().split()
        if key in ('active','activesafe','create'):
            if block:
                yield block
            block = dict(kind=value[0].lower(), name=value[1]) if key != 'active' and len(value) >= 2 else None
        elif block and len(value) == 1:
            if key == 'projectiletemplate':
                block[key] = value[0]
            else:
                try:
                    number = float(value[0])
                except ValueError:
                    continue
                if math.isfinite(number):
                    block[key] = number
    if block:
        yield block


def survey(game):
    seen = set()
    skipped = []
    rows = []
    for mod in sorted((game/'mods').iterdir()):
        config = mod/'ServerArchives.con'
        if not config.is_file():
            continue
        for entry in mount.findall(config.read_text('latin1')):
            rel = Path(entry.strip().replace('\\','/'))
            if not rel.parts:
                continue
            archive = ((game if rel.parts[0].lower() == 'mods' else mod)/rel).resolve()
            if archive in seen:
                continue
            if not archive.is_relative_to(game) or not zipfile.is_zipfile(archive):
                skipped.append(str(archive))
                continue
            seen.add(archive)
            with zipfile.ZipFile(archive) as z:
                for item in z.infolist():
                    if not item.filename.lower().endswith(('.con','.tweak')) or item.file_size>4000000:
                        continue
                    try:
                        data = z.read(item)
                    except (RuntimeError,zipfile.BadZipFile,NotImplementedError):
                        skipped.append(item.filename)
                        continue
                    if not re.search(rb'(?i)\.(velocity|drag|gravityModifier)\s',data):
                        continue
                    for block in blocks(data):
                        if ('projectiletemplate' in block and 'velocity' in block or
                            'projectile' in block['kind'] and ('drag' in block or 'gravitymodifier' in block)):
                            rows.append(dict(archive=archive.relative_to(game).as_posix(), member=item.filename, **block))
    return dict(archives=len(seen), skipped=skipped, rows=rows)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game',type=Path)
    args = parser.parse_args()
    result = survey(args.game.resolve())
    rows = result['rows']
    result['folders'] = sorted({x['archive'].split('/')[1] for x in rows})
    result['ranges'] = {}
    for field in ('velocity', 'drag', 'gravitymodifier'):
        selected = [x[field] for x in rows if field in x and (
            'projectiletemplate' in x if field == 'velocity' else 'projectile' in x['kind'])]
        if selected:
            result['ranges'][field] = dict(count=len(selected), distinct=len(set(selected)),
                                           minimum=min(selected), maximum=max(selected))
    print(json.dumps(result))
