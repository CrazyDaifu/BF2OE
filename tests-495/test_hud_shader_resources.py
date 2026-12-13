"""Current HUD ownership contracts; an isolated Host fixture does the I/O tests."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "work/bf2-native"


class CurrentHudResources(unittest.TestCase):
    def test_current_hud_has_only_off_and_private_modes(self):
        backend = (HOST / "Host/Resources/HudBackendResources.cs").read_text(encoding="utf-8-sig")
        self.assertIn("mode!=0&&mode!=2", backend)
        self.assertNotIn("ForApply", backend)

    def test_old_resources_have_no_runtime_capture_or_plan(self):
        paths = [
            HOST / "Host/Application/ApplyService.cs",
            HOST / "Host/Resources/ResourcePlanner.cs",
            HOST / "Host/Resources/GestureResourcePack.cs",
            HOST / "Host/Resources/HudBackendResources.cs",
        ]
        for file in paths:
            with self.subTest(file=file.name):
                source = file.read_text(encoding="utf-8-sig")
                self.assertNotIn("HudShaderResources", source)
                self.assertNotIn("LegacyResourcePack", source)
                self.assertNotIn("LegacyLensAddon", source)
                self.assertNotIn("BF2OE.HudWidescreen.Shaders", source)

    def test_host_build_exercises_current_resource_semantics(self):
        build = (ROOT / "build-tools/build.py").read_text(encoding="utf-8-sig")
        fixture = (ROOT / "tests-495/VerifyHudShaderResources.cs").read_text(encoding="utf-8-sig")
        self.assertIn("ROOT/'tests-495/VerifyHudShaderResources.cs'", build)
        self.assertIn("hud_result.check_returncode()", build)
        for proof in (
            "old files retain bytes and timestamps",
            "missing disabled path makes four directory checks and zero member probes",
            "disable removes partial current members and keeps unrelated files",
            "publication rejects an AIService directory created during staging",
            "missing enabled service publishes the entire runtime transaction",
        ):
            self.assertIn(proof, fixture)


if __name__ == "__main__":
    unittest.main()
