"""FB-02 source contract + camera-spring clamp helper fixture (no game run)."""
from pathlib import Path
import gzip
import os
import runpy
import struct
import subprocess
import sys
import tempfile
import unittest
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_PROT_ALL, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP,
    UC_X86_REG_EIP, UC_X86_REG_EFLAGS, UC_X86_REG_CS, UC_X86_REG_DS,
    UC_X86_REG_ES, UC_X86_REG_SS, UC_X86_REG_FS, UC_X86_REG_GDTR,
)

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'work/native'
AMPLITUDE = NATIVE / 'action_core/PlayerSpringAmplitude.h'


class AmplitudeSource(unittest.TestCase):
    def test_shared_hook_is_wired_without_a_feature_gate(self):
        runtime = (NATIVE / 'runtime.cpp').read_text(encoding='utf-8-sig')
        assemble = (NATIVE / 'assemble.py').read_text(encoding='utf-8-sig')
        payload = (NATIVE / 'payload.def').read_text(encoding='utf-8-sig')
        header = AMPLITUDE.read_text(encoding='utf-8-sig')
        self.assertIn('#include "action_core/PlayerSpringAmplitude.h"', runtime)
        self.assertIn('SoldierSpringZoomClampHook', payload)
        self.assertIn('va=0x61dcec', assemble)
        self.assertIn("assert data[slot:slot+6]==bytes.fromhex('d945ccd85dec')", assemble)
        self.assertIn("symbols['SoldierSpringZoomClampHook']-va-5", assemble)
        # No conditional group/config field: this is a shared amplitude fix and
        # applies to N-03a, native and hybrid multi-level paths alike.
        self.assertNotIn("Group='weapon-spring-amplitude'", assemble)
        self.assertIn('extern "C" __declspec(naked) void SoldierSpringZoomClampHook()', header)
        self.assertIn('extern "C" void __cdecl SoldierSpringZoomFovClamp(', header)
        for marker in ('!(firstAds>0.0f)', '!(hip>firstAds)', 'a==a&&a<firstAds',
                       'fld dword ptr [ebp-0x34]', 'fcomp dword ptr [ebp-0x14]',
                       'lea eax,[eax+021dcf2h]', 'xchg eax,[esp]'):
            self.assertIn(marker, header)

    def test_stock_bytes_at_patch_site(self):
        stock = gzip.decompress((ROOT / 'work/inputs/stock-bf2-150.gz').read_bytes())
        offset = pefile.PE(data=stock).get_offset_from_rva(0x61dcec - 0x400000)
        self.assertEqual(stock[offset:offset + 6], bytes.fromhex('d945ccd85dec'))
        # The displaced instructions are a pair of x87 loads/compares followed
        # by fnstsw at 0x61dcf2; the hook resumes exactly there.
        self.assertEqual(stock[offset + 6:offset + 8], bytes.fromhex('dfe0'))


