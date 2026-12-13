"""Source contract for the actual corrective MASM; execution is abi/test_batch_emulator.py."""
from pathlib import Path
import re
import unittest
ROOT=Path(__file__).resolve().parents[1]
ASM=(ROOT/'abi/live_stubs.asm').read_text()
DRAW=ASM.split('HudDraw PROC',1)[1].split('HudDraw ENDP',1)[0]
def instructions(s):
 return [re.sub(r'\s+',' ',x.split(';')[0].strip().lower()) for x in s.splitlines() if x.split(';')[0].strip()]
class CorrectiveABI(unittest.TestCase):
 def test_action_is_decided_before_flags_restore(self):
  seq=instructions(DRAW)
  self.assertLess(seq.index('cmp dword ptr [esp+520], 0'),seq.index('popfd'))
  self.assertEqual(seq.count('call observedraw'),1)
  self.assertEqual(seq.count('call dword ptr [ecx+144h]'),1)
  self.assertEqual(seq.count('jmp dword ptr [continuedrawend]'),1)
  self.assertEqual(seq.count('lock dec dword ptr [hudstubactive]'),1)
  handled=seq[seq.index('je drawnativerestore')+1:seq.index('drawnativerestore:')]
  self.assertEqual(handled,['fxrstor [esp]','mov esp, dword ptr [esp+512]','popad','popfd','jmp drawfinished'])
 def test_native_output_is_not_overwritten(self):
  seq=instructions(DRAW)
  self.assertEqual(seq[seq.index('call dword ptr [ecx+144h]')+1:],['drawfinished:','pushfd','lock dec dword ptr [hudstubactive]','popfd','jmp dword ptr [continuedrawend]'])
 def test_stack_slots_never_overlap(self):
  for esp in range(0x10000,0x10010):
   frame=esp-36;area=(frame-528)&~15
   self.assertEqual(area%16,0)
   self.assertLessEqual(area+524,frame)
   self.assertEqual(frame+36,esp)
 def test_mutable_hresult_protocol(self):
  header=(ROOT/'abi/live_stubs.hpp').read_text()
  self.assertIn('DWORD __cdecl ObserveDraw(HudSavedFrame*);',header)
  mock=(ROOT/'abi/native_probe.asm').read_text()
  self.assertIn('mov DWORD PTR [ecx+28],08876086ch',mock)
  self.assertIn('mov DWORD PTR [ecx+28],0',mock)
 def test_six_outcomes_and_native_lasterror_fixture(self):
  native=(ROOT/'abi/native_probe.cpp').read_text()
  self.assertIn('ProbeOutcome<6',native)
  self.assertIn('SetLastError(0x12345678)',native)
  self.assertIn('LastErrorAfter!=(ProbeOutcome?0x12345678u:0xface1234u)',native)
  self.assertIn('CorrectiveCalls!=(kind==3&&ProbeOutcome>=1&&ProbeOutcome<=3)',native)
  mock=(ROOT/'abi/native_probe.asm').read_text()
  self.assertIn('mov DWORD PTR fs:[34h],0bad0bad0h',mock)
  self.assertIn('mov DWORD PTR fs:[34h],0face1234h',mock)
 def test_fx_and_active_scope_encloses_outcome_callback(self):
  seq=instructions(DRAW)
  for first,second in [('fxsave [esp]','fninit'),('cld','call observedraw'),('lock inc dword ptr [hudstubactive]','call observedraw'),('call observedraw','fxrstor [esp]')]:self.assertLess(seq.index(first),seq.index(second))
if __name__=='__main__':unittest.main()
