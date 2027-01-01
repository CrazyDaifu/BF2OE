"""Windows build: required correctness gates; --full-validation adds developer fixtures.
No installation, deployment, game launch or Host Main execution."""
from pathlib import Path
import base64
import contextlib
import datetime
import gzip
import hashlib
import importlib.util
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import traceback
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent.parent
WORK = ROOT / 'work'
SRC = WORK / 'bf2-native'
ART = WORK / 'artifacts/bf2-native-v440'
LOGDIR = ROOT / 'build-logs'
requested_dist = os.environ.get('BF2OE_DIST_SUBDIR')
BUILD_LOG = LOGDIR / 'build.log'
STARTUP_LOG = LOGDIR / 'startup.log'

# Developer regression fixtures are opt-in, not silently successful when omitted.
# The source/content/ABI/transaction checks below remain required in both profiles.
EXTENDED_SOURCE_TESTS = (
    'build-tools/test_feature_relations.py',
    'tests-495/test_transition_retirement.py',
    'tests-495/test_startup_dependency.py',
    'tests-495/test_hud_shader_resources.py',
    'tests-495/test_lod_shared_dependency.py',
)
EXTENDED_CHECKS = EXTENDED_SOURCE_TESTS + (
    'sprint-header-regression', 'weapon-action-dialog-regression',
    'file-publish-times-regression', 'audio-resource-transactions',
)


def record_startup_failure():
    """Keep the latest failure bounded, including failures before supervisor()."""
    try:
        LOGDIR.mkdir(parents=True, exist_ok=True)
        raw = traceback.format_exc().encode('utf-8', errors='backslashreplace')
        prefix = b'BF2OE build failed; latest traceback (at most 32 KiB):\n'
        STARTUP_LOG.write_bytes(prefix + raw[-(32 * 1024 - len(prefix)):])
    except OSError as error:
        # A read-only/unwritable extraction must still show the original error.
        print('Could not write startup.log: ' + str(error), file=sys.stderr)


try:
    from release_metadata import RAW_SHADERS, player_notes, round_name
    from source_preflight import check_sources, check_cmd_contract, read_build_target, windows_version_parts
    project_path = SRC / 'project.json'
    DIST_NAME, BUILD_LABEL = read_build_target(project_path, requested_dist)
    project_identity = json.loads(project_path.read_text(encoding='utf-8-sig'))
    BUILD_ROUND = round_name(project_identity)
    PROGRAM_VERSION = project_identity['ProgramVersion']
    PACKAGE_NAME = DIST_NAME
    PRODUCT_FILENAME = PACKAGE_NAME + '.exe'
    DIST = ROOT / 'dist' / DIST_NAME
except Exception:
    if __name__ == '__main__':
        record_startup_failure()
    raise


def sha(data):
    return hashlib.sha256(data).hexdigest()


def read_json(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))