@unittest.skipUnless(os.name == 'nt', 'Windows x86 fixture')
class AmplitudeHelperFixture(unittest.TestCase):
    def test_clamp_boundaries_and_amplitude_equality(self):
        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        fixture = Path(__file__).with_name('r188s3_amplitude_fixture.cpp')
        with tempfile.TemporaryDirectory(prefix='r188s3-amplitude-') as tmp:
            scratch = Path(tmp)
            exe = scratch / 'fixture.exe'
            result = subprocess.run(
                ['cl.exe', '/nologo', '/O2', '/MT', '/EHsc', '/std:c++14', '/utf-8',
                 '/I' + str(NATIVE / 'action_core'), str(fixture), '/Fe' + str(exe)],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=90)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            run = subprocess.run([str(exe)], cwd=scratch, capture_output=True, text=True,
                                 timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn('failure=', run.stdout)
            self.assertTrue(run.stdout.strip().endswith('failure='), run.stdout)
            count = int(run.stdout.strip().split('checks=')[1].split()[0])
            self.assertGreater(count, 15)

    def test_naked_hook_executes_with_original_frame_and_jumps_back(self):
        """Emulate the compiled production hook, not a reimplementation."""
        tools = ROOT / 'build-tools'
        sys.path.insert(0, str(tools))
        try:
            build = runpy.run_path(str(tools / 'build.py'))
            build['find_tools']()
        finally:
            sys.path.pop(0)
        fixture = Path(__file__).with_name('r188s3_amplitude_hook_fixture.cpp')
        with tempfile.TemporaryDirectory(prefix='r188s3-hook-') as tmp:
            scratch = Path(tmp)
            dll = scratch / 'hook.dll'
            result = subprocess.run(
                ['cl.exe', '/nologo', '/LD', '/O2', '/MT', '/EHsc', '/GS-', '/GR-',
                 '/W4', '/std:c++14', '/I' + str(NATIVE / 'action_core'), str(fixture),
                 '/Fe' + str(dll), '/link', '/machine:x86', '/NOIMPLIB',
                 '/EXPORT:SoldierSpringZoomClampHook', '/EXPORT:SoldierSpringZoomFovClamp'],
                cwd=scratch, capture_output=True, text=True, errors='replace', timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertTrue(dll.is_file())
            pe = pefile.PE(data=dll.read_bytes())
            exports = {e.name.decode(): pe.OPTIONAL_HEADER.ImageBase + e.address
                       for e in pe.DIRECTORY_ENTRY_EXPORT.symbols}
            hook = exports['SoldierSpringZoomClampHook']
            for a, b, c, expected in (
                (0.25, 0.5, 1.0, 0.5), (0.125, 0.5, 1.0, 0.5), (0.02, 0.5, 1.0, 0.5),
                (1.0, 0.5, 1.0, 1.0), (0.5, 0.5, 1.0, 0.5), (0.75, 0.5, 1.0, 0.75),
                (0.25, -1.0, 1.0, 0.25), (0.25, 0.5, 0.4, 0.25),
            ):
                observed, regs_ok, frame_ok, reached = self._emulate_hook(pe, hook, a, b, c)
                self.assertTrue(reached, (a, b, c, 'did not reach 0x61dcf2'))
                b32 = struct.unpack('<f', struct.pack('<f', b))[0]
                c32 = struct.unpack('<f', struct.pack('<f', c))[0]
                self.assertEqual(observed[0], expected, (a, b, c, observed))
                self.assertEqual(observed[1], b32, (a, b, c, observed))
                self.assertEqual(observed[2], c32, (a, b, c, observed))
                self.assertTrue(regs_ok, (a, b, c, 'GPR/EFLAGS/ESP not preserved', regs_ok))
                self.assertTrue(frame_ok, (a, b, c, 'B/C outside frame changed'))

    def _emulate_hook(self, pe, hook, a, b, c):
        base = pe.OPTIONAL_HEADER.ImageBase
        image = (pe.OPTIONAL_HEADER.SizeOfImage + 0xfff) & ~0xfff
        u = Uc(UC_ARCH_X86, UC_MODE_32)
        u.mem_map(base, image, UC_PROT_ALL)
        for section in pe.sections:
            u.mem_write(base + section.VirtualAddress, section.get_data())
        def desc(at, limit, access, flags):
            d = limit & 0xffff
            d |= (at & 0xffffff) << 16
            d |= (access & 0xff) << 40
            d |= ((limit >> 16) & 0xf) << 48
            d |= (flags & 0xf) << 52
            d |= ((at >> 24) & 0xff) << 56
            return struct.pack('<Q', d)
        gdt = 0x30002000
        fs_base = 0x30000000
        peb = fs_base + 0x1000
        u.mem_map(gdt, 0x1000, UC_PROT_ALL)
        u.mem_map(fs_base, 0x2000, UC_PROT_ALL)
        u.mem_write(fs_base + 0x30, struct.pack('<I', peb))
        u.mem_write(peb + 8, struct.pack('<I', 0x400000))
        u.mem_write(gdt, b'\0' * 8 + desc(0, 0xfffff, 0x9a, 0xc) +
                    desc(0, 0xfffff, 0x92, 0xc) + desc(fs_base, 0xfffff, 0x92, 0xc))
        u.reg_write(UC_X86_REG_GDTR, (0, gdt, 0x1f, 0))
        for reg, selector in ((UC_X86_REG_CS, 0x08), (UC_X86_REG_DS, 0x10),
                              (UC_X86_REG_ES, 0x10), (UC_X86_REG_SS, 0x10),
                              (UC_X86_REG_FS, 0x18)):
            u.reg_write(reg, selector)
        stack = 0x20000000
        u.mem_map(stack, 0x20000, UC_PROT_ALL)
        ebp = stack + 0x10000
        esp = ebp - 0x400
        u.reg_write(UC_X86_REG_EBP, ebp)
        u.reg_write(UC_X86_REG_ESP, esp)
        u.mem_write(ebp - 0x34, struct.pack('<I', 0xdeadbeef))
        u.mem_write(ebp + 8, struct.pack('<f', b))
        u.mem_write(ebp - 0x14, struct.pack('<f', c))
        u.mem_write(ebp - 0x34, struct.pack('<f', a))
        u.mem_write(ebp - 0x40, struct.pack('<I', 0x13572468))
        # A fake landing page at the native resume VA 0x61dcf2.
        u.mem_map(0x61d000, 0x1000, UC_PROT_ALL)
        u.mem_write(0x61dcf2, b'\xcc')
        init = {UC_X86_REG_EAX: 0x11223344, UC_X86_REG_EBX: 0x55667788,
                UC_X86_REG_ECX: 0x99aabbcc, UC_X86_REG_EDX: 0xddeeff00,
                UC_X86_REG_ESI: 0x12345678, UC_X86_REG_EDI: 0x87654321}
        for reg, value in init.items():
            u.reg_write(reg, value)
        u.reg_write(UC_X86_REG_EFLAGS, 0x246)
        reached = []
        def stop(uc, address, size, user):
            if address == 0x61dcf2:
                reached.append(address)
                uc.emu_stop()
        u.hook_add(UC_HOOK_CODE, stop)
        try:
            u.emu_start(hook, 0, count=20000)
        except Exception:
            return (None, False, False, False)
        if not reached:
            return (None, False, False, False)
        observed = tuple(struct.unpack('<f', u.mem_read(ebp + off, 4))[0]
                         for off in (-0x34, 8, -0x14))
        regs_ok = (all(u.reg_read(reg) == value for reg, value in init.items()) and
                   u.reg_read(UC_X86_REG_EBP) == ebp and
                   u.reg_read(UC_X86_REG_ESP) == esp and
                   u.reg_read(UC_X86_REG_EFLAGS) == 0x246)
        frame_ok = (u.mem_read(ebp + 8, 4) == struct.pack('<f', b) and
                    u.mem_read(ebp - 0x14, 4) == struct.pack('<f', c) and
                    u.mem_read(ebp - 0x40, 4) == struct.pack('<I', 0x13572468))
        return observed, regs_ok, frame_ok, True


if __name__ == '__main__':
    unittest.main(verbosity=2)
