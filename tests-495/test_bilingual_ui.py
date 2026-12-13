"""Exercise the localized WinForms host in an isolated DLL, without linking an EXE.

Usage: python -X utf8 -B tests-495/test_bilingual_ui.py <prepared R166 tree> <read-only BF2.exe>
The prepared tree provides ignored build inputs; the tested C# source is always this tree.
The supplied game file is inspected only. No apply/restore operation is performed.
"""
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


def compile_library(output, prepared):
    output = Path(output).resolve()
    if output.suffix.lower() != '.dll' or not output.is_relative_to((ROOT / 'temp').resolve()):
        raise ValueError('The verification compiler may only write a DLL under this worktree temp directory.')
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


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    prepared, game = map(lambda p: Path(p).resolve(strict=True), sys.argv[1:])
    if game.name.lower() != 'bf2.exe':
        raise SystemExit('A read-only BF2.exe path is required.')
    temp_root = ROOT / 'temp'
    temp_root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bilingual-ui-', dir=temp_root) as tmp:
        folder = Path(tmp)
        dll = folder / 'BilingualVerification.dll'
        compile_library(dll, prepared)
        def q(path):
            return "'" + str(path).replace("'", "''") + "'"
        script = f"""
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',{q(folder / 'language.txt')})
        $null=[Reflection.Assembly]::LoadFrom({q(dll)})
        try {{ [BF2Patcher.BilingualUiTests]::Run({q(game)}); }}
        catch {{ [Console]::Error.WriteLine($_.Exception.ToString()); exit 1 }}
        """
        encoded = base64.b64encode(script.encode('utf-16-le')).decode('ascii')
        ps = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
        subprocess.run([str(ps), '-NoProfile', '-NonInteractive', '-Sta', '-EncodedCommand', encoded], cwd=folder, check=True, timeout=90)
        persisted = f"""
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',{q(folder / 'language.txt')})
        $null=[Reflection.Assembly]::LoadFrom({q(dll)})
        try {{ [BF2Patcher.BilingualUiTests]::CheckPersisted(); }}
        catch {{ [Console]::Error.WriteLine($_.Exception.ToString()); exit 1 }}
        """
        encoded = base64.b64encode(persisted.encode('utf-16-le')).decode('ascii')
        subprocess.run([str(ps), '-NoProfile', '-NonInteractive', '-Sta', '-EncodedCommand', encoded], cwd=folder, check=True, timeout=30)


if __name__ == '__main__':
    main()
