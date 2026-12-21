#!/usr/bin/env python3
"""Build the current offline HTML, clipboard list and v2 .ini examples.

The source JSON is internal documentation data, never a weapon Profile.
The retained v493 DOCX is historical; this generator deliberately does not
regenerate it or advertise it as the current guide. No game resources change.
"""
from pathlib import Path
import argparse
import html
import json

ROOT = Path(__file__).resolve().parent
EXAMPLES = Path('Examples/WeaponActions2')
PROFILE_TEMPLATES = ROOT.parents[3] / 'ProfileTemplates'
MCX_PROFILE = ROOT.parents[3] / 'build-tools/weapon-profile-sources/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini'
BLANK_FILE = 'weapon-template.ini'
BLANK_ENGLISH_FILE = 'weapon-template.en.ini'
LEGACY = ('MCX_weapon.json', 'MK47_weapon.json',
          'MK47_minimal_no_fast.json', 'MK47_fast_reuse.json')
CSS = '''body{margin:0;background:#f3f6fa;color:#202a35;font:15px "Microsoft YaHei",sans-serif;line-height:1.7}#nav{position:fixed;top:0;left:0;bottom:0;width:205px;overflow:auto;background:#193b60;padding:18px 14px}#nav strong{display:block;color:#fff;margin:0 4px 10px}#nav a{display:block;color:#eef5ff;text-decoration:none;padding:8px 4px;border-bottom:1px solid #406080}#nav a:focus,#nav a:hover{background:#2c5079}#content{margin-left:235px;max-width:1080px;padding:24px 30px}h1{font-size:27px;color:#000;margin:0 0 6px}h2{font-size:23px;color:#000;margin-top:0}h3{font-size:14px;color:#000;margin-bottom:5px}section{background:#fff;border:1px solid #dde4ed;padding:22px 25px;margin:22px 0}table{border-collapse:collapse;width:100%;margin:12px 0 18px;table-layout:fixed}th,td{border:1px solid #d9d9d9;padding:9px 11px;vertical-align:top;word-wrap:break-word}th{color:#fff;background:#193b60;text-align:left}tr:nth-child(even){background:#f2f5f8}.note{font-weight:bold;border-left:4px solid #b8831f;background:#fff8e8;padding:10px 13px}pre{font:13px/1.55 Consolas,monospace;white-space:pre;overflow-x:auto;padding:12px;background:#f2f4f7;border:1px solid #e1e6ec}#hint{color:#596774}.path{font-size:12px;color:#596774;word-wrap:break-word}@media(max-width:760px){#nav{position:static;width:auto;padding:12px 18px}#nav a{display:inline-block;border:0;margin-right:12px;padding:4px 0}#content{margin:0;padding:18px 12px}section{padding:18px 14px}th,td{padding:7px 6px;font-size:13px}h1{font-size:24px}h2{font-size:21px}}@media print{#nav{display:none}#content{margin:0;padding:0;max-width:none}section{page-break-before:always;border:0;margin:0;padding:0}section:first-of-type{page-break-before:auto}pre{white-space:pre-wrap;word-wrap:break-word}h2,h3{page-break-after:avoid}tr{page-break-inside:avoid}}'''


def profile_text(profile, english=False):
    if profile == 'mcx':
        lines = MCX_PROFILE.read_text(encoding='utf-8').splitlines(keepends=True)
        return ''.join(line for line in lines if not (line.startswith('rem ') and '.inc' in line.lower()))
    if profile == 'blank':
        name = BLANK_ENGLISH_FILE if english else BLANK_FILE
        return (PROFILE_TEMPLATES / name).read_text(encoding='utf-8')
    raise ValueError('Unknown tutorial profile: ' + profile)


def blank_layout(text):
    return ['rem ' if line.startswith('rem ') else line for line in text.splitlines()]


