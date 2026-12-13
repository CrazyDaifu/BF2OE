"""Compile an owned DLL fixture from the current managed sources and prepared resources."""
from pathlib import Path
import importlib.util
import subprocess
import sys
from unittest import mock


ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'


def compile_host_fixture(output, *fixtures):
    output = Path(output).resolve()
    if output.suffix.lower() != '.dll':
        raise ValueError('This fixture compiler only writes a DLL.')
    spec = importlib.util.spec_from_file_location('host_build_for_fixture', HOST / 'build_current.py')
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
    args = [arg for arg in args if not arg.lower().startswith(('/out:', '/target:', '/main:', '/win32manifest:', '/win32icon:'))]
    args[1:1] = ['/target:library', '/define:VERIFICATION', '/out:' + str(output)]
    args.extend(str(Path(fixture).resolve()) for fixture in fixtures)
    return subprocess.run(args, cwd=output.parent).returncode


if __name__ == '__main__':
    sys.exit(compile_host_fixture(*sys.argv[1:]))
