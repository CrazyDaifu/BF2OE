"""Check production inputs by name, without importing code from the archive."""
import ast
import hashlib
import posixpath
import re

import release_metadata


def assignments(body):
    return {t.id: n.value for n in ast.parse(body).body if isinstance(n, ast.Assign)
            for t in n.targets if isinstance(t, ast.Name)}


def ai_inputs(read, require):
    """Read literal packaging declarations only. Never import a controller from a ZIP."""
    service = 'work/ai-service/'
    candidates = service + 'source/candidates/'
    recipe = assignments(read(service + 'prepare_product_runtime.py'))
    manifest = read(service + 'development/PACKAGE_MANIFEST.json')
    if hashlib.sha256(manifest).hexdigest() != ast.literal_eval(recipe['INPUT_MANIFEST_SHA256']):
        raise ValueError('AI input manifest does not match prepare_product_runtime.py')
    entry = service + ast.literal_eval(recipe['ENTRY'])
    require(entry)
    joint = posixpath.dirname(entry) + '/'
    component_path = joint + 'runtime_components.py'
    if not require(component_path):
        return
    components = assignments(read(component_path))
    for declaration in ('COMPONENTS', 'EXTRA_FILES'):
        for node in ast.walk(components[declaration]):
            if isinstance(node, ast.Constant) and isinstance(node.value, str):
                if node.value.endswith(('.py', '.hpp', '.cpp')):
                    require(candidates + node.value)

    def declared_set(name):
        value = recipe[name]
        if not isinstance(value, ast.Call) or not value.args:
            raise ValueError('Review AI packaging declaration: ' + name)
        return ast.literal_eval(value.args[0])

    for name in declared_set('RUNTIME_REQUIRED_SOURCES'):
        require(service + name)

    # Most product binaries share a stem with their translation unit. The bridge
    # and worker clock are built from different locations. The bridge ships twice.
    special = {
        'ai-aidll-bridge-20261024/output/AIDLL.dll': 'ai-aidll-bridge-20261024/bridge_core.cpp',
        'ai-path-expanded-20261023/clock_bridge.dll': 'ai-async-policy-20261023/clock_bridge.cpp',
    }
    pending = ['work/ai-parent-integration/test_live_file_hash.cpp']
    for name in declared_set('REBUILT'):
        if name == 'assets/ai-bridge/AIDLL.dll':
            continue
        rel = name.removeprefix('source/candidates/')
        pending.append(candidates + special.get(rel, posixpath.splitext(rel)[0] + '.cpp'))
    visited = set()
    while pending:
        name = pending.pop()
        if name in visited or not require(name):
            continue
        visited.add(name)
        for raw in includes(name, read):
            dep = posixpath.normpath(posixpath.join(posixpath.dirname(name), raw))
            if '/product-binding/' in dep:
                dep = 'work/ai-parent-integration/' + posixpath.basename(dep)
            if dep != 'work/ai-parent-integration/live_binding.generated.hpp':
                pending.append(dep)


def includes(name, read):
    for raw in re.findall(rb'^\s*#\s*include\s*"([^"]+)"', read(name), re.M):
        yield raw.decode().replace('\\', '/')


def check(files, read):
    paths = set(files)
    missing = set()

    def require(name):
        if name not in paths:
            missing.add(name)
            return False
        return True

    build_recipe = read('build-tools/build.py')
    if b'from release_metadata import' in build_recipe:
        for name in ('release_metadata.py', 'source_inputs.py', 'source_package.py', 'test_source_package.py'):
            require('build-tools/' + name)
        require(release_metadata.STATE)
        require('CHANGELOG.md')
    if '.github/workflows/source.yml' in paths and b'check_development.py' in read('.github/workflows/source.yml'):
        require('build-tools/check_development.py')
    if b'from release_gate import' in build_recipe:
        for name in ('build-tools/release_gate.py', 'build-tools/public_check.py', 'build-tools/test_release_gate.py',
                     'docs/user/guide.md', 'docs/user/guide.en.md', 'docs/user/troubleshooting.md'):
            require(name)
    if 'UPDATE.cmd' in paths:
        require('build-tools/git_update.py')
        require('build-tools/test_git_update.py')
    recipes = release_metadata.shaders(read)
    generated = {'lens-mvp/source/' + header for _, header in recipes}
    generated.update({
        'work/native/missing_texture_startup/ai_bridge_identity.generated.hpp',
        'work/hud-product/component/src/product_binding.generated.hpp',
        'work/hud-product/component/src/product_dll_identity.generated.hpp',
    })
    if generated & paths:
        raise ValueError('Unexpected generated inputs: ' + str(sorted(generated & paths)))
    for src, _ in recipes:
        require('lens-mvp/source/' + src)
    startup = 'work/native/missing_texture_startup/'
    for name in paths:
        if not name.startswith(('work/native/', 'lens-mvp/source/', 'work/hud-product/component/src/')):
            continue
        if '/tests/' in name or not name.endswith(('.cpp', '.h', '.hpp', '.hlsl', '.hlsli')):
            continue
        for dep in includes(name, read):
            target = posixpath.normpath(posixpath.join(posixpath.dirname(name), dep))
            if target in generated or target in paths:
                continue
            if name.startswith(startup) and startup + dep in paths:
                continue
            missing.add(target + ' (from ' + name + ')')

    host = 'work/bf2-native/'
    script = ast.parse(read(host + 'build_current.py'))
    inputs = [node.value for node in ast.walk(script) if isinstance(node, ast.Assign)
              and any(isinstance(t, ast.Name) and t.id == 'files' for t in node.targets)
              and isinstance(node.value, ast.List)]
    if len(inputs) != 1:
        raise ValueError('Review host C# input discovery')
    for source in ast.literal_eval(inputs[0]) + ['Program.cs', 'app.manifest', 'Assets/app.ico']:
        require(host + source)
    require('work/native/smoke_occlusion/host/SmokeIndependent.cs')
    for pattern in (r'MainForm\.Workspace.*\.cs', r'.*Dialog\.cs', r'Host/.+\.cs'):
        if not any(re.fullmatch(host + pattern, name) for name in paths):
            missing.add(host + pattern)

    ai_inputs(read, require)
    if b'from ai_trajectory import' in build_recipe:
        require('build-tools/ai_trajectory/__init__.py')
        require('build-tools/ai_trajectory/height_loop.asm')
    for name in ('prepare_inputs.py', 'prepare_ai_inputs.py', 'prepare_resource_inputs.py',
                 'prepare_audio_inputs.py', 'source_preflight.py', 'feature_relations.py',
                 'generate_settings_map.py'):
        require('build-tools/' + name)
    require(host + 'Host/Resources/SmokeSupport/package_support.py')
    for i in range(7):
        stem = f'bf2oe_fog_v1_{i}'
        for suffix in (stem + '.con', stem + '_bind.con', 'Meshes/' + stem + '.collisionmesh'):
            require('work/native/smoke_occlusion/assets/' + suffix)
    if missing:
        raise ValueError('Missing source inputs:\n' + '\n'.join(sorted(missing)))
