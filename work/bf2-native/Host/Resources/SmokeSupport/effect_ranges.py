"""Report authored smoke emission parameters without claiming actual bounds."""
import argparse
import json
import pathlib
import re
import zipfile

DECL = re.compile(r'^\s*ObjectTemplate\.(create|activeSafe)\s+(\S+)\s+(\S+)', re.I)
PROP = re.compile(r'^\s*ObjectTemplate\.(\S+)\s+(.+?)\s*$', re.I)
FIELDS = {'emittertype', 'emitradius', 'emitrangex', 'emitrangey', 'emitrangez', 'emitspeed',
          'randomspeed', 'randomdirectionangle', 'emitdirection', 'emittime',
          'emitdelay', 'islooping', 'timetolive', 'randomtimetolive', 'windaffectionfactor',
          'particlesize', 'particlemaxsize', 'randomsize', 'sizegraph', 'emitspeedgraph',
          'gravity', 'gravitygraph', 'airresistance', 'islocalsystem', 'lod', 'loddistance',
          'prewarmtime', 'randomradialdirection', 'radialdirection', 'particlecount',
          'emitfrequency', 'collisionenable'}

def blocks(z):
    data = []
    for path in sorted(z.namelist(), key=str.casefold):
        if not path.lower().endswith(('.con', '.tweak', '.inc')):
            continue
        current = None
        for line_no, line in enumerate(z.read(path).decode('latin1').splitlines(), 1):
            if re.match(r'^\s*(rem\b|//|#)', line, re.I):
                continue
            m = DECL.match(line)
            if m:
                if current:
                    data.append(current)
                current = {'path': path, 'line': line_no, 'kind': m.group(1),
                           'type': m.group(2), 'name': m.group(3), 'props': []}
                continue
            m = PROP.match(line)
            if current and m:
                current['props'].append({'key': m.group(1), 'value': m.group(2), 'line': line_no})
        if current:
            data.append(current)
    return data

def report(z, extra_names=()):
    return report_blocks(blocks(z), extra_names)


def report_blocks(all_blocks, extra_names=()):
    extras = {str(x).casefold() for x in extra_names}
    index = {}
    for b in all_blocks:
        index.setdefault(b['name'].casefold(), []).append(b)
    result = []
    for effect in all_blocks:
        if effect['type'].lower() != 'effectbundle' or effect['kind'].lower() != 'activesafe' or ('smoke' not in effect['name'].lower() and effect['name'].casefold() not in extras):
            continue
        children = []
        for prop in effect['props']:
            k = prop['key'].lower()
            if k == 'addtemplate':
                child = {'name': prop['value'].split()[0], 'line': prop['line'], 'position': None,
                         'rotation': None, 'definitions': []}
                children.append(child)
            elif k in ('setposition', 'setrotation') and children:
                children[-1]['position' if k == 'setposition' else 'rotation'] = prop['value']
        for child in children:
            definitions = index.get(child['name'].casefold(), [])
            child['definition_types'] = sorted({d['type'].casefold() for d in definitions})
            for d in definitions:
                p = [{'name': x['key'], 'value': x['value'], 'line': x['line']}
                     for x in d['props'] if x['key'].lower() in FIELDS]
                if p:
                    child['definitions'].append({'path': d['path'], 'line': d['line'],
                                                  'type': d['type'], 'parameters': p})
            if not child['definitions']:
                child['status'] = 'no supported particle parameters found in this archive; may be sound, nested effect or external'
            elif len(child['definitions']) > 1:
                child['status'] = 'multiple definitions; load order unknown'
            else:
                child['status'] = 'declared parameters only; actual bounds unknown'
        result.append({'effect': effect['name'], 'path': effect['path'], 'line': effect['line'],
                       'children': children,
                       'effect_ttl': [p['value'] for p in effect['props'] if p['key'].lower() == 'timetolive']})
    return result

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('archive', type=pathlib.Path)
    parser.add_argument('--output', type=pathlib.Path, required=True)
    args = parser.parse_args()
    if args.archive.resolve() == args.output.resolve():
        parser.error('Output must differ from the input archive')
    with zipfile.ZipFile(args.archive) as z:
        result = report(z)
    data = {'scope': 'authored parameters, not actual particle bounds', 'archive': str(args.archive), 'effects': result}
    args.output.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding='utf-8')
    print('effects', len(result), 'output', args.output)

if __name__ == '__main__':
    main()
