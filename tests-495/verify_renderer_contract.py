"""Replay supplied RendDX9 images as non-executable data against the production readers."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

import pefile

from test_default_side_crosshair import vc_environment


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for role in ('stock', 'redux', 'vulkan'):
        parser.add_argument('--' + role, type=Path, required=True, help='RendDX9.dll for ' + role)
    parser.add_argument('--r6', type=Path, help='Optional R6 RendDX9.dll')
    parser.add_argument('--provider', type=Path, help='Vulkan d3d9.dll with V1 callback support')
    parser.add_argument('--temp', type=Path, default=Path(__file__).resolve().parents[1] / 'temp')
    args = parser.parse_args()
    args.temp.mkdir(parents=True, exist_ok=True)
    if args.provider:
        with pefile.PE(str(args.provider), fast_load=True) as pe:
            pe.parse_data_directories(directories=[0])
            symbols = getattr(getattr(pe, 'DIRECTORY_ENTRY_EXPORT', None), 'symbols', ())
            if not any(s.name == b'ShaderReduxRegisterRenderCallbackV1' and not s.forwarder for s in symbols):
                raise ValueError('No local ShaderReduxRegisterRenderCallbackV1 export')
            print('V1 provider export found (registration not executed)')
    with tempfile.TemporaryDirectory(dir=args.temp.resolve()) as td:
        folder = Path(td)
        images = [('stock', args.stock), ('redux', args.redux), ('v1', args.vulkan)]
        if args.r6:
            images.append(('legacy', args.r6))
        for name, path in images:
            raw = path.read_bytes()
            print(name, hashlib.sha256(raw).hexdigest(), flush=True)
            for i, addr in enumerate([0x31000000, 0x42000000]):
                with pefile.PE(data=raw, fast_load=True) as pe:
                    if pe.FILE_HEADER.Machine != 0x14c or pe.OPTIONAL_HEADER.SizeOfImage > 0x40000000:
                        raise ValueError('Fixture requires a PE32 renderer within the x86 image bounds')
                    pe.parse_data_directories(directories=[5])
                    pe.relocate_image(addr)
                    size = pe.OPTIONAL_HEADER.SizeOfImage
                    with (folder / (name + str(i))).open('wb') as out:
                        out.write(size.to_bytes(4, 'little'))
                        out.write(pe.get_memory_mapped_image(max_virtual_address=size)[:size])
        env, cl = vc_environment()
        env.update(TMP=td, TEMP=td)
        source = Path(__file__).resolve().with_name('renderer_contract_fixture.cpp')
        subprocess.run([cl, '/nologo', '/LD', '/std:c++17', '/MT', '/O2', '/EHsc', str(source),
                        '/Fe:check.dll', '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       env=env, cwd=folder, check=True)
        runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
        result = subprocess.run([runner, str(folder / 'check.dll') + ',Run'], cwd=folder, timeout=30)
        for name in ('out', 'errors') if result.returncode or not (folder / 'done').exists() else ('out',):
            if (folder / name).exists():
                print((folder / name).read_text(errors='replace'))
        if result.returncode or not (folder / 'done').exists():
            raise RuntimeError('Renderer contract fixture failed')


if __name__ == '__main__':
    main()
