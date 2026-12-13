"""Execute the original and replacement x86 loop; compare their native exits."""
from pathlib import Path
import json
import random
import struct
import sys
import unittest

import capstone
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP,
    UC_X86_REG_EFLAGS,
)
import player_rank_membership_patch as patch

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT / 'artifacts/bf2-native-v440'
REGS = (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
        UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP)
REQUIRE_FINAL_NATIVE = False


def run_loop(pe, values, target, replacement, base=0x400000):
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    uc.mem_map(base + 0xD8000, 0x1000)
    uc.mem_write(base + 0xD8CB0, pe.get_data(0xD8CB0, 0x1F6))
    if replacement:
        uc.mem_write(base + patch.RVA, patch.AFTER)
    arena = 0x20000000
    uc.mem_map(arena, 0x10000)
    sentinel, stack, outer, outer_end = (arena + x for x in (0x10, 0xE000, 0xF000, 0xF010))
    nodes = [arena + 0x100 + i*16 for i in range(len(values))]
    uc.mem_write(sentinel, struct.pack('<I', nodes[0] if nodes else sentinel))
    for i, (node, value) in enumerate(zip(nodes, values)):
        uc.mem_write(node, struct.pack('<III', nodes[i+1] if i+1<len(nodes) else sentinel, 0, value))
    uc.mem_write(stack-12, struct.pack('<I', outer))
    uc.mem_write(stack+12, struct.pack('<I', outer_end))
    uc.mem_write(outer, struct.pack('<I', outer_end))
    initial = (0xabcdef01, 0x19373547, sentinel, 0x73926a8d,
               target, 0x12344321, stack, stack-0x100)
    for reg, value in zip(REGS, initial):
        uc.reg_write(reg, value)
    uc.reg_write(UC_X86_REG_EFLAGS, 0x202)
    result = {'comparisons': 0, 'exit': None}

    def code(emu, address, size, _):
        if address == base + patch.RVA:
            result['comparisons'] += 1
        # No-match: stop before any score getter. Match: execute the original
        # outer tail until its native CMP and cursor write have consumed EAX/flags.
        if address in (base+0xD8D39, base+0xD8E24):
            result['exit'] = address-base
            emu.emu_stop()

    uc.hook_add(UC_HOOK_CODE, code)
    uc.emu_start(base+0xD8D1C, base+0xD8E25, count=20+10*len(values))
    if result['exit'] is None:
        raise AssertionError('loop did not reach a native exit')
    result['registers'] = [uc.reg_read(r) for r in REGS]
    # AF is unspecified after TEST; compare all other arithmetic flags and DF.
    result['flags'] = uc.reg_read(UC_X86_REG_EFLAGS) & 0xCC5
    result['arena'] = bytes(uc.mem_read(arena, 0x10000))
    return result


class NativeMembershipTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pe = pefile.PE(str(NATIVE/'baseline.exe'))

    def compare(self, values, target, base=0x400000):
        old = run_loop(self.pe, values, target, False, base)
        new = run_loop(self.pe, values, target, True, base)
        for field in ('exit', 'registers', 'flags', 'arena'):
            self.assertEqual(old[field], new[field], (field, len(values), target))
        expected = values.index(target)+1 if target in values else len(values)
        self.assertEqual(old['comparisons'], len(values))
        self.assertEqual(new['comparisons'], expected)

    def test_machine_code_oracle(self):
        for base in (0x400000, 0x11000000, 0x71000000):
            for size in (0, 1, 2, 8, 64, 255, 1024):
                values = [0x30000000+i*32 for i in range(size)]
                for target in (0, 0xffffffff, *(values[i] for i in sorted({0,size//2,size-1}) if size)):
                    with self.subTest(base=base, size=size, target=target):
                        self.compare(values, target, base)

    def test_duplicates_null_and_signed_values(self):
        rng = random.Random(20261104)
        for _ in range(96):
            values = [rng.choice((0,1,7,0x7fffffff,0x80000000,0xffffffff)) for _ in range(rng.randrange(1,65))]
            self.compare(values, rng.choice((0,1,7,99,0x7fffffff,0x80000000,0xffffffff)))

    def test_exact_native_window_and_off_restore(self):
        self.assertEqual(len(patch.BEFORE), len(patch.AFTER))
        metadata = json.loads((NATIVE/'runtime.json').read_text(encoding='utf-8-sig'))
        for name in ('baseline.exe', 'runtime-template.exe'):
            original = (NATIVE/name).read_bytes()
            pe = pefile.PE(data=original)
            start = pe.get_offset_from_rva(patch.RVA)
            end = start + len(patch.BEFORE)
            expected_row = dict(Group='ai-enhancement', Offset=start,
                                Before=patch.BEFORE.hex(), After=patch.AFTER.hex())
            membership_rows = [old for old in metadata['conditional'] if old == expected_row]
            self.assertLessEqual(len(membership_rows), 1, 'duplicate membership conditional')
            if REQUIRE_FINAL_NATIVE:
                self.assertEqual(len(membership_rows), 1, 'final native lacks membership conditional')
            expected_window = (patch.AFTER if name == 'runtime-template.exe' and membership_rows
                               else patch.BEFORE)
            self.assertEqual(original[start:end], expected_window, (name, 'membership window'))
            # R37 is still native here; an assembled R38 already owns AFTER.
            # Normalize only this exact feature window to its OFF image, then
            # prove apply reconstructs ON without changing any other byte.
            data = bytearray(original)
            data[start:end] = patch.BEFORE
            off_image = bytes(data)
            rows = patch.apply(data, pe)
            self.assertEqual(len(rows), 1)
            row = rows[0]
            self.assertEqual(row, expected_row)
            self.assertEqual(data[:start], off_image[:start])
            self.assertEqual(data[end:], off_image[end:])
            self.assertEqual(data[start:end], patch.AFTER)
            if name == 'runtime-template.exe' and membership_rows:
                self.assertEqual(data, original, 'final ON image differs from its conditional')
            for old in metadata['conditional']:
                if old == expected_row:
                    continue  # The exact R38 feature row owns this window.
                a, b = old['Offset'], old['Offset']+len(bytes.fromhex(old['Before']))
                self.assertFalse(max(a,start)<min(b,end), 'overlapping conditional')
            for block in pe.DIRECTORY_ENTRY_BASERELOC:
                for item in block.entries:
                    if item.type:
                        self.assertFalse(max(item.rva,patch.RVA)<min(item.rva+4,patch.RVA+len(patch.BEFORE)))
            data[start:end] = bytes.fromhex(row['Before'])
            self.assertEqual(data, off_image)
            data[start] ^= 1
            with self.assertRaisesRegex(ValueError, 'instructions changed'):
                patch.apply(data, pe)

    def test_local_branch_boundaries(self):
        md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        old = list(md.disasm(self.pe.get_data(0xD8CB0,0x1F6), 0xD8CB0))
        for insn in old:
            if insn.mnemonic.startswith('j') and insn.op_str.startswith('0x'):
                target = int(insn.op_str,16)
                if patch.RVA <= target < patch.RVA+len(patch.BEFORE):
                    if not patch.RVA <= insn.address < patch.RVA+len(patch.BEFORE):
                        self.assertEqual(target,patch.RVA)
        decoded = list(md.disasm(patch.AFTER, patch.RVA))
        self.assertEqual(sum(i.size for i in decoded),len(patch.AFTER))
        self.assertEqual([i.op_str for i in decoded if i.mnemonic=='jmp'], ['0xd8d39','0xd8e19'])


if __name__ == '__main__':
    if '--final-native' in sys.argv:
        REQUIRE_FINAL_NATIVE = True
        sys.argv.remove('--final-native')
    unittest.main()
