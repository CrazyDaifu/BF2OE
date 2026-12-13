"""List smoke-named EffectBundle declarations in an Objects archive."""
import argparse
import json
import pathlib
import re
import zipfile

DECL = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(activeSafe|create)[ \t]+EffectBundle[ \t]+([^\s]+)[ \t]*(?=\r?$)')
NEXT = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(?:create|activeSafe)[ \t]+')
COLLISION = re.compile(rb'(?im)^[ \t]*ObjectTemplate\.(collisionMesh|setCollisionMesh|hasCollisionPhysics)[ \t]+')

def discover(z, extra_names=()):
    extras = {str(x).casefold() for x in extra_names}
    result = []
    for path in sorted(z.namelist(), key=str.casefold):
        if not path.lower().endswith(('.con', '.tweak', '.inc')):
            continue
        data = z.read(path)
        for match in DECL.finditer(data):
            try:
                name = match.group(2).decode('ascii')
            except UnicodeDecodeError:
                continue
            if 'smoke' not in name.lower() and name.casefold() not in extras:
                continue
            following = NEXT.search(data, match.end())
            block = data[match.start():following.start()] if following else data[match.start():]
            conflicts = [m.group(1).decode('ascii') for m in COLLISION.finditer(block)]
            if match.group(1).lower() != b'activesafe':
                status = 'create-only; inspect companion tweak'
            elif conflicts:
                status = 'conflict: existing ' + ', '.join(conflicts)
            else:
                status = 'candidate; name only, actual usage unverified'
            result.append({'path': path, 'effect': name,
                           'line': data[:match.start()].count(b'\n') + 1,
                           'kind': match.group(1).decode('ascii'), 'status': status})
    return result

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('archive', type=pathlib.Path)
    parser.add_argument('--output', type=pathlib.Path)
    args = parser.parse_args()
    if args.output and args.archive.resolve() == args.output.resolve():
        parser.error('Output must differ from the input archive')
    with zipfile.ZipFile(args.archive) as archive:
        result = discover(archive)
    report = json.dumps(result, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(report, encoding='utf-8')
    print(report)

if __name__ == '__main__':
    main()
