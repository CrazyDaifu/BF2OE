#!/usr/bin/env python3
"""Run the production profile checker against sound, direct BAF and graph fixtures in a DLL."""
from pathlib import Path
import os
import runpy
import struct
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'build-tools'
WRAPPER = r'''
#define wmain ProfileCheckMain
#include "profile_check.cpp"
#undef wmain

extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int) {
    FILE* output = nullptr;
    if (_wfreopen_s(&output, L"result.txt", L"wb", stdout)) return;
    wchar_t program[] = L"ProfileCheck";
    wchar_t profile[] = L"Weapon/BF2OE/Weapon.ini";
    wchar_t graph[] = L"Weapon/AnimationSystem1p.inc";
    const bool hasGraph = GetFileAttributesW(graph) != INVALID_FILE_ATTRIBUTES;
    wchar_t* arguments[] = {program, profile, hasGraph ? graph : nullptr, nullptr};
    printf("\n[FIXTURE EXIT] %d\n", ProfileCheckMain(hasGraph ? 3 : 2, arguments));
    fclose(output);
}
'''


def run_sound_cases(work, dll):
    runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
    profile = work / 'Weapon' / 'BF2OE' / 'Weapon.ini'
    tweak = profile.parent.parent / 'Weapon.tweak'
    sound_dir = tweak.parent / 'sounds'
    sound_dir.mkdir(parents=True)
    profile.parent.mkdir()
    profile.write_text('Candidate.inspect.1 ac_check\nSound.inspect.1 S_Weapon_Inspect\n', encoding='utf-8')
    output = work / 'result.txt'
    virtual = 'objects/weapons/handheld/weapon/sounds/'
    declaration = ('ObjectTemplate.create GenericFireArm Weapon\n'
                   'ObjectTemplate.create Sound S_Weapon_Inspect\n')

    def check(source, expected, forbidden=(), exit_code=0):
        if source is not None:
            tweak.write_text(source, encoding='utf-8')
        if output.exists():
            output.unlink()
        subprocess.run([str(runner), f'{dll},Run'], cwd=work, check=True, timeout=15)
        report = output.read_text(encoding='utf-8')
        assert f'[FIXTURE EXIT] {exit_code}' in report, report
        for text in expected:
            assert text in report, report
        for text in forbidden:
            assert text not in report, report

    found = '[SOUND SAMPLE FOUND IN EXTRACTED TREE]'
    missing = '[SOUND SAMPLE MISSING OR EMPTY IN EXTRACTED TREE]'
    unsampled = '[SOUND SAMPLE UNVERIFIED]'
    check(None, ['[SOUND TEMPLATE UNVERIFIED]'])
    (sound_dir / 'clip one.wav').write_bytes(b'fixture')
    (sound_dir / 'Empty.ogg').touch()
    check(declaration + f'ObjectTemplate.soundFilename "{virtual}clip one.wav"\n',
          [found, 'clip one.wav'], [missing, unsampled])
    check(declaration + f'ObjectTemplate.soundFilename "{virtual}Missing.ogg"\n',
          [missing, 'Missing.ogg'], [found])
    check(declaration + f'ObjectTemplate.soundFilename "{virtual}Empty.ogg"\n',
          [missing, 'Empty.ogg'], [found])
    check(declaration + 'ObjectTemplate.soundFilename "objects/common/sounds/borrowed.wav"\n',
          [unsampled, 'borrowed.wav'], [missing])
    check(declaration + f'ObjectTemplate.soundFilename "{virtual}../Borrowed.wav"\n',
          [unsampled], [missing, found])
    check(declaration + 'if v_arg1\n' + f'ObjectTemplate.soundFilename "{virtual}Optional.wav"\nendif\n',
          [unsampled, 'conditional definitions'], [missing, found])
    check('beginRem\n' + declaration + '\nendRem\n',
          ['[SOUND TEMPLATE NOT IN PAIRED TWEAK]'], ['[SOUND TEMPLATE IN TWEAK]'])
    check(declaration.replace('ObjectTemplate.create Sound', 'ObjectTemplate.activeSafe Sound') +
          f'ObjectTemplate.soundFilename "{virtual}clip one.wav"\n', [found], [missing])
    check(declaration + 'include shared.con\n' + f'ObjectTemplate.soundFilename "{virtual}Optional.wav"\n',
          [unsampled], [missing, found])
    profile.write_text('Sound.deploy.1 S_Weapon_Inspect\nSound.deploy.first S_Weapon_Inspect\n'
                       'Action.aim.side.in side_enter\nAction.optic.hip.toBase flip_open\n'
                       'Action.optic.hip.toAlt flip_close\nSound.optic.hip.toAlt S_Weapon_Inspect\n', encoding='utf-8')
    check(declaration + f'ObjectTemplate.soundFilename "{virtual}clip one.wav"\n',
          [found, '[AUTHORED OPTIC PROFILE]'], ['[REGISTRATION MISSING]'])
    profile.write_text('Sound.deploy.2 S_Weapon_Inspect\n', encoding='utf-8')
    check(None, ['[REGISTRATION MISSING]', 'Sound.deploy.2 needs'], exit_code=1)
    profile.write_text('Sound.optic.hip.toBase S_Weapon_Inspect\n', encoding='utf-8')
    check(None, ['[REGISTRATION MISSING]', 'Optic sounds need'], exit_code=1)
    print('PASS 13 offline sound cases (assets, incomplete sources and generic sound capability)')