def write_json(path, value):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(value, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def run(args, cwd=None):
    print('RUN:', subprocess.list2cmdline([str(x) for x in args]), flush=True)
    subprocess.run([str(x) for x in args], cwd=str(cwd or ROOT), check=True)


def validation_step(report, name, action, extended=False):
    """Record omission or execution honestly; every executed failure still propagates."""
    row = report['checks'].setdefault(name, dict(tier='extended' if extended else 'core'))
    if extended and report['profile'] != 'full':
        row.update(status='NOT_RUN', reason='Opt in with BUILD.cmd --full-validation')
        print('WARNING: NOT_RUN:', name, '-', row['reason'], flush=True)
        write_json(LOGDIR / 'validation.json', report)
        return
    row.update(status='RUNNING')
    row.pop('reason', None)
    write_json(LOGDIR / 'validation.json', report)
    try:
        value = action()
    except BaseException:
        row['status'] = 'FAILED'
        report['status'] = 'FAILED'
        write_json(LOGDIR / 'validation.json', report)
        raise
    row['status'] = 'PASS'
    write_json(LOGDIR / 'validation.json', report)
    return value


def validation_report(profile, status='RUNNING', checks=None):
    return dict(buildRound=BUILD_LABEL, baseRound=BUILD_ROUND, outputSubdirectory=DIST_NAME, output=str(DIST),
                profile=profile, status=status, checks=checks or {})


def report_build_result(result, report, report_name):
    passed = [name for name, row in report['checks'].items() if row['status'] == 'PASS']
    skipped = [name for name, row in report['checks'].items() if row['status'] == 'NOT_RUN']
    # Provenance depends on the producing step, independently of validation
    # fixtures that may compile their own probes against existing components.
    from release_metadata import COMPONENT_BUILD_STEPS
    components = {}
    for component, (digest, steps) in COMPONENT_BUILD_STEPS.items():
        if digest in result:
            producer = next((step for step in steps if step in passed), None)
            components[component] = dict(source='built' if producer else 'reused',
                                         producer=producer, sha256=result[digest])
    report['componentSources'] = components
    report['artifacts'] = {name: dict(path=result[name], sha256=result[name+'Sha256'])
                           for name in ('host','zip') if name in result}
    result.update(buildRound=report['buildRound'], baseRound=report.get('baseRound'),
                  outputSubdirectory=report['outputSubdirectory'],
                  validationProfile=report['profile'], validationReport=str(LOGDIR / report_name),
                  passedChecks=passed, skippedChecks=skipped, componentSources=components,
                  verification=f'{len(passed)} checks passed; {len(skipped)} skipped. '
                               'See the validation report for executed checks and component sources. '
                               'The build did not start the game or verify gameplay.')


def build_arguments(args):
    """BUILD.cmd forwards %* unchanged; supervisor forwards the same explicit opt-in."""
    modes = {(): ('build', False), ('--full-validation',): ('build', True),
             ('--worker',): ('worker', False), ('--worker', '--full-validation'): ('worker', True)}
    if tuple(args) not in modes:
        raise RuntimeError('Unknown arguments. Use BUILD.cmd [--full-validation].')
    return modes[tuple(args)]


def worker_command(full_validation):
    return [sys.executable, '-u', '-B', str(Path(__file__).resolve()), '--worker'] + (['--full-validation'] if full_validation else [])


def vcvars_capture_command():
    # Keep vcvarsall, its cwd change, and SET in one cmd process. Captured bytes
    # stay in memory; no environment dump or temporary batch is written to disk.
    return 'cmd.exe /d /u /c call "%BF2OE_VCVARS%" x86 && set'


def capture_vc_environment(vcvars):
    env = dict(os.environ, BF2OE_VCVARS=str(vcvars))
    command = vcvars_capture_command()
    check_cmd_contract(command)
    completed = subprocess.run(command, cwd=ROOT, env=env, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, check=False)
    print('VCVARS_TOOLCHAIN=' + str(vcvars) + '; exit=' + str(completed.returncode), flush=True)
    if completed.returncode:
        raise subprocess.CalledProcessError(completed.returncode, command)
    text = completed.stdout.decode('utf-16-le', errors='replace').lstrip('\ufeff')
    result = {}
    for line in text.splitlines():
        if '=' not in line or line.startswith('='):
            continue
        key, value = line.split('=', 1)
        # cmd's SET cannot round-trip empty Git config values. Preserve the caller's Git environment.
        if key and not key.upper().startswith(('BF2OE_VCVARS', 'GIT_')):
            result[key] = value
    # Reject an empty/partial capture rather than inheriting unrelated compilers.
    if not any(key.upper() == 'PATH' for key in result) or not any(key.upper() == 'INCLUDE' for key in result):
        raise RuntimeError('vcvars environment is missing PATH or INCLUDE; no environment values were retained.')
    return result


def find_tools():
    if os.name != 'nt':
        raise RuntimeError('This build requires Windows. No Windows binary will be run here.')
    # Use an installed VS toolchain, never download or change machine configuration.
    vswhere = Path(os.environ.get('ProgramFiles(x86)', 'C:/Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
    if not vswhere.is_file():
        raise RuntimeError('Visual Studio Installer vswhere.exe not found. An installed Visual Studio 2017+ C++ x86 toolchain is required.')
    found = subprocess.check_output([str(vswhere), '-latest', '-products', '*', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-utf8', '-property', 'installationPath'], text=True, encoding='utf-8').strip()
    if not found:
        raise RuntimeError('No installed Visual Studio C++ x86/x64 tools were found. Nothing was installed automatically.')
    vcvars = Path(found) / 'VC/Auxiliary/Build/vcvarsall.bat'
    if not vcvars.is_file():
        raise RuntimeError('Missing vcvarsall.bat: ' + str(vcvars))
    # cmd.exe has different quoting rules from the C runtime. Do not pass a
    # quoted CALL expression through Python's list2cmdline conversion.
    environment = capture_vc_environment(vcvars)
    for key, value in environment.items():
        os.environ[key] = value
    selected = {}
    for name in ['cl.exe', 'link.exe', 'ml.exe']:
        value = shutil.which(name)
        if not value:
            raise RuntimeError('Installed C++ toolchain is missing ' + name)
        selected[name] = value
    sdk = Path(os.environ.get('WindowsSdkDir', 'C:/Program Files (x86)/Windows Kits/10'))
    fxc_candidates = []
    version = os.environ.get('WindowsSDKVersion', '').strip('\\/')
    if version:
        fxc_candidates.append(sdk / 'bin' / version / 'x86/fxc.exe')
    if (sdk / 'bin').is_dir():
        fxc_candidates += sorted((sdk / 'bin').glob('*/x86/fxc.exe'), reverse=True)
    fxc_candidates.append(sdk / 'bin/x86/fxc.exe')
    selected['fxc.exe'] = str(next((p for p in fxc_candidates if p.is_file()), ''))
    if not selected['fxc.exe']:
        raise RuntimeError('Windows SDK FXC was not found. Pixel shader ps_3_0 compiler is required; no download was attempted.')
    csc = Path(os.environ.get('WINDIR', 'C:/Windows')) / 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
    if not csc.is_file():
        raise RuntimeError('.NET Framework csc.exe was not found: ' + str(csc))
    selected['csc.exe'] = str(csc)
    for key, value in selected.items():
        os.environ['BF2OE_' + key.split('.')[0].upper()] = value
    tools_report = LOGDIR / 'tools.json'
    if tools_report.exists():
        # Preserve an existing diagnostic and never use it as the active tool map.
        print('TOOLCHAIN_DIAGNOSTIC=existing tools.json preserved; current paths are in memory only', flush=True)
    else:
        try:
            write_json(tools_report, selected)
        except OSError as exc:
            # Tool paths are already resolved in this process; a diagnostic write
            # failure must not block the authorized build or reveal environment data.
            print('TOOLCHAIN_DIAGNOSTIC_WRITE=unavailable; path=' + str(tools_report) +
                  '; errno=' + str(exc.errno) + '; winerror=' + str(getattr(exc, 'winerror', None)), flush=True)
    return selected


def check_dependencies():
    missing = [name for name in ['pefile', 'capstone', 'unicorn'] if importlib.util.find_spec(name) is None]
    if missing:
        raise RuntimeError('Missing Python packages: ' + ', '.join(missing) + '\nInstall requirements with:\n"' + sys.executable + '" -m pip install -r requirements-build.txt')


def tool(name):
    return os.environ['BF2OE_' + name.upper()]


def ai_bridge_binding_producer():
    path=WORK/'ai-parent-integration/produce_binding.py'
    spec=importlib.util.spec_from_file_location('_ai_bridge_binding_producer',path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module


def generate_native_ai_bridge_identity():
    """Generate native identity macros from the verified ABI-v2 asset pair."""
    asset = SRC / "Assets/BF2OE.AIDLL.Async004E.dll"
    abi_path = SRC / "Assets/BF2OE.AIDLL.Async004E.ABI.json"
    base = SRC / "Assets/BF2OE.AIDLL.V022.dll"
    if not asset.is_file() or not abi_path.is_file() or not base.is_file():
        raise FileNotFoundError("Native AI bridge identity inputs are incomplete.")

    body = asset.read_bytes()
    abi = read_json(abi_path)
    ai_bridge_binding_producer().validate_bridge(body,abi,base.read_bytes())
    digest = sha(body).lower()
    base_digest = sha(base.read_bytes()).lower()
    exports = {
        row.get("name"): row.get("rva")
        for row in abi.get("original_exports", [])
        if isinstance(row, dict)
    }
    init_rva = exports.get("initDll")
    deinit_rva = exports.get("deinitDll")
    required_ints = ("file_size", "image_size", "control_rva", "data_rva", "bridge_data_size")
    if (abi.get("schema") != "BF2_AIDLL_STATIC_BRIDGE_V2"
            or abi.get("abi_version") != 2
            or abi.get("base_sha256", "").lower() != base_digest
            or abi.get("image_sha256", "").lower() != digest
            or abi.get("file_size") != len(body)
            or any(not isinstance(abi.get(name), int) or isinstance(abi.get(name), bool) for name in required_ints)
            or not isinstance(init_rva, int) or not isinstance(deinit_rva, int)
            or init_rva <= 0 or deinit_rva <= 0
            or abi["bridge_data_size"] <= 0):
        raise ValueError("Native preflight bridge identity disagrees with the verified ABI-v2 asset.")

    if body[:2] != b"MZ":
        raise ValueError("Native preflight bridge is not a PE image.")
    pe = struct.unpack_from("<I", body, 60)[0]
    if (pe < 64 or pe + 80 > len(body) or body[pe:pe + 4] != b"PE\0\0"
            or struct.unpack_from("<H", body, pe + 4)[0] != 0x14C
            or struct.unpack_from("<H", body, pe + 24)[0] != 0x10B):
        raise ValueError("Native preflight bridge is not x86 PE32.")
    image_size = struct.unpack_from("<I", body, pe + 24 + 56)[0]
    if image_size != abi["image_size"]:
        raise ValueError("Native preflight bridge PE image size disagrees with ABI-v2 metadata.")
    for offset, size, label in (
            (init_rva, 1, "init export"), (deinit_rva, 1, "deinit export"),
            (abi["control_rva"], abi["bridge_data_size"], "control block"),
            (abi["data_rva"], abi["bridge_data_size"], "data block")):
        if offset <= 0 or offset + size > image_size:
            raise ValueError("Native preflight bridge " + label + " exceeds the PE image.")

    descriptor = read_json(SRC/'ai-enhancement-component.json')
    ordinary = (ROOT/descriptor['componentSource']).read_bytes()
    if sha(ordinary) != descriptor['componentSha256'] or len(ordinary) != descriptor['componentBytes']:
        raise ValueError('Ordinary AI component differs from its build descriptor')
    ordinary_macro = ",".join("0x%02xu" % value for value in bytes.fromhex(sha(ordinary)))
    sha_macro = ",".join("0x%02xu" % value for value in bytes.fromhex(digest))
    header = (
        "#pragma once\n"
        "#define BF2OE_AI_ORDINARY_FILE_BYTES %du\n" % len(ordinary)
        + "#define BF2OE_AI_ORDINARY_SHA256_BYTES " + ordinary_macro + "\n"
        + "#define BF2OE_AI_BRIDGE_FILE_BYTES %du\n" % len(body)
        + "#define BF2OE_AI_BRIDGE_SHA256_BYTES " + sha_macro + "\n"
        + "#define BF2OE_AI_BRIDGE_IMAGE_BYTES %du\n" % image_size
        + "#define BF2OE_AI_BRIDGE_INIT_RVA 0x%Xu\n" % init_rva
        + "#define BF2OE_AI_BRIDGE_DEINIT_RVA 0x%Xu\n" % deinit_rva
        + "#define BF2OE_AI_BRIDGE_CONTROL_RVA 0x%Xu\n" % abi["control_rva"]
        + "#define BF2OE_AI_BRIDGE_DATA_RVA 0x%Xu\n" % abi["data_rva"]
    )
    ART.mkdir(parents=True, exist_ok=True)
    (ART / "ai_bridge_identity.generated.hpp").write_text(header, encoding="ascii")
    return dict(file_bytes=len(body), sha256=digest, image_bytes=image_size,
                init_rva=init_rva, deinit_rva=deinit_rva,
                control_rva=abi["control_rva"], data_rva=abi["data_rva"])


def verify_native_ai_bridge_identity_fixture():
    """Compile and execute the same size/digest predicate used by native preflight."""
    identity = generate_native_ai_bridge_identity()
    route = (WORK / "native/missing_texture_startup/ai_route.hpp").read_text(encoding="utf-8-sig")
    if "async004eIdentity" in route or "004e741d33c452be91eb0a2320c218b1" in route.lower():
        raise RuntimeError("Active native route still contains the retired bridge identity.")
    fixture = WORK / "native/missing_texture_startup/tests/ai_bridge_identity_fixture.cpp"
    if not fixture.is_file():
        raise FileNotFoundError("Native AI bridge identity fixture is missing.")
    executable = LOGDIR / "verify_native_ai_bridge_identity.exe"
    LOGDIR.mkdir(parents=True, exist_ok=True)
    run([tool("cl"), "/nologo", "/O2", "/MT", "/EHsc", "/std:c++14",
         "/I" + str(WORK / "native/missing_texture_startup"),
         "/I" + str(ART), str(fixture), "/Fe:" + str(executable),
         "/link", "/MACHINE:X86"], ROOT)
    result = subprocess.run([str(executable)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    print(result.stdout, end="", flush=True)
    result.check_returncode()
    write_json(LOGDIR / "native-ai-bridge-identity-fixture.json",
               dict(status="PASS", identity=identity,
                    cases=["current size+SHA accepted", "old SHA rejected",
                           "wrong size rejected", "mixed identity rejected"]))
    return identity



def verify_native_ai_fallback_policy_fixture():
    """Exercise fallback, map reuse, no-MapReady and watcher routing contracts."""
    source = WORK / "native/missing_texture_startup/tests/ai_fallback_policy_fixture.cpp"
    if not source.is_file():
        raise FileNotFoundError("Native AI fallback policy fixture is missing.")
    executable = LOGDIR / "verify_native_ai_fallback_policy.exe"
    LOGDIR.mkdir(parents=True, exist_ok=True)
    run([tool("cl"), "/nologo", "/O2", "/MT", "/EHsc", "/std:c++14",
         "/I" + str(WORK / "native/missing_texture_startup"),
         "/I" + str(WORK / "native/missing_texture_startup/ai-product/core"),
         "/I" + str(ART), str(source), "/Fe:" + str(executable),
         "/Fo:" + str(LOGDIR / "verify_native_ai_fallback_policy.obj"),
         "/link", "/MACHINE:X86"], ROOT)
    result = subprocess.run([str(executable)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, encoding="utf-8", errors="replace")
    print(result.stdout, end="", flush=True)
    result.check_returncode()
    startup_source = (WORK / "native/missing_texture_startup/missing_texture_startup.cpp").read_text(encoding="utf-8-sig")
    initialize_start = startup_source.index("static bool initialize(HMODULE mainModule)")
    initialize_end = startup_source.index("static bool startAiControllerBeforeBridgeLoad", initialize_start)
    if "start_controller(" in startup_source[initialize_start:initialize_end]:
        raise RuntimeError("AI watcher still starts from the persisted async setting during native startup")
    if "useAsyncBridge?startAiControllerBeforeBridgeLoad:nullptr" not in startup_source:
        raise RuntimeError("AI watcher callback is not restricted to the selected async bridge route")
    route_source = (WORK / "native/missing_texture_startup/ai_route.hpp").read_text(encoding="utf-8-sig")
    select_start = route_source.index("static Result select_and_load(")
    pre_load = route_source.index("if(beforeModuleLoad&&!beforeModuleLoad(beforeModuleLoadContext))", select_start)
    loader_call = route_source.index("HMODULE module=ex?p.loadExW(selected,reserved,flags):p.loadW(selected);", select_start)
    if pre_load >= loader_call:
        raise RuntimeError("AI watcher startup callback must run only after file identity preflight and before LoadLibrary")
    write_json(LOGDIR / "native-ai-fallback-policy.json",
               dict(status="PASS", cases=[
                   "missing/hash-mismatch before LoadLibrary permits V022 attempt",
                   "non-async request, post-load failure and prior async load suppress fallback",
                   "accepted module, bound session, lease, owned reference, active execution, STOP and unknown snapshot suppress fallback",
                   "fallback attempts are process-latched once in dispatch",
                   "verified async route starts watcher immediately before LoadLibrary; failed preflight V022 fallback does not",
                   "two V022 load/unload cycles after fallback remain native-only; no watcher or MapReady event"
               ]))
    return True

def verify_native_ai_bridge_payload():
    """Prove both assembled native images carry only the current active bridge SHA."""
    current = bytes.fromhex(generate_native_ai_bridge_identity()["sha256"])
    retired = bytes.fromhex("004e741d33c452be91eb0a2320c218b168013e0bbe07582012ad6a54fb48d291")
    results = {}
    for name in ("payload.exe", "runtime-template.exe"):
        path = ART / name
        if not path.is_file():
            raise FileNotFoundError("Assembled native image is missing: " + str(path))
        body = path.read_bytes()
        new_count = body.count(current)
        old_count = body.count(retired)
        if not new_count or old_count:
            raise RuntimeError("%s bridge SHA embedding mismatch: current=%d retired=%d" % (name, new_count, old_count))
        results[name] = dict(bytes=len(body), sha256=sha(body), current_sha_occurrences=new_count,
                             retired_sha_occurrences=old_count)
    write_json(LOGDIR / "native-ai-bridge-payload.json", dict(status="PASS", images=results))
    return results


def stage(name):
    """Run one reviewed native stage with the already-discovered VS toolchain."""
    if os.name != "nt":
        raise RuntimeError("Windows is required.")
    cl, link = tool("cl"), tool("link")
    ART.mkdir(parents=True, exist_ok=True)
    common = ["/nologo", "/c", "/O2", "/MT", "/GS-", "/GR-", "/Zl", "/W4"]
    if name == "native":
        generate_native_ai_bridge_identity()
        sources = [
            ("runtime.cpp", "runtime.obj"),
            ("missing_texture/missing_texture_runtime.cpp", "missing_texture.obj"),
            ("missing_texture_startup/missing_texture_startup.cpp", "missing_texture_startup.obj"),
        ]
        sources = [(source, obj) for source, obj in sources
                   if not source.replace(chr(92), "/").endswith("/native_hooks_x86.cpp")]
        sources += [("missing_texture_startup/ai-product/" + source, obj) for source, obj in (
            ("native/ai_product_runtime.cpp", "ai_product_runtime.obj"),
            ("native-receipts/ai_native_receipts.cpp", "ai_native_receipts.obj"),
            ("hook-install/native_hooks_x86.cpp", "ai_native_hooks.obj"),
            ("hook-install/ai_native_hook_install.cpp", "ai_native_install.obj"),
        )]
        for source, obj in sources:
            run([cl] + common + ["/std:c++14",
                 "/I" + str(WORK / "native/missing_texture_startup/ai-product/core"),
                 "/I" + str(ART), "/utf-8", "/Fo" + str(ART / obj),
                 str(WORK / "native" / source)], WORK)
        # Link only the freestanding x86 stack-probe object. Pulling all of
        # libcmt also extracts cpu_disp.obj, which imports a Win32 API and
        # violates this payload's /NODEFAULTLIB/no-import contract.
        chkstk = Path(cl).parents[3] / "lib/x86/chkstk.obj"
        if not chkstk.is_file():
            raise FileNotFoundError("VS x86 chkstk.obj missing: " + str(chkstk))
        run([link, "/nologo", "/MACHINE:X86", "/NODEFAULTLIB",
             "/SUBSYSTEM:WINDOWS,6.01", "/ENTRY:PayloadEntry", "/NOIMPLIB",
             "/BASE:0xB00000", "/DYNAMICBASE:NO", "/FIXED:NO", "/INCREMENTAL:NO",
             "/OPT:REF", "/OPT:ICF", "/DEF:" + str(WORK / "native/payload.def"),
             "/OUT:" + str(ART / "payload.exe"), "/MAP:" + str(ART / "payload.map")]
            + [str(ART / obj) for _, obj in sources] + [str(chkstk)], WORK)
        run([sys.executable, "-B", WORK / "native/assemble.py"], WORK)
        verify_native_ai_bridge_payload()
        run([sys.executable, "-B", WORK / "native/verify_runtime_abi.py"], WORK)
    elif name == "drop":
        folder = WORK / "drop"
        run([cl] + common + ["/WX", "/DINTEGRATED_DROP",
             "/Fo" + str(folder / "payload.obj"), folder / "payload.cpp"], WORK)
        run([link, "/nologo", "/MACHINE:X86", "/NODEFAULTLIB",
             "/SUBSYSTEM:WINDOWS,6.01", "/ENTRY:HookHealthCommit", "/BASE:0xD00000",
             "/DYNAMICBASE:NO", "/FIXED:NO", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF",
             "/DEF:" + str(folder / "payload.def"), "/OUT:" + str(folder / "payload.exe"),
             "/MAP:" + str(folder / "payload.map"), folder / "payload.obj"], WORK)
    elif name == "crawl":
        folder = WORK / "crawl"
        run([cl] + common + ["/WX", "/Fo" + str(folder / "crawl.obj"),
             folder / "directional.cpp"], WORK)
        run([link, "/nologo", "/MACHINE:X86", "/NODEFAULTLIB",
             "/SUBSYSTEM:WINDOWS,6.01", "/ENTRY:CrawlLoader", "/BASE:0xD00000",
             "/DYNAMICBASE:NO", "/FIXED:NO", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF",
             "/OUT:" + str(folder / "crawl_payload.exe"),
             "/MAP:" + str(folder / "crawl_payload.map"), folder / "crawl.obj"], WORK)
    elif name == "affinity":
        folder = WORK / "affinity"
        output = folder / "payload"
        output.mkdir(parents=True, exist_ok=True)
        run([cl] + common + ["/WX", "/Fo" + str(output / "AffinityPayload.obj"),
             folder / "AffinityPayload.cpp"], WORK)
        run([link, "/nologo", "/MACHINE:X86", "/NODEFAULTLIB",
             "/SUBSYSTEM:WINDOWS,6.01", "/ENTRY:PayloadEntry", "/BASE:0xD00000",
             "/DYNAMICBASE:NO", "/FIXED:NO", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:ICF",
             "/DEF:" + str(folder / "Payload.def"), "/NOIMPLIB",
             "/OUT:" + str(output / "AffinityPayload.exe"),
             "/MAP:" + str(output / "AffinityPayload.map"), output / "AffinityPayload.obj"], WORK)
    else:
        raise RuntimeError("Unknown build stage: " + name)

def require_baseline_identity(body, definition):
    if len(body) != definition['BaselineLength'] or sha(body) != definition['BaselineSHA256']:
        raise RuntimeError('BF2 baseline does not match the current catalog identity.')


def read_bundled_baseline(definition):
    raw = bytearray(gzip.decompress((WORK / 'inputs/stock-bf2-150.gz').read_bytes()))
    if len(raw) != definition['BaselineLength']:
        raise RuntimeError('Bundled BF2 baseline size mismatch.')
    pe_at = struct.unpack_from('<I', raw, 0x3c)[0]
    checksum_at = pe_at + 24 + 64
    if checksum_at != definition['ChecksumOffset']:
        raise RuntimeError('Baseline checksum location mismatch.')
    struct.pack_into('<I', raw, checksum_at, definition['BaselineChecksum'])
    require_baseline_identity(raw, definition)
    return raw


def recover_baseline():
    definition = read_json(SRC / 'current-catalog-definition.json')
    existing = ART / 'baseline.exe'
    if existing.is_file():
        require_baseline_identity(existing.read_bytes(), definition)
        print('Exact provided baseline verified:', definition['BaselineSHA256'], flush=True)
        return
    raw = read_bundled_baseline(definition)
    ART.mkdir(parents=True, exist_ok=True)
    (ART / 'baseline.exe').write_bytes(raw)
    print('Exact baseline reconstructed:', sha(raw), flush=True)


def compile_lens_shaders(folder):
    shaders = [
        ('masked_zoom_shader.hlsl', 'masked_zoom_shader.hpp', 'MaskedZoomPS'),
        ('gpu_mask_zoom_shader.hlsl', 'gpu_mask_zoom_shader.hpp', 'GPUMaskZoomPS'),
        ('masked_zoom_transition_shader.hlsl', 'masked_zoom_transition_shader.hpp', 'MaskedZoomTransitionPS'),
        ('gpu_mask_zoom_transition_shader.hlsl', 'gpu_mask_zoom_transition_shader.hpp', 'GPUMaskZoomTransitionPS'),
        ('glass_bounds_shader.hlsl', 'glass_bounds_shader.hpp', 'GlassBoundsPS'),
        ('live_bounds_first_shader.hlsl', 'live_bounds_first_shader.hpp', 'LiveBoundsFirstPS'),
        ('live_bounds_merge_shader.hlsl', 'live_bounds_merge_shader.hpp', 'LiveBoundsMergePS'),
        ('gpu_mask_zoom_live_shader.hlsl', 'gpu_mask_zoom_live_shader.hpp', 'GPUMaskZoomLivePS'),
        ('seed_runs_nearest_first_shader.hlsl', 'seed_runs_nearest_first_shader.hpp', 'SeedRunsNearestFirstPS'),
        ('seed_runs_nearest_merge_shader.hlsl', 'seed_runs_nearest_merge_shader.hpp', 'SeedRunsNearestMergePS'),
        ('seed_runs_run_first_shader.hlsl', 'seed_runs_run_first_shader.hpp', 'SeedRunsRunFirstPS'),
        ('seed_runs_run_merge_shader.hlsl', 'seed_runs_run_merge_shader.hpp', 'SeedRunsRunMergePS'),
        ('ads_reticle_clip.hlsl', 'ads_reticle_clip_shader.hpp', 'AdsReticleClipPS'),
        ('seed_runs_chain_first_shader.hlsl', 'seed_runs_chain_first_shader.hpp', 'SeedRunsChainFirstPS'),
        ('seed_runs_chain_merge_shader.hlsl', 'seed_runs_chain_merge_shader.hpp', 'SeedRunsChainMergePS'),
        ('seed_runs_bounds_first_shader.hlsl', 'seed_runs_bounds_first_shader.hpp', 'SeedRunsBoundsFirstPS'),
        ('seed_runs_bounds_merge_shader.hlsl', 'seed_runs_bounds_merge_shader.hpp', 'SeedRunsBoundsMergePS'),
        ('gpu_mask_zoom_seed_shader.hlsl', 'gpu_mask_zoom_seed_shader.hpp', 'GPUMaskZoomSeedPS'),
        ('seed_recovery_rows_shader.hlsl', 'seed_recovery_rows_shader.hpp', 'SeedRecoveryRowsPS'),
        ('seed_recovery_bounds_shader.hlsl', 'seed_recovery_bounds_shader.hpp', 'SeedRecoveryBoundsPS'),
        ('gpu_mask_zoom_recovery_shader.hlsl', 'gpu_mask_zoom_recovery_shader.hpp', 'GPUMaskZoomRecoveryPS'),
        ('initial_proof_display_shader.hlsl', 'initial_proof_display_shader.hpp', 'InitialProofDisplayPS'),
        ('initial_proof_validate_first_shader.hlsl', 'initial_proof_validate_first_shader.hpp', 'InitialProofValidateFirstPS'),
        ('initial_proof_validate_merge_shader.hlsl', 'initial_proof_validate_merge_shader.hpp', 'InitialProofValidateMergePS'),
        ('initial_proof_stats_first_shader.hlsl', 'initial_proof_stats_first_shader.hpp', 'InitialProofStatsFirstPS'),
        ('initial_proof_stats_merge_shader.hlsl', 'initial_proof_stats_merge_shader.hpp', 'InitialProofStatsMergePS'),
        ('initial_proof_pack_shader.hlsl', 'initial_proof_pack_shader.hpp', 'InitialProofPackPS'),
        ('initial_scale_mask_shader.hlsl', 'initial_scale_mask_shader.hpp', 'InitialScaleMaskPS'),
        ('initial_scale_display_shader.hlsl', 'initial_scale_display_shader.hpp', 'InitialScaleDisplayPS'),
        ('initial_scale_summary_first_shader.hlsl', 'initial_scale_summary_first_shader.hpp', 'InitialScaleSummaryFirstPS'),
        ('initial_scale_summary_merge_shader.hlsl', 'initial_scale_summary_merge_shader.hpp', 'InitialScaleSummaryMergePS'),
        ('aperture_summary_shader.hlsl', 'aperture_summary_shader.hpp', 'AperturesummaryPS'),
        ('aperture_runs_shader.hlsl', 'aperture_runs_shader.hpp', 'AperturerunsPS'),
        ('aperture_connected_shader.hlsl', 'aperture_connected_shader.hpp', 'ApertureconnectedPS'),
        ('aperture_components_shader.hlsl', 'aperture_components_shader.hpp', 'AperturecomponentsPS'),
        ('aperture_open_shader.hlsl', 'aperture_open_shader.hpp', 'ApertureopenPS'),
        ('aperture_origin_shader.hlsl', 'aperture_origin_shader.hpp', 'ApertureoriginPS'),
        ('aperture_scan_shader.hlsl', 'aperture_scan_shader.hpp', 'AperturescanPS'),
        ('aperture_validate_shader.hlsl', 'aperture_validate_shader.hpp', 'AperturevalidatePS'),
        ('aperture_bounds_shader.hlsl', 'aperture_bounds_shader.hpp', 'ApertureboundsPS'),
        ('underwater_shader.hlsl', 'underwater_shader.hpp', 'kUnderwaterPixelShader'),
    ]
    # A zero zoom-region adjustment never executes inverse mask mapping.
    shaders += [(name, header.replace('.hpp','_raw.hpp'), symbol+'Raw')
                for name,header,symbol in shaders if symbol in RAW_SHADERS]
    dependencies = []
    for name in ('gpu_radial_transition.hlsli', 'lens_thermal_grade.hlsli', 'seed_runs_return_to_aim.hlsli',
                 'seed_recovery_domain.hlsli', 'aperture_shape.hlsli'):
        include_body = (folder / name).read_bytes()
        if not include_body:
            raise RuntimeError('Empty lens shader include: ' + name)
        dependencies.append(dict(source=name, sha256=sha(include_body), bytes=len(include_body)))
    records = []
    # Fresh per-run outputs: an existing checked-in header cannot satisfy this gate.
    with tempfile.TemporaryDirectory(prefix='.fxc-current-', dir=str(folder)) as temporary:
        generated = []
        for source, header, symbol in shaders:
            target = Path(temporary) / header
            defines = ['/D', 'BF2OE_UNSCALED=1'] if header.endswith('_raw.hpp') else []
            run([tool('fxc'), '/nologo', '/T', 'ps_3_0', '/E', 'main', '/O3', *defines, '/Fh', str(target), '/Vn', symbol, source], folder)
            if not target.is_file():
                raise RuntimeError('FXC did not generate a fresh header: ' + header)
            body = target.read_bytes()
            if not body or not re.search(rb'\b' + symbol.encode('ascii') + rb'\s*\[\s*\]', body):
                raise RuntimeError('FXC generated an empty/incorrect shader header: ' + header)
            slots = None
            if source.startswith(('masked_zoom_', 'gpu_mask_zoom_', 'seed_recovery_', 'aperture_')) or source in ('ads_reticle_clip.hlsl', 'underwater_shader.hlsl'):
                slots = re.search(rb'\b(\d+) instruction slots used\b', body)
                if not slots or int(slots.group(1)) > 512:
                    raise RuntimeError('Lens shader exceeds or cannot verify the ps_3_0 512-slot budget: ' + source)
            if source == 'underwater_shader.hlsl':
                array = re.search(rb'kUnderwaterPixelShader\s*\[\s*\]\s*=\s*\{([\d\s,]+)\}', body)
                if not array:
                    raise RuntimeError('Missing underwater pixel shader bytecode.')
                tokens = bytes(map(int, re.findall(rb'\d+', array.group(1))))
                if len(tokens) % 4 or not tokens.startswith(b'\x00\x03\xff\xff') or not tokens.endswith(b'\xff\xff\x00\x00'):
                    raise RuntimeError('Invalid underwater ps_3_0 tokens.')
                rows = ['    ' + ', '.join(f'0x{value:02x}' for value in tokens[start:start + 16]) + ','
                        for start in range(0, len(tokens), 16)]
                body = '\n'.join([
                    '#pragma once', '',
                    '// Compiled from underwater_shader.hlsl with FXC ps_3_0 /E main /O3.',
                    "// D3D9 ps_3_0; the alignment allows CreatePixelShader's DWORD input.",
                    'alignas(4) static constexpr unsigned char kUnderwaterPixelShader[] = {',
                    *rows, '};',
                    'static constexpr unsigned int kUnderwaterPixelShaderSize = sizeof(kUnderwaterPixelShader);', '',
                ]).encode('ascii')
                target.write_bytes(body)
            shader_record = dict(source=source, header=header, symbol=symbol,
                headerSha256=sha(body), headerBytes=len(body))
            if slots:
                shader_record['instructionSlots'] = int(slots.group(1))
            generated.append((target, folder / header))
            records.append(shader_record)
        for temporary_header, final_header in generated:
            os.replace(temporary_header, final_header)
    write_json(LOGDIR / 'shader-build.json', dict(status='SHADERS_FRESHLY_GENERATED',
        shaderCount=len(records), shaders=records, dependencies=dependencies))


def build_profile_tools():
    folder=WORK/'artifacts/profile-tools';folder.mkdir(parents=True,exist_ok=True)
    output=folder/'BF2OE.ProfileCheck.exe'
    run([tool('cl'),'/nologo','/std:c++17','/utf-8','/O2','/W4','/MT','/EHsc',str(ROOT/'build-tools/profile_check.cpp'),'/Fo'+str(folder)+'\\','/Fe'+str(output),'/link','/SUBSYSTEM:CONSOLE,6.01'])
    shutil.copy2(output,SRC/'Assets/BF2OE.ProfileCheck.exe')


def build_lens():
    import pefile
    folder = ROOT / 'lens-mvp/source'
    out = ROOT / 'lens-mvp/output'
    out.mkdir(parents=True, exist_ok=True)
    compile_lens_shaders(folder)
    # Shader compilation must succeed before creating the DLL.
    run([tool('cl'), '/nologo', '/std:c++17', '/utf-8', '/O2', '/W4', '/MT', '/EHsc', '/LD', 'component.cpp', 'R6BridgeX86.cpp', '/Fo' + str(out) + '\\', '/link', '/DEF:component.def', '/OUT:' + str(out / 'BF2OE.LensMVP.dll'), '/MAP:' + str(out / 'lens-mvp.map'), '/SUBSYSTEM:WINDOWS,6.01', 'user32.lib', 'ole32.lib', 'windowscodecs.lib'], folder)
    dll = out / 'BF2OE.LensMVP.dll'
    body = dll.read_bytes()
    pe = pefile.PE(data=body)
    imports = [item.dll.decode('ascii').lower() for item in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', [])]
    if pe.FILE_HEADER.Machine != 0x14c or not set(imports) <= {'kernel32.dll', 'user32.dll', 'gdi32.dll', 'ole32.dll'}:
        raise RuntimeError('Lens DLL machine/import contract mismatch: ' + repr(imports))
    shutil.copy2(dll, SRC / 'Assets/BF2OE.LensMVP.dll')
    descriptor = read_json(SRC / 'lens-mvp-component.json')
    settings_header = (folder / 'lens_mvp.hpp').read_text(encoding='utf-8-sig')
    settings_size = re.search(r'sizeof\(Settings\)\s*==\s*(\d+)', settings_header)
    if not settings_size:
        raise RuntimeError('Lens DLL Settings size declaration missing')
    descriptor['abi'].update(settingsBytes=int(settings_size.group(1)),
        effectFlagsOffset=40, effectFlags={'magnification': 1, 'thermal': 2, 'adsReticleClip': 4, 'enemyHighlight': 8})
    descriptor.update(componentSha256=sha(body), componentBytes=len(body), componentSource=dll.relative_to(ROOT).as_posix(), nativePending=False)
    write_json(SRC / 'lens-mvp-component.json', descriptor)
    write_json(LOGDIR / 'lens-binding.json', dict(sha256=sha(body), bytes=len(body), imports=imports, scope='new shader and DLL build; runtime ABI/rendering not yet tested'))


def build_native():
    from prepare_ai_inputs import compile_bridge_core
    compile_bridge_core(ROOT, tool('cl'), tool('link'))
    # The permanent updater observer is an input to both native identity and
    # the bundled AI runtime. Regenerate it before either consumes its ABI.
    run([sys.executable, '-B', WORK/'ai-service/tests/test_updater_timing.py'], ROOT)
    run([sys.executable, '-B', WORK/'ai-service/source/candidates/ai-aidll-bridge-20261024/build_bridge.py'], ROOT)
    prepare_ai_trajectory()
    sync_r5_ai_bridge_v2()
    run([sys.executable, '-B', WORK/'ai-parent-integration/test_binding_packaging.py'], ROOT)
    verify_native_ai_bridge_identity_fixture()
    verify_native_ai_fallback_policy_fixture()
    (WORK / 'affinity/candidate-groups').mkdir(parents=True, exist_ok=True)
    # The source handoff intentionally omits generated EXEs. Rebuild this input
    # before native composition instead of depending on the old workspace cache.
    stage('affinity')
    run([sys.executable, '-X', 'utf8', '-B', WORK / 'build_current_native.py'], ROOT)


def bind_native():
    import pefile
    native = (ART / 'runtime-template.exe').read_bytes()
    meta = read_json(ART / 'runtime.json')
    abi = read_json(SRC / 'native-config-generated.json')
    registry = read_json(SRC / 'settings-registry.json')
    pe = pefile.PE(data=native)
    if pe.FILE_HEADER.Machine != 0x14c or pe.OPTIONAL_HEADER.ImageBase != 0x400000:
        raise RuntimeError('Unexpected native PE architecture/base.')
    if meta['template_sha256'] != sha(native):
        raise RuntimeError('Native metadata identity mismatch.')
    count = abi['ConfigWords']
    actual = struct.unpack_from('<' + str(count) + 'I', native, meta['config_offset'])
    expected = tuple(value & 0xffffffff for value in abi['Defaults'])
    declared = registry['runtimeAbi']
    if (actual != expected or count * 4 != abi['ConfigBytes'] or
            (abi['ConfigVersion'], abi['ConfigBytes'], count) !=
            (declared['configVersion'], declared['configBytes'], declared['configWords'])):
        raise RuntimeError('Native registry/default words do not match actual PE.')
    # Refresh first-person-transition ownership from actual new export address.
    rva = meta['exports']['NativeFirstPersonTransitionMode'] - 0x400000
    offset = pe.get_offset_from_rva(rva)
    if native[offset:offset + 4] != bytes(4):
        raise RuntimeError('Native transition initial state mismatch.')
    contracts = read_json(SRC / 'feature-contracts.json')
    for row in registry['sharedDispatchExpressions']:
        if row.get('mandatoryInfrastructure'):
            contracts['Groups'].setdefault(row['group'],{})['MandatoryInfrastructure']=True
            contracts['Groups'][row['group']]['Installation']='always; optional consumer settings still gate behavior'
    contracts['AppendToggleSites'] = [row for row in contracts['AppendToggleSites'] if row['Group'] != 'first-person-transition']
    contracts['AppendToggleSites'].append(dict(Group='first-person-transition', Offset=offset, Length=4))
    write_json(SRC / 'feature-contracts.json', contracts)
    project = read_json(SRC / 'project.json')
    if (project['SettingsKeys'], project['SettingsSemanticsVersion']) != (
            registry['counts']['persistedCanonicalKeys'], registry['settingsSemanticsVersion']):
        raise RuntimeError('Project host settings count or semantics revision differs from the registry.')
    project.update(NativeSHA256=sha(native), NativeBuildPending=False)
    write_json(SRC / 'project.json', project)
    write_json(LOGDIR / 'native-binding.json', dict(sha256=sha(native), bytes=len(native), configVersion=abi['ConfigVersion'], configBytes=abi['ConfigBytes'], configWords=count, scope='new actual native PE/registered defaults; no game execution'))


def build_ai_service():
    # Only the explicit final build invokes this after native composition.
    # Loading/editing this source does not compile or start an AI component.
    import importlib.util
    path=WORK/'ai-service/prepare_product_runtime.py'
    spec=importlib.util.spec_from_file_location('final_ai_product_runtime',path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    result=module.prepare(ROOT,tool('cl'),dict(os.environ))
    write_json(LOGDIR/'ai-service-closure.json',result)
    if result.get('runtimeExecuted') is not False or result.get('gameplayValidated') is not False:
        raise RuntimeError('R8 service preparation must remain offline and gameplay-pending.')
    stage=Path(result['stage']).resolve()
    runtime=stage/'runtime/python/python.exe'
    entry=stage/'source/candidates/ai-joint-cancel-race-20261024/product_controller.py'
    if not runtime.is_file() or not entry.is_file():
        raise FileNotFoundError('R8 packaged Python interpreter/product entry missing.')
    code='import runpy,sys; assert sys.flags.isolated==1; ns=runpy.run_path('+repr(str(entry))+',run_name="bf2oe_r8_import_smoke"); assert callable(ns.get("start_service")); print("R8_AI_PRODUCT_ENTRY_IMPORT_PASS isolated="+str(sys.flags.isolated))'
    smoke=subprocess.run([str(runtime),'-I','-B','-c',code],cwd=str(ROOT),
        env=dict(os.environ,PYTHONDONTWRITEBYTECODE='1'),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
        text=True,encoding='utf-8',errors='replace')
    smoke_log=LOGDIR/'ai-r7-product-entry-import.log'
    smoke_log.write_text(smoke.stdout,encoding='utf-8')
    print(smoke.stdout,flush=True)
    if smoke.returncode or 'R8_AI_PRODUCT_ENTRY_IMPORT_PASS isolated=1' not in smoke.stdout:
        raise RuntimeError('R8 product entry isolated import failed; exact log: '+str(smoke_log))
    result['entryImportSmoke']=dict(status='PASS',runtime=str(runtime),entry=str(entry),
        isolation='-I',scope='inert product entry import only; start_service not called')
    service_build=WORK/'artifacts/architecture-current/build/ai-service-build.json'
    service_data=read_json(service_build);service_data['entryImportSmoke']=result['entryImportSmoke'];write_json(service_build,service_data)
    write_json(LOGDIR/'ai-service-closure.json',result)


def build_host():
    path = SRC / 'build_current.py'
    run([sys.executable, '-X', 'utf8', '-B', path], ROOT)
    project = read_json(SRC / 'project.json')
    version_tag = PROGRAM_VERSION.replace('.', '')
    project.update(HostBuildPending=False, DevelopmentStage=f'V{version_tag}_{BUILD_LABEL}_CANDIDATE')
    write_json(SRC / 'project.json', project)


def verify_current_settings():
    folder = WORK / 'artifacts/architecture-current/build'
    identity = read_json(folder / 'build-identity.json')
    host = folder / identity['OutputFileName']
    checker = LOGDIR / 'VerifyCurrentSettings.exe'
    run([tool('csc'), '/nologo', '/target:exe', '/platform:x86', '/r:System.Web.Extensions.dll', '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll', '/r:System.Core.dll', '/out:' + str(checker), ROOT / 'tests-unified/VerifyCurrentSettings.cs'], ROOT)
    result = subprocess.run([str(checker), str(host), PROGRAM_VERSION], cwd=str(ROOT), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    print(result.stdout, flush=True)
    result.check_returncode()
    markers = re.findall(r'^CURRENT_SETTINGS_CASES=([1-9][0-9]*)$', result.stdout, re.MULTILINE)
    if len(markers) != 1:
        raise RuntimeError('Current settings checker did not report one executed case count.')
    write_json(LOGDIR / 'current-settings.json', dict(status='PASS', currentAbi=read_json(SRC / 'native-config-generated.json')['ConfigVersion'], cases=int(markers[0]), scope='Current producer, settings, fixed values, corrupt data and foreign target cases.'))


def package_and_verify(source_commit=None):
    import pefile
    folder = WORK / 'artifacts/architecture-current/build'
    identity = read_json(folder / 'build-identity.json')
    host = folder / PRODUCT_FILENAME
    if (identity.get('OutputFileName') != PRODUCT_FILENAME or identity.get('ProgramVersion') != PROGRAM_VERSION
            or identity.get('CandidateRevision') != BUILD_LABEL or identity.get('BuildOutputSubdirectory') != DIST_NAME
            or not host.is_file()):
        raise RuntimeError(f'Expected actual {PROGRAM_VERSION} Host identity/output missing.')
    with pefile.PE(str(host)) as pe:
        if not pe.OPTIONAL_HEADER.DATA_DIRECTORY[14].VirtualAddress:
            raise RuntimeError('Output is not a managed Host PE.')
        fixed = getattr(pe, 'VS_FIXEDFILEINFO', [])
        major, minor, patch, revision = windows_version_parts(PROGRAM_VERSION)
        expected = ((major << 16) | minor, (patch << 16) | revision)
        if len(fixed) != 1 or ((fixed[0].FileVersionMS, fixed[0].FileVersionLS) != expected
                               or (fixed[0].ProductVersionMS, fixed[0].ProductVersionLS) != expected):
            raise RuntimeError(f'Host PE file and product versions must both match {PROGRAM_VERSION}.')
    native = (ART / 'runtime-template.exe').read_bytes()
    lens = (SRC / 'Assets/BF2OE.LensMVP.dll').read_bytes()
    hud = read_json(SRC/'hud-product-component.json')
    if identity['RuntimeSHA256'] != sha(native) or identity['LensMvpComponentSHA256'] != sha(lens):
        raise RuntimeError('Host build identity does not pair current native and Lens.')
    # Full embedded-resource verification is performed by the standalone verifier.
    run([sys.executable, '-B', ROOT / 'build-tools/verify_embedded.py', str(host)], ROOT)
    package = DIST / PACKAGE_NAME
    package.mkdir(parents=True, exist_ok=True)
    for previous in package.glob('*.exe'):
        if previous.name not in (host.name, "BF2OE.ProfileCheck.exe"):
            raise RuntimeError('Unexpected old EXE in output directory; use a clean extracted build package.')
    shutil.copy2(host, package / host.name)
    service=read_json(folder/'ai-service-build.json')
    stage=Path(service['stage']).resolve()
    if not stage.is_relative_to((WORK/'ai-service/prepared').resolve()):
        raise RuntimeError('AI resource staging must remain in the private prepared closure.')
    manifest=(stage/'PRODUCT_RUNTIME_MANIFEST.json').read_bytes()
    if (sha(manifest)!=service['manifestSHA256'] or service['nativeTemplateSHA256']!=sha(native)
            or identity.get('AiAsyncServiceManifestSHA256')!=service['manifestSHA256']
            or identity.get('AiAsyncLiveBindingSHA256')!=service['liveBindingSHA256']):
        raise RuntimeError('Final AI resources/Host identity do not pair this composed native.')
    service_manifest=json.loads(manifest)
    service_archive=folder/'AIService.runtime.zip'
    if (not service_archive.is_file() or service_archive.stat().st_size!=service['archiveBytes']
            or sha(service_archive.read_bytes())!=service['archiveSHA256']):
        raise RuntimeError('Same-build embedded AI runtime archive identity mismatch.')
    for row in service_manifest['files']:
        relative=Path(row['path'])
        target=(stage/relative).resolve()
        if relative.is_absolute() or not target.is_relative_to(stage):
            raise RuntimeError('AI runtime resource escapes its private staging closure.')
        body=target.read_bytes()
        if len(body)!=row['bytes'] or sha(body)!=row['sha256']:
            raise RuntimeError('Staged AI resource identity mismatch: '+row['path'])
    if (package/'AIService').exists():
        raise RuntimeError('R8 must deploy AIService from the verified embedded runtime archive, not an adjacent directory.')
    from release_gate import BLANK_TEMPLATE, DIAGNOSTICS, ENGLISH_BLANK_TEMPLATE, GUIDES, U10, offline_guide
    published_help = os.environ.get('BF2OE_PUBLISHED_WEAPON_HELP_DIR')
    help_root = Path(published_help) if published_help else ROOT
    profile_source=help_root/'ProfileTemplates'
    profile_templates=package/'ProfileTemplates'
    profile_templates.mkdir(exist_ok=True)
    readme = (profile_source/'README.md').read_bytes()
    (profile_templates/'README.md').write_bytes(readme.replace(
        b'../work/bf2-native/Tutorials/weapon-actions.html', '../武器动作系统使用说明.html'.encode()))
    blank_templates = [BLANK_TEMPLATE]
    if not published_help or (profile_source / ENGLISH_BLANK_TEMPLATE).exists():
        blank_templates.append(ENGLISH_BLANK_TEMPLATE)
    else:
        (profile_templates / ENGLISH_BLANK_TEMPLATE).unlink(missing_ok=True)
    for name in blank_templates:
        shutil.copy2(profile_source / name, profile_templates / name)
    shutil.copytree(profile_source/'WeaponOverlay',profile_templates/'WeaponOverlay',dirs_exist_ok=True)
    tutorials = help_root / 'Tutorials' if published_help else SRC / 'Tutorials'
    guide=tutorials/'weapon-actions.html'
    guide_name='武器动作系统使用说明.html'
    shutil.copy2(guide,package/guide_name)
    shutil.copy2(SRC/'Assets/BF2OE.ProfileCheck.exe',package/'BF2OE.ProfileCheck.exe')
    shutil.copy2(ROOT/'docs/HUD_USER_GUIDE.md',package/'HUD宽屏修复说明.md')
    (package/'更新说明.md').write_text(
        player_notes((ROOT/'CHANGELOG.md').read_text(encoding='utf-8-sig'), BUILD_ROUND, BUILD_LABEL), encoding='utf-8')
    shutil.copy2(ROOT/'docs/AI_PERFORMANCE_USER_GUIDE.md',package/'AI性能采样说明.md')
    shutil.copy2(ROOT/'docs/AudioRedux_1.3.0.html',package/'AudioRedux使用说明.html')
    shutil.copytree(ROOT/'licenses/AudioRedux',package/'licenses/AudioRedux',dirs_exist_ok=True)
    shutil.copytree(ROOT/'diagnostics/AudioRedux',package/'diagnostics/AudioRedux',dirs_exist_ok=True)
    instructions = (
        f'BF2OE {BUILD_LABEL}\n\n'
        f'完整解压后打开修改器，确认标题显示 {BUILD_LABEL}。在顶栏选定 BF2.exe，编辑完从底栏查看待应用项。写入前请正常退出游戏。详见更新说明.md。\n\n'
        '首次使用、升级和恢复请看 guide.md。常见问题见 troubleshooting.md。English guide: guide.en.md。\n\n'
        '监控独立于AI异步，AI关闭时也可使用。采样工具内嵌在修改器中，不依赖系统Python。PresentMon帧采样在x64 Windows 10+按需使用；工具或ETW权限不可用时记录原因，普通CPU采样继续。DXVK/Vulkan缺少可靠CPU帧边界，CPU帧分项显示未知。报告默认保存在LocalAppData/BF2OE/AIPerformance。\n\n'
        '宽屏 HUD 适配默认关闭，可在「HUD 与镜片」设置，在「游戏实时观测」读取运行状态。详见 HUD宽屏修复说明.md。性能采样方法见 AI性能采样说明.md。\n'
        'AIService runtime 内嵌，按需部署到 BF2OE/AIService。游戏默认使用自带 Python 2.3.4。可在「资源与环境」的「游戏 Python 版本」中安装私有 Python 2.7 或切回游戏自带版本。普通应用沿用当前 Python 选择。\n'
        '\n自定义闪光弹随 AI 增强启用。武器模板名含小写 flashbang，例如 my_flashbang。'
        '在武器 tweak 中用 ObjectTemplate.aiTemplate 绑定 AI 模板，在模组加载的 ai/Weapons.ai 中用 '
        'weaponTemplate.create 定义同名模板，再填写 weaponTemplate.setExplosionRadius 10.0。'
        '受闪范围填正数，单位为米。Bot 会结合该范围和朝向判定，投射物的爆炸半径另行设置。'
        'weaponTemplate.isThrown 可省略，也可按装备的实际用法设置。'
        '要禁用 Bot 主动选用这把武器，把各目标类型的 weaponTemplate.setStrength 权重设为 0。\n'
    )
    (package / '使用说明.txt').write_text(instructions, encoding='utf-8-sig')
    for filename in GUIDES:
        guide_text = (ROOT/'docs/user'/filename).read_text(encoding='utf-8-sig')
        (package/filename).write_text(offline_guide(guide_text), encoding='utf-8')
    write_json(package/'BUILD-INFO.json', dict(round=BUILD_LABEL, sourceCommit=source_commit))
    if (ROOT/'diagnostics/Collect-U10Actions.ps1').is_file():
        run([sys.executable, '-X', 'utf8', ROOT/'build-tools/make_u10_collector.py'],ROOT)
        (package/'diagnostics').mkdir(exist_ok=True)
        for name in (*U10, 'u10-layout.json'):
            shutil.copy2(ROOT/'diagnostics'/name,package/'diagnostics'/name)
    (package/'diagnostics').mkdir(exist_ok=True)
    for name in DIAGNOSTICS:
        shutil.copy2(ROOT/'diagnostics'/name,package/'diagnostics'/name)
    archive = DIST / f'{PACKAGE_NAME}_Full.zip'
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
        for path in sorted(package.rglob('*')):
            if path.is_file():
                z.write(path, PACKAGE_NAME + '/' + path.relative_to(package).as_posix())
    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None:
            raise RuntimeError('Final ZIP CRC verification failed.')
        if z.read(PACKAGE_NAME + '/' + host.name) != host.read_bytes():
            raise RuntimeError('The packaged Host differs from the verified build.')
        if (z.read(f'{PACKAGE_NAME}/{guide_name}') != guide.read_bytes() or
                any(z.read(f'{PACKAGE_NAME}/ProfileTemplates/{name}') != (profile_source / name).read_bytes()
                    for name in blank_templates)):
            raise RuntimeError('The packaged weapon guide or blank INI differs from the current tutorial.')
    return dict(releaseRevision=PROGRAM_VERSION,
                profileCheckSha256=sha((SRC/'Assets/BF2OE.ProfileCheck.exe').read_bytes()),
                packageRoot=str(package),host=str(package / host.name),hostSha256=sha(host.read_bytes()),zip=str(archive),zipSha256=sha(archive.read_bytes()),nativeSha256=sha(native),lensSha256=sha(lens),hudDllSha256=hud['dllSHA256'],hudLoaderSha256=hud['loaderSHA256'],aiServiceArchiveSHA256=service['archiveSHA256'],aiServiceManifestSHA256=service['manifestSHA256'],aiLiveBindingSHA256=service['liveBindingSHA256'],aiServiceRuntimeArchiveBytes=service['archiveBytes'],aiServiceRuntimeFileCount=len(service_manifest['files']),aiServiceRuntimeEmbedded=True,aiServiceExternalDirectoryIncluded=False)



def prepare_ai_trajectory():
    """Run only after rebuilding the unmodified bridge, before signing its identity."""
    from ai_trajectory import prepare_pair
    candidate = WORK/'ai-service/source/candidates/ai-aidll-bridge-20261024/output'
    ordinary = SRC/'Assets/BF2OE.AIDLL.V022.dll'
    bridge = candidate/'AIDLL.dll'
    metadata = candidate/'ABI.json'
    ART.mkdir(parents=True, exist_ok=True)
    original = read_json(metadata)
    plain, enhanced, abi = prepare_pair(tool('ml'), ART, ordinary, bridge, original,
                                        ai_bridge_binding_producer())
    layout = candidate.parent/'bridge_layout.hpp'
    text = layout.read_text(encoding='utf-8')
    previous = 'BridgeImageSize=0x%X;' % original['image_size']
    if text.count(previous) != 1:
        raise ValueError('Bridge layout no longer describes the original image')
    layout.write_text(text.replace(previous, 'BridgeImageSize=0x%X;' % abi['image_size']), encoding='utf-8')
    (ART/'AIDLL-before-trajectory.dll').write_bytes(bridge.read_bytes())
    (ART/'BF2OE.AIDLL.Trajectory.dll').write_bytes(plain)
    bridge.write_bytes(enhanced)
    write_json(metadata, abi)


def sync_r5_ai_bridge_v2():
    """Synchronize the built ABI-v2 bridge into both product and runtime inputs."""
    candidate=WORK/'ai-service/source/candidates/ai-aidll-bridge-20261024/output'
    dll=candidate/'AIDLL.dll';abi_path=candidate/'ABI.json'
    if not dll.is_file() or not abi_path.is_file():
        raise FileNotFoundError('R5 ABI-v2 bridge build output is incomplete.')
    body=dll.read_bytes();abi=read_json(abi_path)
    base_raw=(SRC/'Assets/BF2OE.AIDLL.V022.dll').read_bytes()
    ai_bridge_binding_producer().validate_bridge(body,abi,base_raw)
    digest=sha(body).lower();base=sha(base_raw).lower()
    header=(candidate.parent/'bridge_abi.hpp').read_text(encoding='utf-8-sig')
    for marker in ('ABI_VERSION=2','LOCAL_FORMAL_SIZE=0x490000','CLUSTER_FORMAL_SIZE=0xA70000','MAPPING_OFFSET=0x1000','MAPPING_SIZE=0xA71000'):
        if marker not in header:raise ValueError('R5 native bridge source layout differs from ABI.json: '+marker)
    abi_raw=abi_path.read_bytes()
    targets=((SRC/'Assets/BF2OE.AIDLL.Async004E.dll',body),
             (WORK/'ai-service/assets/ai-bridge/AIDLL.dll',body),
             (SRC/'Assets/BF2OE.AIDLL.Async004E.ABI.json',abi_raw),
             (WORK/'ai-service/assets/ai-bridge/ABI.json',abi_raw))
    for target,raw in targets:
        target.parent.mkdir(parents=True,exist_ok=True)
        if not target.is_file() or target.read_bytes()!=raw:target.write_bytes(raw)
    descriptor=read_json(SRC/'ai-enhancement-component.json')
    ordinary=ART/'BF2OE.AIDLL.Trajectory.dll'
    plain=ordinary.read_bytes()
    descriptor.update(componentSource=ordinary.relative_to(ROOT).as_posix(),
        componentSha256=sha(plain),componentBytes=len(plain),
        asyncComponentSha256=digest,asyncComponentBytes=len(body),
        asyncAbiVersion=2,asyncMappingOffset=abi['mapping_offset'],asyncMappingSize=abi['mapping_size'],
        asyncFormalSizes=abi['formal_sizes'],asyncNativePending=False,
        asyncRuntimeAcceptance='Offline capacity/retention/ABI checks passed; native game integration and gameplay remain unverified.')
    write_json(SRC/'ai-enhancement-component.json',descriptor)
    for target,raw in targets:
        if target.read_bytes()!=raw:raise ValueError('R5 bridge asset synchronization failed: '+str(target))
    result=dict(status='PASS',abiVersion=2,sha256=digest,bytes=len(body),
        baseSHA256=base,mappingOffset=abi['mapping_offset'],mappingSize=abi['mapping_size'],
        formalSizes=abi['formal_sizes'],dispatchEntries=len(abi['dispatch_entries']),
        targets=[str(p) for p,_ in targets],scope='source/assets only; no game or target process')
    write_json(LOGDIR/'ai-bridge-v2-integration.json',result)
    print('R5_AI_BRIDGE_ABI_V2_PASS '+json.dumps(result,ensure_ascii=False),flush=True)
    return result


def verify_ai_capacity_retention():
    """Run the focused offline map-capacity and rolling-retention modules."""
    joint=WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024'
    tests=('test_map_support','test_flow_ledger','test_pack_failures',
           'test_local_rolling_retention','test_session_guard','test_retention')
    missing=[name for name in tests if not (joint/(name+'.py')).is_file()]
    if missing:raise FileNotFoundError('R5 focused AI regression modules missing: '+', '.join(missing))
    with tempfile.TemporaryDirectory(prefix='ai-r5-',dir=str(LOGDIR)) as test_temp:
        env=dict(os.environ,TEMP=test_temp,TMP=test_temp,PYTHONDONTWRITEBYTECODE='1')
        command=[sys.executable,'-B','-m','unittest','-v',*tests]
        result=subprocess.run(command,cwd=str(joint),env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
            text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'ai-r5-offline-retention.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True)
    if result.returncode:raise RuntimeError('R5 map/retention regression failed; exact log: '+str(LOGDIR/'ai-r5-offline-retention.log'))
    match=re.search(r'Ran\s+(\d+) tests?\s+in\s+[0-9.]+s',result.stdout)
    if not match or int(match.group(1))<50 or not re.search(r'^OK$',result.stdout,re.M):
        raise RuntimeError('R5 expected at least 50 focused AI offline test cases; exact log: '+str(LOGDIR/'ai-r5-offline-retention.log'))
    return dict(status='PASS',tests=int(match.group(1)),modules=list(tests),log=str(LOGDIR/'ai-r5-offline-retention.log'),
        scope='offline unit fixtures only; no game, owner, watcher, or worker process')

def check_current_sources():
    preflight = check_sources(ROOT)
    check_cmd_contract(vcvars_capture_command())
    preflight['checks'].append('cmd_quoting_and_exit_code')
    tutorial_source=SRC/'Tutorials/Source'
    run([sys.executable,'-B',tutorial_source/'build_weapon_actions_manual.py','--check'])
    run([sys.executable,'-B',tutorial_source/'test_weapon_actions_manual.py'])
    preflight['checks'].append('weapon_manual_and_blank_template')
    return preflight


def verify_sources():
    write_json(LOGDIR / 'source-preflight.json', dict(status='STARTING', root=str(ROOT)))
    preflight = check_current_sources()
    write_json(LOGDIR / 'source-preflight.json', preflight)
    print('SOURCE PREFLIGHT PASSED:', ', '.join(preflight['checks']), flush=True)
    for warning in preflight['warnings']:
        print('WARNING:', warning, flush=True)


def verify_host_content():
    # Actual current PE/settings/patch correctness and HUD transactions are core gates.
    checker494=LOGDIR/'BF2ModifierVerification494.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/r:System.Web.Extensions.dll','/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.Core.dll','/out:'+str(checker494),ROOT/'tests-unified/Verify494.cs'])
    identity494=read_json(WORK/'artifacts/architecture-current/build/build-identity.json')
    mcx_profile=ROOT/'ProfileTemplates/WeaponOverlay/Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini'
    result494=subprocess.run([str(checker494),str(WORK/'artifacts/architecture-current/build'/identity494['OutputFileName']),
        str(mcx_profile),str(SRC/'settings-registry.json')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify494.txt').write_text(result494.stdout,encoding='utf-8');print(result494.stdout,flush=True);result494.check_returncode()
    hud_checker=LOGDIR/'BF2HudShaderResourcesVerification.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/r:System.Core.dll','/r:System.IO.Compression.dll','/r:System.IO.Compression.FileSystem.dll','/out:'+str(hud_checker),ROOT/'tests-495/VerifyHudShaderResources.cs'])
    # This offline transaction fixture writes only under Path.GetTempPath().
    # The desktop app's redirected user TEMP may be read-only in the managed
    # executor, so give this one child a disposable workspace-owned directory.
    fixture_temp = ROOT/'temp'
    fixture_temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='h-',dir=fixture_temp) as hud_temp:
        hud_env=dict(os.environ,TEMP=hud_temp,TMP=hud_temp)
        hud_result=subprocess.run([str(hud_checker),str(WORK/'artifacts/architecture-current/build'/identity494['OutputFileName']),str(ROOT/'tests-495/fixtures/hud-mode2-source.fx')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace',env=hud_env)
    (LOGDIR/'verify-hud-resources.txt').write_text(hud_result.stdout,encoding='utf-8');print(hud_result.stdout,flush=True);hud_result.check_returncode()


def verify_staged_write():
    folder=WORK/'artifacts/architecture-current/build'
    identity=read_json(folder/'build-identity.json')
    host=folder/identity['OutputFileName']
    references=['System.Core.dll','System.Windows.Forms.dll','System.Drawing.dll','System.Web.Extensions.dll','System.IO.Compression.dll','System.IO.Compression.FileSystem.dll']
    # CLR resolves a referenced EXE by simple assembly name beside the test
    # executable, not from the absolute /r: path. Keep a byte-identical Host
    # beside this isolated runner so the focused fixture loads the just-built
    # production assembly without touching the installed game or live Host.
    with tempfile.TemporaryDirectory(prefix='txd-run-',dir=str(LOGDIR)) as runner_dir:
        runner_dir=Path(runner_dir)
        isolated_host=runner_dir/host.name
        shutil.copy2(host,isolated_host)
        checker=runner_dir/'BF2ModifierVerification.exe'
        run([tool('csc'),'/nologo','/target:exe','/codepage:65001','/out:'+str(checker),'/r:'+str(isolated_host)]+['/r:'+name for name in references]+[SRC/'Tests/TransactionFailureDiagnosticsTests.cs'],ROOT)
        with tempfile.TemporaryDirectory(prefix='txd-',dir=str(LOGDIR)) as fixture:
            result=subprocess.run([str(checker),fixture,str(WORK)],cwd=str(ROOT),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify-staged-write.txt').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True)
    result.check_returncode()


def verify_hud_source_fixtures():
    env=dict(os.environ,CXX=tool('cl'),BF2OE_CL=tool('cl'))
    for relative in (
        'work/hud-product/component/tests/test_corrective_loader.py',
        'work/hud-product/component/tests/test_product_log_path.py',
        'work/native/missing_texture_startup/tests/test_hud_product_startup_contract.py'):
        path=ROOT/relative
        print('RUN HUD/native focused source fixture:',path,flush=True)
        subprocess.run([sys.executable,'-B',str(path)],cwd=str(ROOT),env=env,check=True)


def verify_hud_corrective():
    run([sys.executable,'-B',ROOT/'build-tools/test_hud_corrective.py',
         '--output',LOGDIR/'hud-corrective-r20'])


def verify_weapon_switch_r8():
    run([sys.executable,'-B',ROOT/'build-tools/test_generic_holster_fire.py',
         '--output',LOGDIR/'holster-fire-r8'])
    run([sys.executable,'-B',ROOT/'work/native/action_core/tests/test_equipment_ads_switch.py',
         '--output',LOGDIR/'ads-switch-r10'])


def verify_hud_backend_apply():
    identity=read_json(WORK/'artifacts/architecture-current/build/build-identity.json')
    host=WORK/'artifacts/architecture-current/build'/identity['OutputFileName']
    checker=LOGDIR/'VerifyHudBackendApply.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/codepage:65001',
         '/r:System.Core.dll','/r:System.Windows.Forms.dll','/r:System.Drawing.dll',
         '/out:'+str(checker),ROOT/'tests-495/VerifyHudBackendApply.cs'])
    temp_root=ROOT/'temp/hud-escape-r15-20261029/host-apply';temp_root.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='fixture-',dir=str(temp_root)) as temp_path:
        if not Path(temp_path).resolve().is_relative_to(temp_root.resolve()):
            raise RuntimeError('HUD Apply fixture must remain in its project temp directory')
        result=subprocess.run([str(checker),str(host)],cwd=str(ROOT),
            env=dict(os.environ,TEMP=temp_path,TMP=temp_path),stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify-hud-backend-apply.txt').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True);result.check_returncode()


def build_ai_cluster_fixture():
    folder = WORK / 'ai-service/source/candidates/ai-cluster-cut-20261024'
    run([tool('cl'), '/nologo', '/O2', '/W4', '/WX', '/EHsc', '/GS-',
         'fixture_owner.cpp', '/Fe:fixture_owner.exe',
         '/link', '/MACHINE:X86', '/LARGEADDRESSAWARE', '/NXCOMPAT:NO'], folder)


def verify_ai_runtime_failures():
    # Focused rolling-counter, PREPARATION_WAIT and STOP/cleanup regressions, without a game.
    core=LOGDIR/'verify-ai-live-binding.exe'
    run([tool('cl'),'/nologo','/std:c++17','/O2','/MT','/EHsc',
        '/Fe:'+str(core),'/Fo:'+str(LOGDIR/'verify-ai-live-binding.obj'),
        WORK/'ai-parent-integration/test_live_binding.cpp'])
    run([core])
    regressions=(
        ('runtime-failures',WORK/'ai-service/tests/test_runtime_failure_regressions.py'),
        ('lane-target-exit',WORK/'ai-service/tests/test_lane_target_exit.py'),
        ('worker-partial-retirement',WORK/'ai-service/tests/test_worker_pool_partial_retirement.py'),
        ('preparation-wait',WORK/'ai-service/tests/test_preparation_wait.py'),
        ('independent-lane-preparation',WORK/'ai-service/tests/test_independent_lane_preparation.py'),
        ('controller-diagnostics',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_product_controller_diagnostics.py'),
        ('local-tracker-contract',WORK/'ai-service/tests/test_local_tracker_contract.py'),
        ('cluster-product-abort-cleanup',WORK/'ai-service/tests/test_cluster_product_abort_cleanup.py'),
        ('preparation-discovery-window',WORK/'ai-service/tests/test_preparation_discovery_window.py'),
        ('prepared-node-finite',WORK/'ai-service/tests/test_prepared_node_finite.py'),
        ('cluster-projection-encoding',WORK/'ai-service/tests/test_cluster_projection_encoding.py'),
        ('native-cluster-projection',WORK/'ai-service/tests/test_native_cluster_projection.py'),
        ('shared-worker-pool',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_worker_pool.py'),
        ('shared-worker-map-support',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_map_support.py'),
        ('session-guard',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_session_guard.py'),
        ('controller-stage-clock',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_controller_timing.py'),
        ('controller-stage-integration',WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024/test_controller_timing_integration.py'),
        ('controller-stage-telemetry',WORK/'ai-service/tests/test_controller_stage_telemetry.py'),
        ('local-compact-integration',WORK/'ai-service/tests/test_local_compact_integration.py'),
        ('local-compact-plan',WORK/'ai-service/tests/test_local_compact_plan.py'),
        ('local-numeric-wire',WORK/'ai-service/tests/test_local_numeric_wire.py'),
        ('cluster-native-return',WORK/'ai-service/tests/test_cluster_native_return.py'),
        ('cluster-reply-index',WORK/'ai-service/tests/test_cluster_reply_index.py'),
        ('local-seed-preparation',WORK/'ai-service/tests/test_local_seed_preparation.py'))
    with tempfile.TemporaryDirectory(prefix='ai-r8-',dir=str(LOGDIR)) as directory:
        env=dict(os.environ,BF2OE_TEST_TEMP=directory,TEMP=directory,TMP=directory,PYTHONDONTWRITEBYTECODE='1')
        for name,path in regressions:
            # The standalone guard script also rewrites a tracked qualification receipt.
            args=['-m','unittest','-v',path.stem] if name=='session-guard' else [str(path)]
            result=subprocess.run([sys.executable,'-B',*args],cwd=str(path.parent),env=env,
                stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
            log=LOGDIR/('ai-r8-'+name+'.log');log.write_text(result.stdout,encoding='utf-8')
            print(result.stdout,flush=True)
            if result.returncode:raise RuntimeError('AI '+name+' regression failed; exact log: '+str(log))
        result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-X','utf8','-B',
            str(WORK/'ai-service/tests/test_cluster_overlay_ownership.py'),'--out',str(Path(directory)/'cluster-overlay')],
            cwd=str(ROOT),env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
            text=True,encoding='utf-8',errors='replace')
        (LOGDIR/'ai-cluster-overlay-ownership.log').write_text(result.stdout,encoding='utf-8')
        print(result.stdout,flush=True);result.check_returncode()


def verify_ai_product_seam():
    # This offline fixture creates temporary SESSION.json and recovery markers.
    # The desktop's redirected user TEMP may be read-only in managed builds,
    # so keep the child process's temp files inside the writable build log.
    with tempfile.TemporaryDirectory(prefix='ai-product-seam-',dir=str(LOGDIR)) as directory:
        env=dict(os.environ,TEMP=directory,TMP=directory,TMPDIR=directory)
        result=subprocess.run([sys.executable,'-X','utf8','-B',WORK/'ai-service/tests/test_product_seam.py'],
            cwd=str(ROOT),env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
            text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'ai-product-seam.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True)
    result.check_returncode()


def verify_ai_preparation_mapping():
    temporary=next((p for p in ROOT.parents if p.name.lower()=='temp'),ROOT/'temp')
    temporary.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ai-map-build-',dir=str(temporary)) as directory:
        output=Path(directory);fixture=output/'mapping.exe'
        run([tool('cl'),'/nologo','/std:c++17','/O2','/MT','/EHsc',
             '/Fe:'+str(fixture),'/Fo:'+str(output/'mapping.obj'),
             WORK/'ai-service/source/candidates/ai-shared-batch-lock-20261024/fixture_mapping.cpp',
             '/link','/LARGEADDRESSAWARE'])
        result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-I','-B',
             str(WORK/'ai-service/tests/test_preparation_shared_mapping.py'),'--fixture-exe',str(fixture),
             '--temp-root',str(output),'--report',str(LOGDIR/'ai-preparation-mapping.json')],
             cwd=str(ROOT),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,
             encoding='utf-8',errors='replace')
    (LOGDIR/'ai-preparation-mapping.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True);result.check_returncode()
    result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-I','-B',
         str(WORK/'ai-service/tests/test_publisher_copy_classification.py')],cwd=str(ROOT),
         stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'ai-publisher-copy-classification.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True);result.check_returncode()
    result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-I','-B',
         str(WORK/'ai-service/tests/test_mailbox_seed_encoding.py'),'--dll',
         str(WORK/'ai-service/source/candidates/ai-owned-cost-host-20261024/native_mailbox.dll')],
         cwd=str(ROOT),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'ai-mailbox-seed-encoding.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True);result.check_returncode()
    for name,relative in (
        ('advance-timing','tests/test_advance_timing.py'),
        ('session-telemetry','source/candidates/ai-session-telemetry-20261024/test_session_telemetry.py'),
        ('product-telemetry','tests/test_product_telemetry.py'),
        ('worker-execution-observation','tests/test_worker_execution_observation.py'),
        ('dependency-closure','tests/test_runtime_dependency_closure.py')):
        result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-B',
             str(WORK/'ai-service'/relative)],cwd=str(ROOT),stdout=subprocess.PIPE,
             stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        (LOGDIR/('ai-'+name+'.log')).write_text(result.stdout,encoding='utf-8')
        print(result.stdout,flush=True);result.check_returncode()


def verify_ai_preparation_cleanup():
    temporary=next((p for p in ROOT.parents if p.name.lower()=='temp'),ROOT/'temp')
    temporary.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ai-cleanup-',dir=str(temporary)) as directory:
        for name in ('preparation-cleanup','menu-exit-cleanup','allocation-stop-retirement'):
            test='test_'+name.replace('-','_')+'.py'
            result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-I','-B',
                str(WORK/'ai-service/tests'/test)],cwd=str(ROOT),
                env=dict(os.environ,BF2OE_TEST_TEMP=directory),stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
            (LOGDIR/('ai-'+name+'.log')).write_text(result.stdout,encoding='utf-8')
            print(result.stdout,flush=True);result.check_returncode()
    joint=WORK/'ai-service/source/candidates/ai-joint-cancel-race-20261024'
    run([str(WORK/'ai-service/runtime/python/python.exe'),'-I','-B',
        WORK/'ai-service/tests/test_idle_poll.py'],ROOT)
    result=subprocess.run([str(WORK/'ai-service/runtime/python/python.exe'),'-B',
        '-m','unittest','-v','test_flow_ledger'],cwd=str(joint),
        stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'ai-flow-ledger.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True);result.check_returncode()


def verify_default_side_crosshair():
    folder=WORK/'artifacts/architecture-current/build'
    identity=read_json(folder/'build-identity.json')
    run([sys.executable,'-B',ROOT/'tests-495/test_default_side_crosshair.py',
        '--source-root',ROOT,'--output',LOGDIR/'sidecross',
        '--host',folder/identity['OutputFileName']])


def verify_weapon_action_dialog():
    identity494=read_json(WORK/'artifacts/architecture-current/build/build-identity.json')
    dialog_checker=LOGDIR/'VerifyWeaponActionDialog.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.Core.dll','/out:'+str(dialog_checker),ROOT/'tests-495/Verify495Layout.cs'])
    dialog_result=subprocess.run([str(dialog_checker),str(WORK/'artifacts/architecture-current/build'/identity494['OutputFileName'])],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify-weapon-action-dialog.txt').write_text(dialog_result.stdout,encoding='utf-8');print(dialog_result.stdout,flush=True);dialog_result.check_returncode()


def verify_file_publish_times():
    identity=read_json(WORK/'artifacts/architecture-current/build/build-identity.json')
    checker=LOGDIR/'VerifyFilePublishTimes.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/r:System.Core.dll','/out:'+str(checker),ROOT/'tests-495/VerifyFilePublishTimes.cs'])
    result=subprocess.run([str(checker),str(WORK/'artifacts/architecture-current/build'/identity['OutputFileName'])],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify-file-publish-times.txt').write_text(result.stdout,encoding='utf-8');print(result.stdout,flush=True);result.check_returncode()


def verify_audio_resources():
    run([sys.executable,'-B',ROOT/'tests-495/test_audio_enhancement.py'],ROOT)
    identity=read_json(WORK/'artifacts/architecture-current/build/build-identity.json')
    checker=LOGDIR/'VerifyAudioEnhancement.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/r:System.Core.dll','/out:'+str(checker),ROOT/'tests-495/VerifyAudioEnhancement.cs'])
    result=subprocess.run([str(checker),str(WORK/'artifacts/architecture-current/build'/identity['OutputFileName']),str(ROOT/'temp/audio-resource-transactions')],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
    (LOGDIR/'verify-audio-resources.txt').write_text(result.stdout,encoding='utf-8');print(result.stdout,flush=True);result.check_returncode()


def verify_strong_compatibility():
    folder=WORK/'artifacts/architecture-current/build'
    identity=read_json(folder/'build-identity.json')
    checker=LOGDIR/'VerifyStrongCompatibility.exe'
    run([tool('csc'),'/nologo','/target:exe','/platform:x86','/codepage:65001',
         '/r:System.Core.dll','/r:System.Web.Extensions.dll','/r:System.IO.Compression.dll',
         '/r:System.IO.Compression.FileSystem.dll','/out:'+str(checker),ROOT/'tests/compatibility/VerifyStrongCompatibility.cs'])
    temporary=next((p for p in ROOT.parents if p.name.lower()=='temp'),ROOT/'temp')
    temporary.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='r8r1-',dir=str(temporary)) as directory:
        fixture_report=Path(directory)/'report.json'
        result=subprocess.run([str(checker),str(folder/identity['OutputFileName']),directory,
             str(fixture_report)],cwd=str(ROOT),stdout=subprocess.PIPE,
             stderr=subprocess.STDOUT,text=True,encoding='utf-8',errors='replace')
        if fixture_report.exists():shutil.copy2(fixture_report,LOGDIR/'strong-compatibility.json')
    if (LOGDIR/'strong-compatibility.json').exists():
        fixture_result=read_json(LOGDIR/'strong-compatibility.json')
        fixture_result['fixtureRetained']=False
        write_json(LOGDIR/'strong-compatibility.json',fixture_result)
    (LOGDIR/'strong-compatibility.log').write_text(result.stdout,encoding='utf-8')
    print(result.stdout,flush=True)
    result.check_returncode()


def host_update(components=False):
    # Host-only changes reuse the existing native/assets. prepare() and the
    # package verifier check their binding; no native recompilation is needed.
    LOGDIR.mkdir(exist_ok=True);DIST.mkdir(parents=True,exist_ok=True)
    report=validation_report('components-only' if components else 'host-only')
    omitted=['lens-shaders-and-dll-compile']
    if not components:
        omitted.extend(('native carrier and HUD component build','AI runtime preparation'))
    for name in omitted:
        report['checks'][name]=dict(tier='core',status='NOT_RUN',reason='Reused component in '+report['profile']+' build')
    check=lambda name,action: validation_step(report,name,action)
    check('source-preflight-and-settings-projection', verify_sources)
    check('build-round-and-report-fixtures',lambda: run([sys.executable,'-B',ROOT/'tests-495/test_build_release_report.py']))
    check('required-build-tools',find_tools)
    if components:
        check('native frame-wait policy and borrowed-state ABI',lambda: run([
            sys.executable,'-X','utf8','-B',ROOT/'build-tools/test_frame_wait.py']))
        # Recompose the native carrier before HUD's data backfill. A finalized
        # prior image already includes later identity sealing and is not the
        # pre-HUD image expected by the component packager.
        check('native carrier and HUD component build',build_native)
        check('native data binding',bind_native)
        check('AI runtime preparation',build_ai_service)
        check('AI runtime failure and independent-lane regressions',verify_ai_runtime_failures)
        check('AI actual preparation shared mapping',verify_ai_preparation_mapping)
        check('AI preparation failure cleanup',verify_ai_preparation_cleanup)
    check('FPS Low and CPU frame-time offline parsing',lambda: run([
        str(Path(os.environ.get('SystemRoot','C:/Windows'))/'System32/WindowsPowerShell/v1.0/powershell.exe'),
        '-NoProfile','-ExecutionPolicy','Bypass','-File',ROOT/'diagnostics/tests/Test-AIPerformanceFrames.ps1']))
    check('weapon ADS exit before selection and generic holster fire',verify_weapon_switch_r8)
    check('HUD shared coordinates and bounded shader cache',verify_hud_corrective)
    check('host-compile',build_host)
    check('HUD 0/2 component transaction',verify_hud_backend_apply)
    check('strong-compatibility-and-managed-upgrade',verify_strong_compatibility)
    check('audio resource update and transactions',verify_audio_resources)
    check('current-settings-record',verify_current_settings)
    result=check('embedded-content-and-final-package',package_and_verify)
    report['status']='HOST_CHECKS_PASSED'
    result.update(status='COMPONENT_CHECKS_PASSED_GAMEPLAY_PENDING' if components else 'HOST_CHECKS_PASSED_GAMEPLAY_PENDING',
                  gameStarted=False,gameFilesWritten=False,hostStarted=False)
    report_build_result(result,report,'host-update-validation.json')
    write_json(LOGDIR/'validation.json',report)
    write_json(LOGDIR/'host-update-validation.json',report)
    write_json(LOGDIR/'host-update-result.json',result)
    print('HOST UPDATE PASSED: '+result['zip'],flush=True)


def worker(full_validation=False):
    from release_gate import build_start, build_finish
    source_commit = build_start()
    print('Build root:', ROOT, flush=True)
    report = validation_report('full' if full_validation else 'core', checks={
        name: dict(tier='extended', status='NOT_RUN', reason='Not reached' if full_validation else 'Opt in with BUILD.cmd --full-validation')
        for name in EXTENDED_CHECKS})
    write_json(LOGDIR / 'validation.json', report)
    print('VALIDATION PROFILE:', report['profile'], flush=True)
    check = lambda name, action, extended=False: validation_step(report, name, action, extended)
    check('source-preflight-and-settings-projection', verify_sources)
    check('build-round-and-report-fixtures',lambda: run([sys.executable,'-B',ROOT/'tests-495/test_build_release_report.py']))
    for path in EXTENDED_SOURCE_TESTS:
        check(path, lambda path=path: run([sys.executable, '-B', ROOT/path]), extended=True)
    check('required-build-tools', find_tools)
    check('required-python-dependencies', check_dependencies)
    check('R5 audio status presentation regression', lambda: run([sys.executable, '-B', ROOT/'tests-495/test_audio_enhancement.py']))
    check('HUD product log path and startup diagnostic fixtures', verify_hud_source_fixtures)
    check('R8 bounded HUD diagnostic pages and actual Host self-read', lambda: run([
        sys.executable,'-B',ROOT/'build-tools/test_hud_monitor_v3.py','--output',LOGDIR/'hud-monitor-v3']))
    check('exact-baseline', recover_baseline)
    check('profile-tool-compile', build_profile_tools)
    check('lens-shaders-and-dll-compile', build_lens)
    check('native-compile-and-runtime-abi', build_native)
    check('actual-native-settings-projection', bind_native)
    check('HUD shared coordinates and bounded shader cache',verify_hud_corrective)
    check('same-build-ai-service-compile-and-resource-closure',build_ai_service)
    check('rebuild-ai-cluster-return-fixture', build_ai_cluster_fixture)
    check('R5 AI map fallback and rolling-retention regressions', verify_ai_capacity_retention)
    check('R8 AI cumulative counters and failure provenance', verify_ai_runtime_failures)
    check('AI preparation and publisher current shared mapping',verify_ai_preparation_mapping)
    check('AI preparation failure cleanup',verify_ai_preparation_cleanup)
    check('AI consumer versus actual embedded bridge Control', verify_ai_product_seam)
    check('actual-hook-abi', lambda: run([sys.executable, '-B', ROOT/'build-tools/test_495_hook_abi.py']))
    check('actual-bot-wrapper-abi', lambda: run([sys.executable, '-B', ROOT/'tests/bots/test_built_wrapper_abi.py']))
    check('host-compile', build_host)
    check('HUD 0/2 component transaction',verify_hud_backend_apply)
    check('strong-compatibility-and-managed-upgrade',verify_strong_compatibility)
    from feature_relations import check as check_relations
    check('built-feature-relations', lambda: write_json(LOGDIR / 'feature-relations-built.json', check_relations(ROOT, built=True)))
    check('current-settings-record', verify_current_settings)
    check('R8 generic SIDE crosshair source and actual Host settings', verify_default_side_crosshair)
    check('actual-pe-patches-and-hud-transactions', verify_host_content)
    check('staged-write-and-interruption-recovery', verify_staged_write)
    check('sprint-header-regression', lambda: run([sys.executable,'-X','utf8','-B',ROOT/'build-tools/test_495_sprint.py']), extended=True)
    check('weapon-action-dialog-regression', verify_weapon_action_dialog, extended=True)
    check('file-publish-times-regression', verify_file_publish_times, extended=True)
    check('audio-resource-transactions', verify_audio_resources, extended=True)
    result = check('embedded-content-and-final-package', lambda: package_and_verify(source_commit))
    result['sourceCommit'] = build_finish(source_commit)
    report['status'] = ('FULL' if full_validation else 'CORE') + '_CHECKS_PASSED'
    not_run = [name for name, row in report['checks'].items() if row['status'] == 'NOT_RUN']
    result.update(status='COMPILED_' + ('FULL' if full_validation else 'CORE') + '_CHECKS_PASSED_GAMEPLAY_PENDING', extendedValidationNotRun=not_run, requestedGoalComplete=False, implementationComplete=True, proneSprintImplemented=True, proneSprintGameValidated=False, aiDisconnectTargeted=True, completed=datetime.datetime.now(datetime.timezone.utc).isoformat(), gameStarted=False, gameFilesWritten=False, hostStarted=False)
    report_build_result(result,report,'validation.json')
    write_json(LOGDIR / 'validation.json', report)
    write_json(LOGDIR / 'result.json', result)
    print(json.dumps(result, ensure_ascii=False, indent=2), flush=True)


def supervisor(full_validation=False):
    LOGDIR.mkdir(parents=True, exist_ok=True)
    DIST.mkdir(parents=True, exist_ok=True)
    result_path = LOGDIR / 'result.json'
    # Overwrite only this build's generated result; never use a prior success after failure.
    write_json(result_path, dict(status='STARTING', root=str(ROOT), buildRound=BUILD_LABEL,
                                 baseRound=BUILD_ROUND, outputSubdirectory=DIST_NAME))
    write_json(LOGDIR / 'validation.json', validation_report('full' if full_validation else 'core',status='NOT_RUN'))
    with BUILD_LOG.open('w', encoding='utf-8') as log:
        env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUTF8='1')
        process = subprocess.Popen(worker_command(full_validation), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', errors='replace', env=env)
        for line in process.stdout:
            log.write(line)
            log.flush()
            try:
                print(line, end='', flush=True)
            except UnicodeEncodeError:
                print(line.encode('ascii', 'backslashreplace').decode(), end='', flush=True)
        status = process.wait()
    if status:
        write_json(result_path, dict(status='BUILD_FAILED', exitCode=status, buildRound=BUILD_LABEL,
                                     baseRound=BUILD_ROUND, outputSubdirectory=DIST_NAME, log=str(BUILD_LOG),
                                     noGameLaunch=True, noDeployment=True))
    archive = DIST / 'BF2OE_build_diagnostics.zip'
    # Only bounded logs/metadata, never source payloads, stock images or game data.
    with zipfile.ZipFile(archive, 'w', compression=zipfile.ZIP_DEFLATED) as z:
        for path in sorted(LOGDIR.glob('*')):
            if not path.is_file() or path.suffix.lower() not in ['.log', '.json', '.txt']:
                continue
            raw = path.read_bytes()
            if len(raw) > 2 * 1024 * 1024:
                raw = b'[log truncated to last 2 MiB]\n' + raw[-2 * 1024 * 1024:]
            z.writestr(path.name, raw)
    print('\n' + ('BUILD FAILED. See build-logs/build.log.' if status else ('BUILD SUCCEEDED. Full developer checks passed; Host Main/game not run.' if full_validation else 'BUILD SUCCEEDED. Core checks passed; extended checks NOT_RUN (use --full-validation). Host Main/game not run.')))
    print('Diagnostic ZIP:', archive)
    print('No game files were changed or game processes started.')
    return status


if __name__ == '__main__':
    try:
        if len(sys.argv) == 3 and sys.argv[1] == '--stage':
            stage(sys.argv[2])
        elif sys.argv[1:] == ['--describe-output']:
            print(json.dumps(dict(mode='READ_ONLY_OUTPUT_DESCRIPTION', root=str(ROOT), output=str(DIST.resolve()),
                                  outputSubdirectory=DIST_NAME, buildRound=BUILD_LABEL, baseRound=BUILD_ROUND,
                                  requestedEnvironment=requested_dist, python=sys.executable), ensure_ascii=True, indent=2))
        elif sys.argv[1:] == ['--host-only']:
            host_update()
        elif sys.argv[1:] == ['--components-only']:
            host_update(components=True)
        else:
            mode, full_validation = build_arguments(sys.argv[1:])
            if mode == 'worker':
                worker(full_validation)
            else:
                sys.exit(supervisor(full_validation))
    except Exception:
        record_startup_failure()
        traceback.print_exc()
        sys.exit(1)
