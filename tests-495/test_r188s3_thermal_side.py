"""FB-04 source contract: full-screen thermal is suppressed while in side aim.

This is a source/structural check; the real-game behavior (generic and dedicated
side, AimMode 0/1/2) remains a manual acceptance item.
"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = (ROOT / 'work/native/runtime.cpp').read_text(encoding='utf-8-sig')
COUPLING = (ROOT / 'work/native/action_core/LensFovCouplingRuntime.h').read_text(encoding='utf-8-sig')
N01_DOC = (ROOT.parents[1] / 'docs/N01_FULLSCREEN_THERMAL.md')


class ThermalSideSource(unittest.TestCase):
    def test_request49_gates_side_aim_and_keeps_config_check(self):
        branch = COUPLING[COUPLING.index('if(request==bf2oe_lens_effect::FullScreenThermalRequest)'):]
        branch = branch[:branch.index('if(request==bf2oe_lens_effect::AdsTransitionWaitRequest)')]
        self.assertIn('LookupFullScreenThermal(name,length)', branch)
        self.assertIn('if(LensProfile::LookupFullScreenThermal(name,length)==0)return 0;', branch)
        self.assertIn('if(LensSideAimActive(local,held,zoom))return 0;', branch)
        self.assertLess(branch.index('LookupFullScreenThermal(name,length)==0'),
                        branch.index('LensSideAimActive(local,held,zoom)'))
        # request 49 still validates the live player/actor/weapon owner first.
        self.assertLess(branch.index('LensSelectedContext(local,localPlayer,held,zoom,false)'),
                        branch.index('LensSideAimActive(local,held,zoom)'))

    def test_predicate_covers_generic_and_dedicated_side(self):
        start = RUNTIME.index('static bool LensSideAimActive(void* actor,void* weapon,void* zoom){')
        body = RUNTIME[start:RUNTIME.index('\n}', start) + 2]
        for marker in (
            'default_side.valid',
            'default_side.actor==actor',
            'default_side.weapon==weapon',
            'DefaultSideLive()',
            '!default_side.nativeOnly',
            'field<u32>(zoom,0xc)==1',
            'default_side.motion.side',
            'default_side.motion.lowering>0.0f',
            'field<u32>(context,8)&16u',
            'McxM3PresentationSide(context,side)',
            'zoom==field<void*>(weapon,0x18c)&&DefaultSideEntryPending(actor,weapon)',
        ):
            self.assertIn(marker, body)
        # presentationOnly (slide borrow) is excluded from the generic branch.
        self.assertIn('!default_side.presentationOnly', body)
        self.assertIn('static bool LensSideAimActive(void* actor,void* weapon,void* zoom);', RUNTIME)

    def test_request50_and_t_toggle_are_unchanged(self):
        # The side predicate is only attached to request 49; request 50 keeps
        # its own ADS transition logic, and T double-click behavior is not
        # intercepted (user decision: keep N-01 behavior inside side aim).
        wait_branch = COUPLING[COUPLING.index('if(request==bf2oe_lens_effect::AdsTransitionWaitRequest)'):]
        wait_branch = wait_branch[:wait_branch.index('if(request==bf2oe_mcx_optic::Request)')]
        self.assertIn('AdsTransitionWaitFor(request,player,actor,weapon)', wait_branch)
        self.assertNotIn('LensSideAimActive', wait_branch)
        wait_fn = RUNTIME[RUNTIME.index('static int AdsTransitionWaitFor(int,u32 player,u32 actor,u32 weapon) {'):]
        wait_fn = wait_fn[:wait_fn.index('\n}')]
        self.assertNotIn('LensSideAimActive', wait_fn)
        start = RUNTIME.index('static bool ThermalToggleAttempt(')
        end = RUNTIME.find('\n}', start)
        self.assertGreater(end, start)
        self.assertNotIn('LensSideAimActive', RUNTIME[start:end])
        self.assertNotIn('LensSideAimActive', COUPLING[COUPLING.index('AdsTransitionWaitFor('):])

    def test_definition_order_and_hip_guard(self):
        forward = RUNTIME.index('static bool LensSideAimActive(void* actor,void* weapon,void* zoom);')
        coupling = RUNTIME.index('#include "action_core/LensFovCouplingRuntime.h"')
        mcx_include = RUNTIME.index('#include "action_core/McxM3.h"')
        side_include = RUNTIME.index('#include "action_core/DefaultSideInput.h"')
        definition = RUNTIME.index('static bool LensSideAimActive(void* actor,void* weapon,void* zoom){')
        self.assertLess(forward, coupling)
        self.assertLess(mcx_include, definition)
        self.assertLess(side_include, definition)
        body = RUNTIME[definition:RUNTIME.index('\n}', definition) + 2]
        self.assertIn('field<u32>(zoom,0xc)==0', body)

    def test_docs_present_for_followup(self):
        # The implementation record is maintained outside the source package;
        # only require the N-01 supplementary doc to exist when the workspace is
        # used from the BF2OE project root.
        if N01_DOC.exists():
            self.assertIn('FullScreenThermal', N01_DOC.read_text(encoding='utf-8-sig'))


if __name__ == '__main__':
    unittest.main(verbosity=2)
