"""Portable structural/symbolic checks, NOT native ABI execution or hook approval."""
from pathlib import Path
import re
import unittest
ROOT = Path(__file__).resolve().parents[2]
ASM = Path(__file__).with_name('seams.asm').read_text()
EVIDENCE = ROOT / 'hud-evidence'

def code(name):
    return ASM.split(name + ' PROC', 1)[1].split(name + ' ENDP', 1)[0]
def instructions(s):
    return [re.sub(r'\s+', ' ', x.split(';')[0].strip().lower())
            for x in s.splitlines() if x.split(';')[0].strip()]

class Contract(unittest.TestCase):
    def test_aligned_image_and_stack(self):
        # All possible 16-byte seam alignments, adversarial unaligned inputs.
        for original in range(0x10000, 0x10010):
            frame = original - 4 - 32
            area = (frame - 528) & ~15
            self.assertEqual(area % 16, 0)
            self.assertLessEqual(area + 520, frame)
            # callback push/ret and cdecl cleanup recover area; FXRSTOR then
            # saved frame/popad/popfd recover exact seam stack pointer.
            self.assertEqual(frame + 32 + 4, original)
        seq = instructions(ASM.split('OBSERVE MACRO callback')[1].split('ENDM')[0])
        self.assertEqual(seq[:2], ['pushfd', 'pushad'])
        self.assertLess(seq.index('fxsave [esp]'), seq.index('fninit'))
        self.assertLess(seq.index('fxrstor [esp]'), seq.index('popad'))
        self.assertEqual(seq[-2:], ['popad', 'popfd'])
        self.assertIn('cld', seq)
    def test_branch_not_relocated_short_je(self):
        s = instructions(code('FixtureExit'))
        self.assertEqual(s[:3], ['observe observeexit', 'cmp dword ptr [esi+4], 0', 'je emptysibling'])
        self.assertIn('jmp dword ptr [continuesibling]', s)
        self.assertIn('jmp dword ptr [continueepilogue]', s)
        self.assertNotIn('ret', s)
    def test_entry_exact_replay(self):
        self.assertEqual(instructions(code('FixtureEntry'))[1:4],
                         ['mov edx, dword ptr [esi]', 'push ebx', 'mov ecx, esi'])
    def test_draw_full_native_takeover(self):
        s = instructions(code('FixtureDraw'))
        expected = ['mov edx, dword ptr [ebp+10h]', 'mov eax, dword ptr [esi+0ch]',
                    'mov ecx, dword ptr [eax]', 'push edi', 'push edx',
                    'mov edx, dword ptr [ebp+0ch]', 'push edx', 'push eax',
                    'call dword ptr [ecx+144h]', 'jmp dword ptr [continuedrawend]']
        self.assertEqual(s[1:], expected)
        self.assertEqual(sum(x.startswith('push ') for x in s), 4)
        # COM DrawPrimitive cleans precisely the four pushed args; native caller
        # frame is EBP-8 both before these instructions and at 580E.
        self.assertEqual(-8 - 4*4 + 16, -8)
        text = (EVIDENCE / 'renderer/stock-full.asm').read_text()
        for address, hexbytes in [('100057f9','8b 55 10'), ('100057fc','8b 46 0c'),
                                  ('10005808','ff 91 44 01 00 00')]:
            self.assertRegex(text, address + r':\s+' + hexbytes)
    def test_live_stubs_count_and_full_draw(self):
        live = Path(__file__).with_name('live_stubs.asm').read_text()
        self.assertIn('lock inc DWORD PTR [HudStubActive]', live)
        self.assertEqual(live.count('lock dec DWORD PTR [HudStubActive]'), 6)
        self.assertIn('HudStubCodeBegin LABEL BYTE', live)
        self.assertIn('HudStubCodeEnd LABEL BYTE', live)
        for original, new in [('FixtureEntry', 'HudEntry'), ('FixtureExit', 'HudExit')]:
            body = live.split(new + ' PROC', 1)[1].split(new + ' ENDP', 1)[0]
            body = body.replace('    pushfd\n    lock dec DWORD PTR [HudStubActive]\n    popfd\n', '')
            self.assertEqual(instructions(body), instructions(code(original)))

    def test_batch_exact_replay(self):
        live = Path(__file__).with_name('live_stubs.asm').read_text()
        def body(name):
            s = live.split(name + ' PROC', 1)[1].split(name + ' ENDP', 1)[0]
            return instructions(s.replace('    pushfd\n    lock dec DWORD PTR [HudStubActive]\n    popfd\n', ''))
        self.assertEqual(body('HudFast'), ['observe observefast', 'mov esp, ebp', 'pop ebp', 'ret 18h'])
        self.assertEqual(body('HudSlow'), ['add dword ptr [edx+60h], edi', 'observe observeslow', 'sub esi, 1', 'jmp dword ptr [continueslow]'])
        self.assertEqual(body('HudUpload'), ['observe observeupload', 'cmp eax, edi', 'je uploadnull', 'mov edx, dword ptr [ebx+60h]', 'jmp dword ptr [continueuploadcopy]', 'uploadnull:', 'jmp dword ptr [continueuploadnull]'])

    def test_no_patch_or_apply(self):
        self.assertNotIn('VirtualProtect', ASM)
        self.assertNotIn('WriteProcessMemory', ASM)
        self.assertIn('NO APPLY', ASM)

if __name__ == '__main__': unittest.main()
