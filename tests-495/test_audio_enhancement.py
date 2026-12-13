"""Portable source/package checks; does not execute C#, Windows loaders or payload DLLs.
Actual Host/NTFS tests are VerifyAudioEnhancement.cs in BUILD.cmd --full-validation.
"""
from pathlib import Path
import hashlib
import io
import json
import re
import struct
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'work/bf2-native'
ASSET = SRC / 'Assets/BF2AudioRedux-1.3.0.zip'
IDENTITIES = {
    'BF2Audio.dll': (397312, 'd82917ae4b99ada2fa67889b4cb8a91900676012ef5d2bd119669f8224e567bc'),
    'BF2OpenAL.dll': (140288, '55c83c65e22a17a38591a1ea79ef9c64932c6c8e49f1ca939365cc1675524c15'),
    'BF2OpenAL_EAXBase.dll': (1915392, '1bb45d148caa589d9d2f8e49a89740a57cb8a774cfc296ef12e0592682173387'),
}

def text(path):
    return path.read_text(encoding='utf-8-sig')

class PE:
    """Independent narrow read-only PE inspection for the supplied binary evidence."""
    def __init__(self, b):
        self.b = b
        assert b[:2] == b'MZ'
        self.pe = self.u32(60)
        assert b[self.pe:self.pe+4] == b'PE\0\0'
        assert self.u16(self.pe+4) == 0x14c
        self.o = self.pe+24
        assert self.u16(self.o) == 0x10b
        table = self.o+self.u16(self.pe+20)
        self.sections = [struct.unpack_from('<IIII', b, table+i*40+8) for i in range(self.u16(self.pe+6))]
        export, size = self.u32(self.o+96), self.u32(self.o+100)
        e = self.raw(export)
        base, funcs, names, fa, na, oa = struct.unpack_from('<IIIIII', b, e+16)
        self.exports = {}
        for i in range(names):
            name = self.string(self.u32(self.raw(na)+i*4))
            index = self.u16(self.raw(oa)+i*2)
            assert index < funcs
            rva = self.u32(self.raw(fa)+4*index)
            assert rva
            self.exports[name] = (base+index, rva)
        self.export_range = (export, export+size)
    def u16(self, at): return struct.unpack_from('<H', self.b, at)[0]
    def u32(self, at): return struct.unpack_from('<I', self.b, at)[0]
    def raw(self, rva):
        if rva < self.u32(self.o+60): return rva
        found = [raw+rva-va for vs, va, size, raw in self.sections if va <= rva < va+size]
        assert len(found) == 1
        return found[0]
    def string(self, rva):
        at = self.raw(rva)
        return self.b[at:self.b.index(b'\0', at)].decode('ascii')
    def stubs(self):
        for name, (_, rva) in self.exports.items():
            if self.export_range[0] <= rva < self.export_range[1]: continue
            b = self.b[self.raw(rva):self.raw(rva)+15]
            n = 2 if b[0] == 0x6a else 5 if b[0] == 0x68 else 0
            if n and b[n] == 0xe8 and b[n+5:n+10] == bytes.fromhex('83c404ffe0'):
                ordinal = b[1] if n == 2 and b[1] < 128 else struct.unpack_from('<I', b, 1)[0] if n == 5 else 0
                if ordinal: yield name, ordinal