def blank_preview(code, hints, translate):
    keys = [line for line in code.splitlines() if line and not line.startswith('rem ')]
    if [item['Key'] for item in hints] != keys or any(
        type(item['Required']) is not bool or not item['Text'].strip() for item in hints
    ):
        raise ValueError('Blank INI value hints must follow all template keys')
    by_key = {item['Key']: item for item in hints}
    lines = []
    for line in code.splitlines():
        hint = by_key.get(line)
        escaped = html.escape(line)
        if hint:
            escaped += '<span class="value-hint">    ' + html.escape(translate(hint['Text'])) + '</span>'
            if hint['Required']:
                escaped = '<span class="required">' + escaped + '</span>'
        lines.append(escaped)
    return '\n'.join(lines) + '\n'


def render_html(info, profiles, lang, translate):
    def prose(text):
        return html.escape(translate(text))

    pages = info['pages']
    parts = [f'<!doctype html><html lang="{lang}"><head><meta charset="utf-8">',
             '<meta name="viewport" content="width=device-width, initial-scale=1">',
             '<meta http-equiv="X-UA-Compatible" content="IE=edge"><title>',
             prose(info['title']), '</title><style>', CSS,
             '.required{color:#a12622;font-weight:bold}.value-hint{color:#596774}'
             '.required .value-hint{color:inherit}p{overflow-wrap:break-word;word-wrap:break-word}',
             '</style></head><body><div id="nav" role="navigation" aria-label="', prose('目录'), '"><strong>',
             prose('武器动作说明'), '</strong>']
    parts.extend('<a href="#' + html.escape(p['id']) + '">' + prose(p['title']) + '</a>' for p in pages)
    parts.extend(['</div><div id="content" role="main"><h1>', prose(info['title']), '</h1><div id="hint">',
                  prose(info['subtitle']), '</div>'])
    for page in pages:
        parts.extend(['<section id="', html.escape(page['id']), '"><h2>', prose(page['title']), '</h2>'])
        for block in page['blocks']:
            kind = block['type']
            if kind == 'table':
                if len(block['widths']) != len(block['headers']) or abs(sum(block['widths']) - 1) > 0.001:
                    raise ValueError('Invalid table widths in ' + page['id'])
                if any(len(row) != len(block['headers']) for row in block['rows']):
                    raise ValueError('Invalid table row in ' + page['id'])
                parts.append('<table><colgroup>' + ''.join('<col style="width:%.1f%%">' % (w * 100) for w in block['widths']) + '</colgroup><thead><tr>')
                parts.extend('<th scope="col">' + prose(value) + '</th>' for value in block['headers'])
                parts.append('</tr></thead><tbody>')
                parts.extend('<tr>' + ''.join('<td>' + prose(value).replace('\n', '<br>') + '</td>' for value in row) + '</tr>' for row in block['rows'])
                parts.append('</tbody></table>')
            elif kind == 'tree':
                parts.extend(['<pre>', html.escape(block['text']), '</pre>'])
            elif kind == 'code':
                profile = block['profile']
                code = profiles[profile]
                preview = (blank_preview(code, info['blankValueHints'], translate)
                           if profile == 'blank' else html.escape(code))
                parts.extend(['<h3>', prose(block['label']), '</h3><pre><code>', preview, '</code></pre>'])
            elif kind in ('p', 'note', 'requirement'):
                css_class = {'note': ' class="note"', 'requirement': ' class="required"'}.get(kind, '')
                parts.extend(['<p' + css_class + '>', prose(block['text']), '</p>'])
            else:
                raise ValueError('Unknown manual block: ' + kind)
        parts.append('</section>')
    parts.append('</div></body></html>\n')
    return ''.join(parts)


