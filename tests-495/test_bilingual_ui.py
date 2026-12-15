"""Exercise the localized WinForms host in an isolated DLL, without linking an EXE.

Usage: python -X utf8 -B tests-495/test_bilingual_ui.py [--temp-root PATH] <prepared tree> <read-only BF2.exe>
The prepared tree provides ignored build inputs; the tested C# source is always this tree.
The supplied game file is inspected only. No apply/restore operation is performed.
"""
import argparse
import base64
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'


def compile_library(output, prepared, temp_root=ROOT / 'temp'):
    output = Path(output).resolve()
    if output.suffix.lower() != '.dll' or not output.is_relative_to(Path(temp_root).resolve()):
        raise ValueError('The verification compiler may only write a DLL under the fixture temp directory.')
    spec = importlib.util.spec_from_file_location('host_build_for_bilingual_fixture', HOST / 'build_current.py')
    build = importlib.util.module_from_spec(spec)
    sys.path.insert(0, str(HOST))
    try:
        spec.loader.exec_module(build)
        commands = []
        with mock.patch.object(build, 'prepare', lambda: None), mock.patch.object(build.subprocess, 'run', lambda args, **_: commands.append(args)):
            build.build()
    finally:
        sys.path.remove(str(HOST))
    args, = [command for command in commands if '/target:winexe' in command]
    args = [a for a in args if not a.lower().startswith(('/out:', '/target:', '/main:', '/win32manifest:', '/win32icon:'))]
    args[1:1] = ['/target:library', '/define:VERIFICATION', '/out:' + str(output)]
    if [a.lower() for a in args if a.lower().startswith('/target:')] != ['/target:library']:
        raise ValueError('Verification must not link an executable.')
    # Generated sources and resources are private build inputs. Reuse the existing
    # prepared tree without copying or modifying it, only if absent here.
    for i, arg in enumerate(args):
        prefix, sep, tail = arg.partition(':')
        if sep and prefix.lower() == '/resource':
            path, comma, name = tail.partition(',')
            if not Path(path).is_file():
                relative = Path(path).relative_to(ROOT)
                args[i] = prefix + ':' + str(prepared / relative) + comma + name
        elif arg.lower().endswith('.cs') and not Path(arg).is_file():
            args[i] = str(prepared / Path(arg).relative_to(ROOT))
    args.append(str(ROOT / 'tests-495/BilingualUiTests.cs'))
    subprocess.run(args, cwd=output.parent, check=True)


def ps_value(value):
    return "'" + str(value).replace("'", "''") + "'"


def run_fixture(dll, preference, call):
    script = f"""
    $ErrorActionPreference='Stop'
    [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
    [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',{ps_value(preference)})
    $null=[Reflection.Assembly]::LoadFrom({ps_value(dll)})
    try {{ {call} }}
    catch {{ [Console]::Error.WriteLine($_.Exception.ToString()); exit 1 }}
    """
    encoded = base64.b64encode(script.encode('utf-16-le')).decode('ascii')
    ps = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
    subprocess.run([str(ps), '-NoProfile', '-NonInteractive', '-Sta', '-EncodedCommand', encoded],
                   cwd=dll.parent, check=True, timeout=90)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('prepared', type=Path)
    parser.add_argument('game', type=Path)
    parser.add_argument('--temp-root', type=Path, default=ROOT / 'temp')
    options = parser.parse_args()
    prepared, game = (path.resolve(strict=True) for path in (options.prepared, options.game))
    if game.name.lower() != 'bf2.exe':
        raise SystemExit('A read-only BF2.exe path is required.')
    temp_root = options.temp_root.resolve()
    temp_root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bilingual-ui-', dir=temp_root) as tmp:
        folder = Path(tmp)
        dll = folder / 'BilingualVerification.dll'
        compile_library(dll, prepared, temp_root)
        preference = folder / 'language.txt'
        saved_english = folder / 'language-english.txt'
        invalid = folder / 'language-invalid.txt'
        invalid.write_text('unknown', encoding='ascii')
        run_fixture(dll, preference,
                    f'[BF2Patcher.BilingualUiTests]::Run({ps_value(game)}, {ps_value(saved_english)})')
        for path, english, label in (
            (saved_english, '$true', 'English preference survives a fresh process'),
            (preference, '$false', 'Chinese preference survives a fresh process'),
            (invalid, '$false', 'Invalid preference defaults to Chinese in a fresh process'),
        ):
            run_fixture(dll, path,
                        f'[BF2Patcher.BilingualUiTests]::CheckPersisted({english}, {ps_value(label)})')


if __name__ == '__main__':
    main()
