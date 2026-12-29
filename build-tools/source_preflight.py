"""Small N28 regression gate. Reads source only; does not compile or repair files."""
from pathlib import Path
import ast
import json
import hashlib
import importlib.util
import re


def code_only(text):
    # Keep braces/tokens in code; ignore comments and quoted diagnostic strings.
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', ' ', text, flags=re.S)


def function_body(text, name):
    match = re.search(r'\b' + re.escape(name) + r'\s*\([^)]*\)\s*\{', text)
    if not match:
        raise ValueError('Missing function: ' + name)
    start = match.end()
    depth = 1
    for at in range(start, len(text)):
        depth += (text[at] == '{') - (text[at] == '}')
        if not depth:
            return text[start:at]
    raise ValueError('Unclosed function: ' + name)


def read_build_target(project_path, requested=None):
    project = json.loads(Path(project_path).read_text(encoding='utf-8-sig'))
    name = project.get('BuildOutputSubdirectory')
    from release_metadata import build_label
    try:
        label = build_label(project)
    except (TypeError, ValueError) as error:
        raise RuntimeError('BuildOutputSubdirectory must be a round directory such as BF2OE_R161, '
                           'optionally with a feature-build suffix such as BF2OE_R180S1.') from error
    if requested and requested != name:
        raise RuntimeError('Requested BF2OE_DIST_SUBDIR does not match the configured dist/' + name + '.')
    return name, label


def windows_version_parts(version):
    if not re.fullmatch(r'[0-9]+(?:\.[0-9]+){1,2}', version):
        raise ValueError('ProgramVersion must have two or three numeric parts.')
    parts = tuple(map(int, version.split('.')))
    if any(part > 65535 for part in parts):
        raise ValueError('ProgramVersion part exceeds the Windows version field range.')
    return parts + (0,) * (4 - len(parts))


