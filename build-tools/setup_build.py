"""Prepare a local Windows build environment without downloading packages."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    args = sys.argv[1:]
    if args == ['--help']:
        print('SETUP_AND_BUILD.cmd ["BF2 installation folder" | --setup-only]')
        return
    if len(args) > 1:
        raise ValueError('Quote the game directory as a single argument.')
    if sys.version_info[:3] != (3, 14, 3) or sys.maxsize < 2**32 or sys.platform != 'win32':
        raise ValueError('Select Python 3.14.3 x64 for Windows with BF2OE_PYTHON.')
    setup_only = args == ['--setup-only']
    if not setup_only:
        raw = args[0] if args else input('Original BF2 folder (containing BF2.exe): ')
        game = Path(raw.strip().strip('"')).resolve()
        if not raw.strip() or not (game / 'BF2.exe').is_file() or ROOT.is_relative_to(game):
            raise ValueError('Check the BF2 folder and keep the project outside it.')
    env = ROOT / '.venv'
    python = env / 'Scripts/python.exe'
    if not python.is_file():
        subprocess.run([sys.executable, '-m', 'venv', env], check=True)
    cmd = [str(python), '-X', 'utf8', '-B']
    subprocess.run(cmd + ['-c', 'import sys; sys.exit(sys.version_info[:3] != (3,14,3) or sys.maxsize < 2**32)'], check=True)
    subprocess.run(cmd + ['-m', 'pip', '--isolated', 'install', '--no-index', '--no-cache-dir',
                           '--find-links', ROOT / 'build-tools/wheels', '-r', ROOT / 'requirements-build.txt'], check=True)
    subprocess.run(cmd + ['-c', 'import capstone, pefile, unicorn'], check=True)
    if not setup_only:
        subprocess.run(cmd + [ROOT / 'build-tools/prepare_inputs.py', '--game-root', game], check=True)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, EOFError, subprocess.CalledProcessError) as exc:
        sys.exit('Setup failed: ' + str(exc))
