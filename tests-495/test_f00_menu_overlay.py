"""Source/asset checks for F-00b: BF2OEMenu.zip overlay, native mount and host deployment."""
from pathlib import Path
import hashlib
import importlib.util
import json
import re
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / 'work/bf2-native'
ASSET = HOST / 'Assets/BF2OEMenu.zip'
ENTRY = 'External/FlashMenu/mainMenu.swf'
SWF_BYTES = 2065741
SWF_MD5 = '80637fdbe273953edda63fd9a3d74694'
SWF_SHA256 = '98bd2c263a70b1645d70c90f844f4470f1e5bf5c1a802ab9fe7f7ab8a06d4c76'
SWF_FNV = 4189108119
PACK_BYTES = 2065901
PACK_SHA256 = '5736b485f181a23d1a0e6325aca6cd65f3a6c2e57e9afd0130e3a6f02e37fe37'
PACK_FNV = 4153874943


def fnv1a(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


class F00MenuOverlay(unittest.TestCase):
    def test_overlay_asset_is_exact_and_deterministic(self):
        data = ASSET.read_bytes()
        self.assertEqual(len(data), PACK_BYTES)
        self.assertEqual(hashlib.sha256(data).hexdigest(), PACK_SHA256)
        self.assertEqual(fnv1a(data), PACK_FNV)
        with zipfile.ZipFile(ASSET) as archive:
            self.assertEqual(archive.namelist(), [ENTRY])
            self.assertIsNone(archive.testzip())
            swf = archive.read(ENTRY)
        self.assertEqual(len(swf), SWF_BYTES)
        self.assertEqual(hashlib.md5(swf).hexdigest(), SWF_MD5)
        self.assertEqual(hashlib.sha256(swf).hexdigest(), SWF_SHA256)
        self.assertEqual(fnv1a(swf), SWF_FNV)
        bindings = (ROOT / 'work/crawl/menu_overlay_bindings.hpp').read_text(encoding='utf-8')
        for name, value in [('MenuOverlayPackBytes', PACK_BYTES), ('MenuOverlayPackFNV', PACK_FNV),
                            ('MenuOverlaySwfBytes', SWF_BYTES), ('MenuOverlaySwfFNV', SWF_FNV)]:
            self.assertRegex(bindings, r'\b' + name + r'=' + str(value) + r'u;')
        self.assertIn('BF2OE\\\\resources\\\\BF2OEMenu.zip', bindings)
        self.assertIn('Menu/External/FlashMenu/mainMenu.swf', bindings)

    def test_builder_reproduces_committed_asset(self):
        spec = importlib.util.spec_from_file_location('f00_build_menu_overlay', ROOT / 'work/crawl/build_menu_overlay.py')
        builder = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(builder)
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            swf = td / 'mainMenu.swf'
            with zipfile.ZipFile(ASSET) as archive:
                swf.write_bytes(archive.read(ENTRY))
            out = td / 'BF2OEMenu.zip'
            builder.build(swf, out)
            self.assertEqual(out.read_bytes(), ASSET.read_bytes())

    def test_native_mount_order_and_readback(self):
        startup = (ROOT / 'work/crawl/startup_mount.hpp').read_text(encoding='utf-8')
        self.assertIn('#include "menu_overlay_mount.hpp"', startup)
        shared = startup.split('static void __cdecl SharedStartupMount', 1)[1].split('\n', 1)[0]
        self.assertLess(shared.index('MenuOverlayStartupMount(fs,mode);'), shared.index(';StartupMount(fs,mode);'))
        self.assertIn('SmokeZipPermit(fs,mode)', shared)
        self.assertIn('CustomKitMountObserver', shared)
        menu = (ROOT / 'work/crawl/menu_overlay_mount.hpp').read_text(encoding='utf-8')
        self.assertIn('0x69c300', menu)
        self.assertIn('"Menu"', menu)
        self.assertIn('MenuOverlayReadback', menu)
        self.assertIn('MenuOverlayTelemetry', menu)
        self.assertIn('MenuOverlaySwfFNV', menu)
        self.assertIn('lastResult=6', menu)  # mounted but readback mismatch is rejected, never reported ready
        self.assertIn('MenuOverlayPackFNV', menu)
        self.assertIn('*(u32*)fs!=0x910950', menu)
        self.assertIn('fs+0x6d', menu)
        self.assertIn('MenuOverlayStartupMount', (ROOT / 'work/crawl/startup_mount.hpp').read_text(encoding='utf-8'))
        hooks = (ROOT / 'work/integrate_crawl_payload.py').read_text(encoding='utf-8')
        self.assertIn("(0x63f6f0,'558bec8a450888416d5dc20400','StartupMountHook')", hooks)
        self.assertIn("'resource-startup' if name in ('StartupMountHook','@OpenOwnedZip@12')", hooks)
        whitelist = (ROOT / 'work/crawl/owned_zip_open.hpp').read_text(encoding='utf-8')
        self.assertIn('if(equal(name,"BF2OEMenu.zip"))return "BF2OEMenu.zip";', whitelist)

    def test_host_fixed_deployment_and_embedding(self):
        planner = (HOST / 'Host/Resources/ResourcePlanner.cs').read_text(encoding='utf-8-sig')
        self.assertIn('MenuPack="BF2OE/resources/BF2OEMenu.zip"', planner)
        self.assertIn('EmbeddedMenuPack="BF2OEMenu.zip"', planner)
        tracked = planner.split('TrackedResourcePaths=new[]{', 1)[1].split('}', 1)[0]
        self.assertIn('MenuPack', tracked)
        self.assertIn('PlanManagedFile(result,binding,MenuPack,EmbeddedExternalPack.Read(EmbeddedMenuPack,MenuPackInfo.SHA256,MenuPackInfo.Length));', planner)
        self.assertIn('snapshot.Companions.TryGetValue(MenuPack,out menuPack)', planner)
        self.assertIn('Matches(menuPack,MenuPackInfo.Length,MenuPackInfo.SHA256)', planner)
        build = (HOST / 'build_current.py').read_text(encoding='utf-8-sig')
        self.assertIn("'MenuPackInfo.g.cs'", build)
        self.assertIn("menu=S/'Assets/BF2OEMenu.zip'", build)
        self.assertIn("(O/'BF2OEMenu.zip','BF2OEMenu.zip')", build)
        self.assertIn('menu overlay native binding drift', build)
        embedded = (ROOT / 'build-tools/verify_embedded.py').read_text(encoding='utf-8')
        self.assertIn("'BF2OEMenu.zip':O/'BF2OEMenu.zip'", embedded)

    def test_config_has_no_optional_switch_for_overlay(self):
        registry = json.loads((HOST / 'settings-registry.json').read_text(encoding='utf-8-sig'))
        fixed = {row['key']: row['value'] for row in registry['fixedFeaturePolicy']['fields']}
        self.assertIs(fixed['coop-bot-cap.enabled'], True)
        # The overlay is a fixed behavior of F-00, not a separate user-toggleable pack option.
        keys = {row['stableKey'] for row in registry['fields']}
        self.assertNotIn('menu-overlay.enabled', keys)
        self.assertNotIn('coop-menu-overlay.enabled', keys)


if __name__ == '__main__':
    unittest.main(verbosity=2)
