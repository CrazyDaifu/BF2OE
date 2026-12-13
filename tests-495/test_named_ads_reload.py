"""Named reload admission against the production helpers and a synthetic B420 list."""
from pathlib import Path
import os
import runpy
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'


def section(source, begin, end):
    start = source.index(begin)
    return source[start:source.index(end, start)]


def main():
    sys.path.insert(0, str(ROOT / 'build-tools'))
    try:
        build = runpy.run_path(str(ROOT / 'build-tools/build.py'))
    finally:
        sys.path.pop(0)
    build['find_tools']()
    reload = (CORE / 'ModernReload.h').read_text(encoding='utf-8')
    root = (CORE / 'NativeRootReloadPolicy.h').read_text(encoding='utf-8')
    binding = (CORE / 'AdsReloadBinding.h').read_text(encoding='utf-8')
    fixture = Path(__file__).with_name('named_ads_reload_fixture.cpp.in').read_text(encoding='utf-8')
    for marker, source, begin, end in (
        ('@@ADS_ENABLED@@', binding, 'static bool AdsReloadEnabledFor(', 'static void AdsReloadBindInput('),
        ('@@PATH@@', reload, 'struct ReloadPathNative', 'static void* reload_ammo('),
        ('@@RECEIPT@@', reload, 'struct ReloadTicketNative', 'static bool McxReloadSelection'),
        ('@@MEMBERSHIP@@', root, 'static bool RootPlayedMember(', 'static bool RootDispatch('),
        ('@@START@@', reload, 'extern "C" void __fastcall ModernReloadStart(', 'static bool ModernReloadContextLive('),
        ('@@VISUAL@@', reload, 'static bool ModernReloadContextLive(', '// This protects only'),
        ('@@CONSUMERS@@', reload, 'extern "C" void __fastcall ModernReloadBlend(', '// Only an accepted local'),
        ('@@ADS_EXIT@@', reload, 'static void ModernReloadAdsUpdate(', '// DefaultZoomComp reload notification'),
    ):
        assert fixture.count(marker) == 1
        fixture = fixture.replace(marker, section(source, begin, end))
    scratch = ROOT / 'temp'
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='named-ads-reload-', dir=scratch) as tmp:
        tmp = Path(tmp)
        cpp = tmp / 'fixture.cpp'
        dll = tmp / 'fixture.dll'
        cpp.write_text(fixture, encoding='utf-8')
        subprocess.run(['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/std:c++14', '/utf-8',
                        '/I'+str(CORE), '/Fe'+str(dll), str(cpp),
                        '/link', '/machine:x86', '/NOIMPLIB', '/EXPORT:Run=_Run@16'],
                       cwd=tmp, check=True, timeout=60)
        windows = Path(os.environ['WINDIR'])
        runner = windows / 'SysWOW64/rundll32.exe'
        if not runner.is_file():
            runner = windows / 'System32/rundll32.exe'
        result = subprocess.run([str(runner), f'{dll},Run'], cwd=tmp, timeout=30)
        report = (tmp / 'fixture-result.txt').read_text().strip()
        print(report)
        result.check_returncode()
        assert report.startswith('Named reload production checks=')


if __name__ == '__main__':
    main()