def build(info):
    pages = info['pages']
    ids = [page['id'] for page in pages]
    if len(set(ids)) != len(ids):
        raise ValueError('Duplicate manual section IDs')

    translations = json.loads((ROOT / 'weapon-actions.en.json').read_text(encoding='utf-8'))
    used_keys = set()

    def english(text):
        translation = translations.get(text)
        if not isinstance(translation, str) or not translation.strip():
            raise ValueError('Missing English manual text: ' + text)
        used_keys.add(text)
        return translation

    outputs = {}
    codes = []
    profiles = {}
    english_blank = profile_text('blank', english=True).rstrip() + '\n'
    for page in pages:
        for block in page['blocks']:
            if block['type'] != 'code':
                continue
            profile = block['profile']
            if profile not in profiles:
                profiles[profile] = profile_text(profile).rstrip() + '\n'
            code = profiles[profile]
            if block.get('copy'):
                item = {'Id': profile, 'Label': block['label'], 'Code': code.replace('\n', '\r\n'),
                        'FileName': block.get('exportName')}
                if profile == 'blank':
                    item['EnglishCode'] = english_blank.replace('\n', '\r\n')
                    item['ValueHints'] = [
                        {**hint, 'EnglishText': english(hint['Text'])}
                        for hint in info['blankValueHints']
                    ]
                codes.append(item)
            if block.get('exportName'):
                name = block['exportName']
                if Path(name).name != name or not name.endswith('.ini'):
                    raise ValueError('Unsafe export name')
                statements = [line.strip() for line in code.splitlines()
                              if line.strip() and not line.lstrip().lower().startswith('rem ')]
                if not statements:
                    raise ValueError('Exportable example has no configuration statements: ' + block['label'])
            if block.get('exampleFile'):
                name = block['exampleFile']
                if Path(name).name != name or not name.endswith('.ini'):
                    raise ValueError('Unsafe example output name')
                target = EXAMPLES / name
                if target in outputs:
                    raise ValueError('Duplicate example output: ' + name)
                outputs[target] = code

    if blank_layout(profiles['blank']) != blank_layout(english_blank):
        raise ValueError('English blank INI must match the layout and fields of the Chinese template')
    outputs[Path('weapon-actions.html')] = render_html(info, profiles, 'zh-CN', lambda text: text)
    outputs[Path('weapon-actions.en.html')] = render_html(info, dict(profiles, blank=english_blank), 'en', english)
    unused = translations.keys() - used_keys
    if unused:
        raise ValueError('Unused English manual text: ' + ', '.join(sorted(unused)))
    outputs[Path('weapon-actions-codes.json')] = json.dumps(codes, ensure_ascii=False, indent=2) + '\n'
    outputs[EXAMPLES / 'README.md'] = '''# 当前武器动作配置

- `MCX_weapon.ini` 与 MCX 配套资源一致。
- `weapon-template.ini` 保留全部栏目，值均留空。

配置用 UTF-8 保存，文件名与武器的 `.tweak` 同名，放在该武器的 `BF2OE` 子目录。改完重启游戏。

从 `work/bf2-native` 运行 `python Tutorials/Source/build_weapon_actions_manual.py` 重新生成。加上 `--check` 只检查一致性。
'''
    return outputs


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out', type=Path, default=ROOT.parent)
    parser.add_argument('--text-only', action='store_true', help='Compatibility flag; current generation is always text-only.')
    parser.add_argument('--check', action='store_true', help='Check generated files without writing.')
    args = parser.parse_args()
    info = json.loads((ROOT / 'weapon-actions.manual.json').read_text(encoding='utf-8'))
    outputs = build(info)
    targets = {args.out / relative: body for relative, body in outputs.items()}
    mismatches = []
    for path, text in targets.items():
        if args.check:
            if not path.is_file() or path.read_bytes() != text.encode('utf-8'):
                mismatches.append(str(path))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding='utf-8', newline='\n')
    legacy = [name for name in LEGACY if (args.out / 'Examples/WeaponActions492' / name).exists()]
    if legacy:
        raise SystemExit('Remove superseded current JSON examples: ' + ', '.join(legacy))
    if mismatches:
        raise SystemExit('Out-of-date generated tutorial files: ' + ', '.join(mismatches))
    print(('Checked' if args.check else 'Generated') + ' %d current tutorial files and templates.' % len(targets))


if __name__ == '__main__':
    main()
