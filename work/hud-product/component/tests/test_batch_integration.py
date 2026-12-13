"""Source wiring guards; not Windows compilation, driver or process proof."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
class Wiring(unittest.TestCase):
 def test_eight_plan(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  self.assertIn('plan.count=8',s)
  for i in range(8):self.assertIn('Patch(plan.patches[%d]'%i,s)
  for addr in ['0x8c1af','0x8cf9b','0x8d0f5','0x8cfa1','0x8d11e','0x8d0fc']:self.assertIn(addr,s)
  for addr in ['0x435904','0x43591a','0x43590a','0x435920']:self.assertIn(addr,s)
 def test_preserved_controls(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  for term in ['if(state.stopped)return ERROR_NOT_SUPPORTED','if(event<3&&runtimeMonitor.sample())hud_log::Record','logData.batch=batch','ERROR_NOT_SUPPORTED','batch.stop()']:self.assertIn(term,s)
 def test_callbacks(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  for name in ['Fast','Slow','Upload']:
   body=s.split('void __cdecl Observe'+name,1)[1].split('\n',1)[0]
   self.assertIn('GetLastError()',body);self.assertIn('SetLastError(e)',body)
 def test_queries_guarded(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  self.assertIn('const bool ready=(candidate||(sampleMap&&d.valid))&&DeviceReadySafe(tid,device);',s)
  self.assertIn('if(candidate)StreamEvidence(device,d);',s)
  for method in ['GetStreamSource(0','GetStreamSourceFreq(0','GetVertexDeclaration','decl->Release()','vb->Release()']:self.assertIn(method,s)
 def test_memory_production(self):
  s=(ROOT/'src/batch_observation.hpp').read_text()
  for forbidden in ['GetStreamSource','new ','malloc','Flush(','DrawPrimitive','WriteProcessMemory']:self.assertNotIn(forbidden,s)
 def test_general_gui_is_separate_and_single_quad(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  admission=(ROOT/'src/apply/admission.hpp').read_text()
  self.assertIn('c.plane=draw.count==6&&c.completeGui;',admission)
  self.assertIn('const auto candidates=hudapply::Admission::candidates(batch,d,fastPackets);',s)
  self.assertIn('Admission::resolve(batch,d,candidates,emission',s)
  self.assertIn('decision.canvas.kind!=Kind::GeneralGuiQuad',admission)
  self.assertIn('consumed=decision.route!=hudapply::Admission::DecisionRoute::None;',s)
  self.assertNotIn('Admission::guiQuad',s)
  self.assertNotIn('Admission::guiFastBatch',s)
  self.assertIn('runtimeMonitor.canvasPolicyAdmitted(policy);',s)
  self.assertIn('runtimeMonitor.canvasPolicyOutcome(policy,',s)
  self.assertIn('fastPackets.verifyUpload(batch,u,r);',s)
  self.assertIn('singleFastPlane=d.count==6&&fastPackets.matches(batch.batch.generation,d.quad,d.count);',s)
  self.assertNotIn('ReadPlane(',s)
  self.assertNotIn('verifyMapUpload(',s)
  self.assertIn('runtimeMonitor.mapSample(mapSample);',s)
 def test_shader_inspection_uses_owning_runtime_cache(self):
  s=(ROOT/'src/diagnostic_dll.cpp').read_text()
  capture=s.split('static ShaderCaptureResult CaptureShader(',1)[1].split('static void CaptureViewport',1)[0]
  self.assertIn('applyManager->inspectShader(tid,',capture)
  self.assertIn('snapshotLogged',capture)
  self.assertNotIn('GetFunction(',capture)
  self.assertNotIn('hud_batch_shader::inspect(',capture)
if __name__=='__main__':unittest.main()