class Audio130SourceChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.archive = ASSET.read_bytes()
        with zipfile.ZipFile(io.BytesIO(cls.archive)) as z:
            cls.files = {name: z.read('BF2AudioRedux/'+name) for name in IDENTITIES}
            cls.members = z.namelist()
        cls.pe = {n: PE(b) for n,b in cls.files.items()}

    def test_exact_original_slim_archive_and_four_members(self):
        self.assertEqual(len(self.archive), 1225756)
        self.assertEqual(hashlib.sha256(self.archive).hexdigest(), '6b8a32e7ccba694d02fc77383cd0a0ce3872d7c4d967d405b971b48f04ba0956')
        self.assertEqual(len(self.members), 4)
        dlls={'BF2AudioRedux/'+name for name in IDENTITIES}
        self.assertTrue(dlls <= set(self.members))
        html=set(self.members)-dlls
        self.assertEqual(len(html), 1)
        name=html.pop()
        self.assertTrue(name.startswith('BF2AudioRedux/') and name.endswith('.html'))
        self.assertEqual(name.count('/'), 1)
        self.assertNotIn('BF2AudioRedux/manifest.json', self.members)
        for n,(length,sha) in IDENTITIES.items():
            self.assertEqual((len(self.files[n]),hashlib.sha256(self.files[n]).hexdigest()), (length,sha))

    def test_real_frontend_has_only_original_api(self):
        self.assertEqual({name:ordinal for name,(ordinal,_) in self.pe['BF2Audio.dll'].exports.items()},
                         {'getSoundEngine':1,'shutdownSoundEngine':2})
        self.assertNotIn('BF2AudioReduxControlV1', self.pe['BF2Audio.dll'].exports)

    def test_real_required_names_and_actual_ordinal_mapping(self):
        source=text(SRC/'Host/Resources/AudioEnhancementCompatibility.cs')
        required=re.findall(r'"([A-Za-z0-9_]+)"', re.search(r'RequiredOpenAL=\{([^}]+)',source)[1])
        self.assertEqual(len(required),24)
        for n in ['BF2OpenAL.dll','BF2OpenAL_EAXBase.dll']:
            self.assertTrue(set(required)<=self.pe[n].exports.keys())
        actual=list(self.pe['BF2OpenAL.dll'].stubs())
        self.assertEqual(len(actual),161)  # evidence for THIS payload, not a runtime gate
        for name,ordinal in actual: self.assertEqual(self.pe['BF2OpenAL_EAXBase.dll'].exports[name][0],ordinal)
        self.assertNotRegex(source,r'(?:names|functions)\s*[!=]=\s*176')

    def test_payload_architecture_not_whole_file_hash_gate(self):
        for name,b in self.files.items():
            appended=PE(b+b'custom overlay identity')
            self.assertEqual(appended.exports,self.pe[name].exports)
        planner=text(SRC/'Host/Resources/ResourcePlanner.cs')
        self.assertIn('if(!repair&&current.Compatible)return result;',planner)
        self.assertIn('if(!repair&&(current.Present!=0||current.Error!=null))throw',planner)
        layout=planner.split('internal static bool AudioLayoutPending',1)[1].split('internal static List<ParticipantRequest> PlanAudioEnhancement',1)[0]
        self.assertNotIn('SHA256',layout)
        self.assertNotIn('Lengths',layout)

    def test_embedded_identity_and_compilation_references_match(self):
        source=text(SRC/'Host/Resources/AudioEnhancementComponents.cs')
        self.assertIn('BundleLength=1225756',source)
        self.assertIn(hashlib.sha256(self.archive).hexdigest(),source)
        for name,(length,sha) in IDENTITIES.items(): self.assertIn(sha,source)
        for p in [SRC/'build_current.py',ROOT/'build-tools/verify_embedded.py']:
            s=text(p)
            self.assertIn('Assets/BF2AudioRedux-1.3.0.zip',s)
            self.assertIn('BF2OE.AudioRedux.1.3.0.zip',s)
            self.assertNotIn('BF2AudioRedux-1.1.0-rc.1-test.zip',s)

    def test_audio_ownership_uses_local_receipt(self):
        source=text(SRC/'Host/Resources/AudioEnhancementCompatibility.cs')
        planner=text(SRC/'Host/Resources/ResourcePlanner.cs')
        self.assertIn('AudioEnhancementComponents.ReceiptPath',source)
        self.assertIn('AudioEnhancementComponents.ReceiptPath',planner)
        self.assertNotIn('TransactionJournal',source)
        self.assertNotIn('JournalDirectories',source)

    def test_explicit_ui_repair_reuses_existing_apply_transaction(self):
        ui=text(SRC/'MainForm.cs')
        self.assertIn('audioRepair.Click+=(sender,args)=>OpenWorkspaceReview(true);',ui)
        self.assertIn('audioRepair.Visible=!WorkspaceInformationSelected&&Row>=0&&FeatureUiRows.IsAudio(Row)',ui)
        shell=text(SRC/'MainForm.WorkspaceShell.cs')
        self.assertIn('workspaceRepairAudio=repairAudio',shell)
        self.assertIn('else Change(workspaceRepairAudio);',shell)
        engine=text(SRC/'Host/Application/FeatureEngine.cs')
        self.assertIn('application.Apply(path,new ValidatedSettings(settings),expectedSHA256,repairAudio:true)',engine)
        apply=text(SRC/'Host/Application/ApplyService.cs')
        self.assertIn('requests=ResourcePlanner.Plan(snapshot.Binding,desired,repairAudio',apply)
        self.assertLess(apply.index('requests=ResourcePlanner.Plan'),apply.index('requests.Add(new ParticipantRequest("exe"'))
        self.assertIn('coordinator.ExecuteWithStagedExe(snapshot.Binding,requests,"current"',apply)
        self.assertIn('CheckRequests(snapshot,requests)',apply)

    def test_audio_status_color_tracks_applied_setting_and_verified_resources(self):
        ui=text(SRC/'MainForm.cs')
        self.assertIn('AudioResourcesVerifiedForStatus()',ui)
        view=text(SRC/'MainForm.WorkspaceCatalog.cs')
        self.assertIn('FeatureUiRows.IsAudio(index)?AudioSettingStatus(actual==1)',view)
        colors=ui.split('Color StatusColor(int row)',1)[1].split('bool LensComponentPending(bool forSwim)',1)[0]
        self.assertIn('if(!Ready)return Color.Black;',colors)
        self.assertIn('if(FeatureUiRows.IsAudio(row))return actual==1?(AudioResourcesVerifiedForStatus()?Color.Green:Color.DarkGoldenrod):Color.Black;',colors)
    def test_settings_and_current_abi_preserved(self):
        registry=json.loads(text(SRC/'settings-registry.json'))
        fields=[f for f in registry['fields'] if f['stableKey']=='audio-enhancement.enabled']
        self.assertEqual(len(fields),1)
        f=fields[0]
        self.assertEqual((f['currentProperty'],f['default'],f['migrationRule']['missingDefault']),('AudioEnhancementEnabled',False,False))
        self.assertEqual((f['nativeEncoding']['offset'],f['nativeEncoding']['bytes'],f['nativeEncoding']['sourceInitializer']),(552,4,0))
        contracts=json.loads(text(SRC/'feature-contracts.json'))
        self.assertEqual((contracts['ConfigVersion'],contracts['ConfigBytes']),
                         (registry['runtimeAbi']['configVersion'],registry['runtimeAbi']['configBytes']))
        module=next(m for m in json.loads(text(SRC/'current-catalog-definition.json'))['Modules'] if m['Id']=='audio-enhancement')
        self.assertEqual((module['Name'],module['Version']),('音频修复增强','AudioRedux 1.3.0'))
        self.assertNotIn('System OpenAL 分支不支持私有增强',text(SRC/'Host/Resources/AudioEnhancementReadiness.cs'))

if __name__ == '__main__': unittest.main(verbosity=2)