def run_direct_baf_cases(work, dll):
    runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
    weapon = work / 'Weapon'
    profile = weapon / 'BF2OE/Weapon.ini'
    profile.write_text('Candidate.inspect.1 first.baf\n', encoding='utf-8')
    (weapon / 'Weapon.tweak').write_text('ObjectTemplate.create GenericFireArm Weapon\n', encoding='utf-8')
    path = weapon / 'Animations/1p/first.baf'
    path.parent.mkdir(parents=True)
    valid = struct.pack('<IHHIBH', 4, 1, 69, 1, 14, 14) + struct.pack('<HHH', 2, 0x201, 0)*7
    cases = (
        (None, 'BAF NOT FOUND / 未找到 BAF', 1),
        (valid, 'BAF DATA VALID / BAF 数据有效', 0),
        (b'', 'BAF INVALID DATA / BAF 结构或骨号无效', 1),
        (b'x', 'BAF INVALID DATA / BAF 结构或骨号无效', 1),
        (valid[:-1], 'BAF INVALID DATA / BAF 结构或骨号无效', 1),
        (valid[:6] + struct.pack('<H', 70) + valid[8:], 'BAF INVALID DATA / BAF 结构或骨号无效', 1),
        (bytes(4*1024*1024 + 1), 'BAF UNREADABLE OR OVER 4 MiB / BAF 无法读取或超过 4 MiB', 1),
    )
    output = work / 'result.txt'
    for data, status, exit_code in cases:
        if data is not None:
            path.write_bytes(data)
        output.unlink(missing_ok=True)
        subprocess.run([str(runner), f'{dll},Run'], cwd=work, check=True, timeout=15)
        report = output.read_text(encoding='utf-8')
        assert f'[{status}] Candidate.inspect.1' in report, report
        assert f'[FIXTURE EXIT] {exit_code}' in report, report
    print(f'PASS {len(cases)} offline direct BAF cases')


def run_graph_cases(work, dll):
    runner = Path(os.environ['WINDIR']) / 'SysWOW64/rundll32.exe'
    weapon = work / 'Weapon'
    (weapon / 'BF2OE/Weapon.ini').write_text(
        'Candidate.inspect.1 "Inspect Clip"\nAction.deploy.first "First Trigger"\n',
        encoding='utf-8',
    )
    graph = weapon / 'AnimationSystem1p.inc'
    bundle = 'AnimationSystem.createBundle "Inspect Clip"\n'
    trigger = 'AnimationSystem.createTrigger Trigger "First Trigger"\n'
    typed_trigger = 'AnimationSystem.createFloatTrigger "First Trigger"\n'
    unresolved = '[REFERENCE UNRESOLVED]'
    cases = (
        (bundle + trigger, 0, '[REFERENCE INVENTORY PASS]'),
        ('\ufeffbeginRem\n' + bundle + 'endRem\n' + trigger, 1,
         f'{unresolved} Candidate.inspect.1 = Inspect Clip; expected bundle declaration'),
        (bundle + 'beginRem\n' + trigger + 'endRem\n', 1,
         f'{unresolved} Action.deploy.first = First Trigger; expected trigger declaration'),
        ('\tBEGINREM\nbeginRem\n' + bundle + 'endRem\n' + bundle + '\tENDREM\n' + trigger, 1,
         f'{unresolved} Candidate.inspect.1 = Inspect Clip; expected bundle declaration'),
        ('beginRem\n' + bundle + trigger + 'endRem\n' + bundle + typed_trigger, 0,
         '[REFERENCE INVENTORY PASS]'),
        ('beginRem\r\n"free text without a closing quote\r\nendRem\r\n' + bundle + trigger, 0,
         '[REFERENCE INVENTORY PASS]'),
    )
    output = work / 'result.txt'
    for source, exit_code, token in cases:
        graph.write_text(source, encoding='utf-8')
        output.unlink(missing_ok=True)
        subprocess.run([str(runner), f'{dll},Run'], cwd=work, check=True, timeout=15)
        report = output.read_text(encoding='utf-8')
        assert token in report and f'[FIXTURE EXIT] {exit_code}' in report, report
    print(f'PASS {len(cases)} offline graph reference cases')


def main():
    if sys.platform != 'win32':
        raise SystemExit('This DLL fixture requires Windows.')
    sys.path.insert(0, str(TOOLS))
    runpy.run_path(str(TOOLS / 'build.py'))['find_tools']()
    temp = (ROOT.parents[3] if ROOT.parent.name == 'BF2OE-5.2.0' else ROOT) / 'temp'
    temp.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bf2oe-profile-sound-', dir=temp) as tmp:
        work = Path(tmp)
        wrapper = work / 'fixture.cpp'
        wrapper.write_text(WRAPPER, encoding='utf-8')
        dll = work / 'fixture.dll'
        subprocess.run(['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/std:c++17', '/EHsc', '/utf-8',
                        '/I' + str(TOOLS), '/Fe' + str(dll), str(wrapper), '/link', '/machine:x86',
                        '/NOIMPLIB', '/EXPORT:Run=_Run@16'], cwd=work, check=True, timeout=60)
        run_sound_cases(work, dll)
        run_direct_baf_cases(work, dll)
        run_graph_cases(work, dll)


if __name__ == '__main__':
    main()
