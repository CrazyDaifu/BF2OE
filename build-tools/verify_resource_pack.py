"""Check the R24 container, its native bindings and the host embedding contract."""
import ast
from pathlib import Path
from prepare_resource_inputs import PACK_PATH, read_lock, known_pack, verify_pack_bindings

ROOT = Path(__file__).resolve().parents[1]


def check_host(text, version):
    tree = ast.parse(text)
    def assigned(name):
        found = []
        for node in ast.walk(tree):
            if not isinstance(node, ast.Assign):
                continue
            if any(isinstance(target, ast.Name) and target.id == name for target in node.targets):
                found.append(node)
        return found

    def expression(node):
        return ast.unparse(node)

    pack_assignments = assigned('pack')
    if len(pack_assignments) != 1 or expression(pack_assignments[0].value) != "W / 'inputs/BF2OE.resources.zip'":
        raise ValueError('Resource build contract no longer reads the registered archive path')
    metadata_assignments = assigned('packMeta')
    if len(metadata_assignments) != 1 or expression(metadata_assignments[0].value) != "json.loads((W / 'resource-pack/artifacts/0.4.0/RESOURCE_PACK.json').read_text())":
        raise ValueError('Resource build contract no longer reads the fixed RESOURCE_PACK.json')

    assertions = [expression(node.test) for node in ast.walk(tree) if isinstance(node, ast.Assert)]
    required_assertions = (
        "sha(pack.read_bytes()) == packMeta['sha256'].lower()",
        "(W / 'drop/resource_bindings.hpp').read_bytes() == (W / 'resource-pack/artifacts/0.4.0/resource_bindings.hpp').read_bytes()",
    )
    for expected in required_assertions:
        if expected not in assertions:
            raise ValueError('Resource build contract is missing assertion: ' + expected)
    revision_guards = [expression(node.test) for node in ast.walk(tree) if isinstance(node, ast.If)]
    if not any("type(packMeta.get('packRevision')) is not int" in guard and "packMeta['packRevision'] < 1" in guard
               for guard in revision_guards):
        raise ValueError('Resource build contract no longer validates packRevision')

    copy_found = False
    for node in ast.walk(tree):
        if not isinstance(node, ast.Call) or not isinstance(node.func, ast.Attribute) or node.func.attr != 'write_bytes':
            continue
        if expression(node.func.value) == "O / 'BF2OE.resources.zip'" and len(node.args) == 1 and expression(node.args[0]) == 'pack.read_bytes()':
            copy_found = True
            break
    if not copy_found:
        raise ValueError('Resource build contract no longer copies the archive into the host build')

    info_fragments = []
    for node in assigned('info'):
        fragment = ast.get_source_segment(text, node) or expression(node)
        if 'ResourcePackInfo' in fragment:
            info_fragments.append(fragment)
    if len(info_fragments) != 1:
        raise ValueError('ResourcePackInfo generated fragment is missing or ambiguous')
    required_info_fields = (
        'ResourcePackInfo', 'pack.stat().st_size', 'sha(pack.read_bytes())',
        'Version="' + version + '"', "packMeta['packRevision']",
    )
    for expected in required_info_fields:
        if expected not in info_fragments[0]:
            raise ValueError('ResourcePackInfo generated fragment is missing: ' + expected)

    embedded_pair = False
    for node in ast.walk(tree):
        if not isinstance(node, ast.Tuple) or len(node.elts) != 2:
            continue
        if expression(node.elts[0]) == "O / 'BF2OE.resources.zip'" and isinstance(node.elts[1], ast.Constant) and node.elts[1].value == 'BF2OE.resources.zip':
            embedded_pair = True
            break
    if not embedded_pair:
        raise ValueError('Resource build contract does not embed BF2OE.resources.zip')


def check():
    lock = read_lock()
    known_pack((ROOT / PACK_PATH).read_bytes(), lock)
    verify_pack_bindings(ROOT, lock)
    text = (ROOT / 'work/bf2-native/build_current.py').read_text(encoding='utf-8-sig')
    check_host(text, lock['manifest']['packVersion'])
    return lock['manifest']['packRevision']


if __name__ == '__main__':
    print('Host and native resource contract verified, revision', check())