def check_sources(root):
    root = Path(root).resolve()
    checks, files, warnings = [], [], []

    def check(name, condition, detail):
        if not condition:
            raise RuntimeError('N28 source preflight [' + name + ']: ' + detail)
        checks.append(name)

    def read_raw(relative):
        path = root / relative
        raw = path.read_bytes()
        files.append(dict(path=str(path), sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw)))
        return raw.decode('utf-8-sig')

    def read(relative):
        return code_only(read_raw(relative))

    launcher=read_raw('BUILD.cmd')
    read_raw('build-tools/build.py')
    read_raw('work/bf2-native/project.json')
    read_build_target(root/'work/bf2-native/project.json')
    import release_metadata
    release_metadata.check(lambda name: (root / name).read_bytes())
    check('launcher_output_identity', not re.search(r'^\s*set\s+"?BF2OE_DIST_SUBDIR=', launcher, re.M | re.I),
          'The launcher must leave the configured build target and optional caller identity check intact.')

    # Catch aggregate UI/draft omissions before an expensive native build.
    ui_contract_path = root / 'tests-495/test_weapon_mainform_draft.py'
    read_raw('tests-495/test_weapon_mainform_draft.py')
    ui_spec = importlib.util.spec_from_file_location('preflight_weapon_ui_contract', ui_contract_path)
    ui_contract = importlib.util.module_from_spec(ui_spec)
    ui_spec.loader.exec_module(ui_contract)
    try:
        main_form = read_raw('work/bf2-native/MainForm.cs')
        weapon_module = read_raw('work/bf2-native/WeaponActionModule.cs')
        ui_keys = ui_contract.validate_rows(read_raw('work/bf2-native/FeatureUiRows.cs'), main_form, weapon_module)
        ui_contract.validate_workspace_projection(ui_keys, main_form, read_raw('work/bf2-native/MainForm.WorkspaceCatalog.cs'), weapon_module)
    except (ValueError, IndexError, StopIteration) as error:
        check('weapon_action_ui_draft_mapping', False, str(error))
    check('weapon_action_ui_draft_mapping', bool(ui_keys),
          'Every aggregate capability needs its canonical row and editable draft projection.')

    registry494=json.loads(read_raw('work/bf2-native/settings-registry.json'))
    groups494={row['group']:row for row in registry494['sharedDispatchExpressions']}
    check('prerequisite_dispatch_494',all(groups494[name]['currentCv90Expression']=='true' for name in ('input-binding','equipment-lifecycle','equipment-receive-shared','custom-kit-lifecycle-bootstrap')),'Shared prerequisites must remain installed with every optional consumer disabled.')
    check('prerequisite_no_new_switches_494',registry494['prerequisitePolicy']['persistedSwitches'] is False and bool(registry494['prerequisiteMechanisms']),'Prerequisite grouping adds no disabling key; approved fixed feature legacy fields remain in the ABI and normalize separately.')
    check('profile_shared_parser_494','WeaponProfileParser.h' in read_raw('build-tools/profile_check.cpp') and 'WeaponProfile::References' in read_raw('work/native/action_core/WeaponProfileBinding.h'),'Offline and runtime checks must reuse the production parser and reference walk.')
    # Read-only projection check: never regenerate or repair a stale identity.
    read_raw('build-tools/weapon-profiles.json')
    read_raw('build-tools/generate_weapon_profile_identity.py')
    read_raw('work/native/action_core/WeaponProfileRegistration.h')
    generator_spec = importlib.util.spec_from_file_location('preflight_weapon_profile_identity', root / 'build-tools/generate_weapon_profile_identity.py')
    generator = importlib.util.module_from_spec(generator_spec)
    generator_spec.loader.exec_module(generator)
    try:
        registrations = generator.load_registry(root / 'build-tools/weapon-profiles.json')
        expected_registration = generator.render(registrations)
    except (OSError, ValueError, TypeError) as error:
        check('weapon_profile_registration_projection', False, str(error))
    for registration in registrations:
        source = root / 'build-tools' / registration['source']
        raw = source.read_bytes()
        files.append(dict(path=str(source), sha256=hashlib.sha256(raw).hexdigest(), bytes=len(raw)))
    check('weapon_profile_registration_projection',
          (root / 'work/native/action_core/WeaponProfileRegistration.h').read_bytes() == expected_registration,
          'Weapon registration differs from its reviewed list or exact source bytes. Run generate_weapon_profile_identity.py only after reviewing the intended metadata/source change; this preflight never writes it.')
    # The package carries the complete weapon overlay. Check its graph/profile
    # files against the registered inputs before packaging.
    read_raw('build-tools/export_weapon_profile_overlay.py')
    exporter_spec = importlib.util.spec_from_file_location(
        'preflight_weapon_profile_overlay', root / 'build-tools/export_weapon_profile_overlay.py')
    exporter = importlib.util.module_from_spec(exporter_spec)
    exporter_spec.loader.exec_module(exporter)
    overlay = exporter.check_output(root / 'ProfileTemplates/WeaponOverlay')
    check('optional_weapon_profile_overlay', overlay['ok'],
          '; '.join(overlay['mismatches']) if overlay['mismatches'] else
          'Optional weapon overlay differs from registered source resources.')
    files.extend({**item, 'path': str(root / item['path'])} for item in overlay['files'])
    prone494=read_raw('work/native/action_core/ProneSprint.h')
    hold_input=function_body(code_only(read_raw('work/native/runtime.cpp')), 'HoldInput').replace('\r\n', '\n')
    shared_prone_tail=('\n    if(swimControls&SwimVerticalPolicy::Controls){ProneSprint::gesture={};ProneSprint::attempt={};}\n'
                       '    else ProneSprint::input(input_ring,packet,actor,movementConflict);\n'
                       '    if(swimControls&SwimVerticalPolicy::Rise)VaultSuspendForSwim();\n'
                       '    else VaultInput(packet,actor,movementConflict,diagnosticReasons);\n'
                       '    if(diagnosticCall)InputFocusSample(InputFocusDiag::Exit')
    check('prone_sprint_native_consumer_494',hold_input.count('ProneSprint::input(')==1 and shared_prone_tail in hold_input
          and set(re.findall(r'RuntimeConfig\.(\w+)', prone494)) <= {'sprintMs'}
          and 'site=0x5af4b1' in read_raw('work/native/assemble.py')
          and 'ProneSprintConsume=@ProneSprintConsume@16' in read_raw('work/native/payload.def'),
          'Keep the scoped native posture consumer and one common HoldInput notification before exit.')
    role = 'N28_D63_MARKER_RECOVERY_DIAGNOSTICS'
    host_role = 'CONTRACTS_MOVEMENT_UI'
    lens = json.loads(read_raw('work/bf2-native/lens-mvp-component.json'))
    project = json.loads(read_raw('work/bf2-native/project.json'))
    check('settings_semantics_identity', project.get('SettingsSemanticsVersion') == registry494['settingsSemanticsVersion'],
          'Project and authoritative registry must agree on the internal settings semantic revision, independently of the native ABI.')
    host = ast.parse(read_raw('work/bf2-native/build_current.py'))
    product_version = project['ProgramVersion']
    windows_version_parts(product_version)
    check('host_output_identity', 'OutputFileName' not in project,
          'Host output filename is derived from BuildOutputSubdirectory.')
    prepare = next(n for n in host.body if isinstance(n, ast.FunctionDef) and n.name == 'prepare')
    guards = [n for n in ast.walk(prepare) if isinstance(n, ast.Assert) and "lens['role']" in ast.unparse(n.test)]
    exact = [n for guard in guards for n in ast.walk(guard.test) if isinstance(n, ast.Compare)
             and ast.unparse(n.left) == "lens['role']" and len(n.ops) == 1 and isinstance(n.ops[0], ast.Eq)
             and isinstance(n.comparators[0], ast.Constant) and n.comparators[0].value == role]
    candidates = [k.value.value for n in ast.walk(host) if isinstance(n, ast.Call) for k in n.keywords
                  if k.arg == 'Candidate' and isinstance(k.value, ast.Constant)]
    check('host_role_identity', lens.get('role') == role and project.get('Candidate') == host_role and len(guards) == len(exact) == 1 and candidates == [host_role],
          'D64R1 host Candidate and retained D63 Lens role must each match their exact prepare identities.')

    abi = registry494['runtimeAbi']
    settings_keys = registry494['counts']['persistedCanonicalKeys']
    check('extent_schema_identity', (project.get('NativeConfigVersion'), project.get('NativeConfigBytes'), project.get('NativeConfigWords'), project.get('SettingsKeys')) ==
          (abi['configVersion'], abi['configBytes'], abi['configWords'], settings_keys)
          and lens.get('maximumComponentExtent',{}).get('nativeOffset') == 548
          and lens.get('maximumComponentExtent',{}).get('defaultPercent') == 80,
          'Current project ABI and persisted settings count must match the registry; retained lens extent remains offset548/default80.')

    if len(str(root)) > 80:
        warnings.append('Long build root: a short dedicated path such as D:\\BF2OE_BUILD is recommended if a tool reports a path-length error.')
    ui = read('work/bf2-native/MainForm.cs')
    check('combobox_layout_overload', bool(re.search(
        r'void\s+AddMovementParameter\s*\(\s*TableLayoutPanel\s+\w+\s*,\s*Label\s+\w+\s*,\s*ComboBox\s+\w+\s*\)', ui)),
        'Missing ComboBox overload in work/bf2-native/MainForm.cs. Check the exact compiled file, not another extracted folder.')
    native = read('work/native/action_core/LensFovCouplingRuntime.h')
    camera = function_body(native, 'BF2OELensCameraMap')
    check('camera_request_scope', not re.search(r'\brequest\b', camera),
          'request queries belong to EffectControl, not BF2OELensCameraMap.')
    header = read('lens-mvp/source/display_mask_resolution.hpp')
    check('windows_small_macro', not re.search(r'\bsmall\b', header),
          'Identifier small conflicts with the Windows SDK macro; use reducedExtent.')
    for name in ('masked_zoom_shader.hlsl', 'gpu_mask_zoom_shader.hlsl',
                 'masked_zoom_transition_shader.hlsl', 'gpu_mask_zoom_transition_shader.hlsl',
                 'glass_bounds_shader.hlsl',
                 'live_bounds_first_shader.hlsl', 'live_bounds_merge_shader.hlsl',
                 'gpu_mask_zoom_live_shader.hlsl',
                 'ads_reticle_clip.hlsl', 'seed_runs_nearest_first_shader.hlsl', 'seed_runs_nearest_merge_shader.hlsl', 'seed_runs_run_first_shader.hlsl', 'seed_runs_run_merge_shader.hlsl', 'seed_runs_chain_first_shader.hlsl', 'seed_runs_chain_merge_shader.hlsl', 'seed_runs_bounds_first_shader.hlsl', 'seed_runs_bounds_merge_shader.hlsl', 'gpu_mask_zoom_seed_shader.hlsl',
                 'seed_recovery_rows_shader.hlsl', 'seed_recovery_bounds_shader.hlsl',
                 'gpu_mask_zoom_recovery_shader.hlsl', 'seed_recovery_domain.hlsli',
                 'initial_proof_display_shader.hlsl',
                 'initial_proof_validate_first_shader.hlsl',
                 'initial_proof_validate_merge_shader.hlsl',
                 'initial_proof_stats_first_shader.hlsl',
                 'initial_proof_stats_merge_shader.hlsl',
                 'initial_proof_pack_shader.hlsl',
                 'initial_scale_mask_shader.hlsl',
                 'initial_scale_display_shader.hlsl',
                 'initial_scale_summary_first_shader.hlsl',
                 'initial_scale_summary_merge_shader.hlsl',
                 'aperture_summary_shader.hlsl', 'aperture_runs_shader.hlsl', 'aperture_connected_shader.hlsl', 'aperture_components_shader.hlsl', 'aperture_origin_shader.hlsl', 'aperture_scan_shader.hlsl', 'aperture_validate_shader.hlsl', 'aperture_bounds_shader.hlsl',
                 'aperture_shape.hlsli', 'gpu_radial_transition.hlsli'):
        shader = read('lens-mvp/source/' + name)
        check('explicit_lod_' + name, not re.search(r'\btex2D\s*\(', shader) and (name.endswith('.hlsli') or bool(re.search(r'\btex2Dlod\s*\(', shader))),
              name + ': N28 branching shader requires explicit LOD0 sampling, then FXC regeneration.')
    read_raw('lens-mvp/source/underwater_shader.hlsl')
    extent = read_raw('lens-mvp/source/component_extent_policy.hpp')
    check('shared_extent_dependency', '#include "region_selection.hpp"' in extent and bool(re.search(r'namespace\s+bf2oe_component_extent\s*\{', code_only(extent))),
          'D58 shared CPU/GPU extent policy header is missing or incorrect.')
    boundary = read('lens-mvp/source/boundary_policy.hpp')
    check('marked_boundary_policy_dependency', bool(re.search(r'enum\s+class\s+BoundaryPolicy\s*\{\s*AutomaticClosedRim\s*,\s*MarkedVisibleComponent\s*\}', boundary)),
          'D60 explicit marker boundary policy header is missing or incomplete.')
    from feature_relations import check as check_relations
    relations = check_relations(root)
    checks.append('feature_relations_source')
    return dict(relations=relations, status='SOURCE_PREFLIGHT_PASSED', checks=checks, files=files, warnings=warnings,
                scope='Known N28 regressions only; not a replacement for Windows compilation or runtime tests.')


def check_cmd_contract(command):
    expected = 'cmd.exe /d /u /c call "%BF2OE_VCVARS%" x86 && set'
    if command != expected:
        raise RuntimeError('R6 source preflight [cmd_quoting]: capture the toolchain environment in one cmd process without a temporary script.')
