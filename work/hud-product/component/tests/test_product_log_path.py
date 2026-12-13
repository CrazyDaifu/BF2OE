#!/usr/bin/env python3
"""Compile and run the production log-path helper against an isolated Windows fixture."""
from pathlib import Path
import importlib.util
import os
import subprocess
import sys
import tempfile

component = Path(__file__).resolve().parents[1]
workspace = component.parents[2]
build_logs = workspace / 'build-logs'
source = component / 'tests' / 'product_log_path_test.cpp'
if not build_logs.is_dir():
    raise RuntimeError('Project build-logs directory is required for auto-cleaned path fixtures.')

if os.name != 'nt':
    raise RuntimeError('This fixture exercises the Windows CreateDirectoryW behavior and must run on Windows.')

compiler = os.environ.get('BF2OE_CL') or os.environ.get('CL')
if not compiler:
    build_module = workspace / 'build-tools' / 'build.py'
    spec = importlib.util.spec_from_file_location('bf2oe_build_tools', build_module)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    compiler = module.find_tools()['cl.exe']

with tempfile.TemporaryDirectory(prefix='hud-product-log-path-', dir=build_logs) as temporary:
    scratch = Path(temporary)
    fixture = scratch / '发布目录 中文 空格'
    hud_dir = fixture / 'BF2OE' / 'bin' / 'hud'
    hud_dir.mkdir(parents=True)
    (hud_dir / 'HudCorrectiveLoader.exe').write_bytes(b'isolated path fixture')
    executable = scratch / 'product_log_path_test.exe'
    subprocess.run([
        compiler, '/nologo', '/std:c++17', '/MT', '/EHsc', '/W4',
        '/Fe:' + str(executable), '/I' + str(component / 'src'), str(source)
    ], cwd=str(scratch), check=True)
    subprocess.run([str(executable), str(fixture)], cwd=str(scratch), check=True)

print('PASS product log path fixture. Temporary directory was automatically removed.')
