"""Reproducible registry/source-identity and native-path projection tests.

Only a temporary host shared library is compiled; no EXE/product/game build.
The native fixture extracts unchanged production path helpers and includes the
real State header. Engine mounting, factory loading and gameplay are not tested.
"""
from pathlib import Path
import ctypes
import importlib.util
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build-tools'
CORE = ROOT / 'work/native/action_core'
RESOURCE = ROOT / 'work/native/custom_kit_p349'
SPEC = importlib.util.spec_from_file_location('generate_weapon_profile_identity', BUILD / 'generate_weapon_profile_identity.py')
GEN = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GEN)


def function(source, signature):
    if source.count(signature) != 1:
        raise ValueError('Expected unique function: ' + signature)
    begin = source.index(signature)
    opening = source.index('{', begin)
    depth = 0
    for index in range(opening, len(source)):
        depth += (source[index] == '{') - (source[index] == '}')
        if not depth:
            return source[begin:index + 1]
    raise ValueError('Unclosed function: ' + signature)


class RegistryGeneration(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='bf2oe-registry-')
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        self.manifest = self.directory / 'weapon-profiles.json'
        self.data = json.loads(GEN.MANIFEST.read_text(encoding='utf-8'))
        shutil.copytree(BUILD / 'weapon-profile-sources', self.directory / 'weapon-profile-sources')

    def load(self):
        self.manifest.write_text(json.dumps(self.data), encoding='utf-8')
        return GEN.load_registry(self.manifest)

    def test_checked_in_projection_is_exact_and_ini_only(self):
        rows = GEN.load_registry()
        self.assertEqual(GEN.render(rows), GEN.OUTPUT.read_bytes())
        self.assertTrue(all(row['profile'].endswith('/BF2OE/' + row['weapon'] + '.ini') for row in rows))
        self.assertNotIn(b'weapon.con', GEN.render(rows))
        self.assertNotIn(b'weapon.json', GEN.render(rows))

    def test_current_overlay_matches_registered_source(self):
        row = next(row for row in GEN.load_registry() if row['symbol'] == 'Mcx')
        overlay = ROOT / 'ProfileTemplates/WeaponOverlay'
        self.assertEqual((BUILD / row['source']).read_bytes(), (overlay / row['graph']).read_bytes())
        profile = BUILD / Path(row['source']).parent / 'BF2OE' / Path(row['profile']).name
        self.assertEqual(profile.read_bytes(), (overlay / row['profile']).read_bytes())

    def test_list_order_does_not_change_stable_id_or_projection(self):
        self.data['profiles'].reverse()
        self.assertEqual(GEN.render(self.load()), GEN.OUTPUT.read_bytes())

    def test_duplicate_identity_is_rejected(self):
        for field in ('id', 'symbol', 'weapon', 'graph', 'profile'):
            with self.subTest(field=field):
                original = self.data['profiles'][1][field]
                value = self.data['profiles'][0][field]
                self.data['profiles'][1][field] = value.upper() if isinstance(value, str) else value
                with self.assertRaises(ValueError):
                    self.load()
                self.data['profiles'][1][field] = original

    def test_missing_or_unknown_fields_are_rejected(self):
        self.data['profiles'][0]['guessActions'] = True
        with self.assertRaises(ValueError):
            self.load()
        del self.data['profiles'][0]['guessActions']
        del self.data['profiles'][0]['source']
        with self.assertRaises(ValueError):
            self.load()

    def test_unknown_adapter_is_not_generated(self):
        self.data['profiles'][0]['adapter'] = 'AutoAnyWeapon'
        with self.assertRaisesRegex(ValueError, 'No reviewed adapter'):
            self.load()

    def test_gap_negative_bool_and_reserved_ids_are_rejected(self):
        for value in (-1, 2, True, '0'):
            with self.subTest(value=value):
                self.data['profiles'][0]['id'] = value
                with self.assertRaises(ValueError):
                    self.load()
        self.data['profiles'][0]['id'] = 0
        self.data['profiles'][0]['symbol'] = 'Count'
        with self.assertRaises(ValueError):
            self.load()

    def test_unsafe_virtual_and_source_paths_are_rejected(self):
        for field, value in (
            ('graph', '/Objects/Weapons/Handheld/a.inc'),
            ('graph', 'Objects/Weapons/../Handheld/a.inc'),
            ('profile', 'Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/weapon.con'),
            ('profile', 'Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/weapon.json'),
            ('source', '../source.inc'),
            ('source', 'weapon-profile-sources/../source.inc'),
        ):
            with self.subTest(field=field, value=value):
                old = self.data['profiles'][0][field]
                self.data['profiles'][0][field] = value
                with self.assertRaises(ValueError):
                    self.load()
                self.data['profiles'][0][field] = old

    def test_external_source_symlink_is_rejected(self):
        external = self.directory / 'outside.inc'
        external.write_bytes(b'not an approved source')
        source = self.directory / self.data['profiles'][0]['source']
        source.unlink()
        try:
            source.symlink_to(external)
        except OSError as error:
            if getattr(error, 'winerror', None) != 1314:
                raise
            self.skipTest('Windows symlink privilege unavailable')
        with self.assertRaisesRegex(ValueError, 'inside weapon-profile-sources'):
            self.load()

    def test_missing_source_fails_instead_of_trusting_old_digest(self):
        (self.directory / self.data['profiles'][0]['source']).unlink()
        with self.assertRaises(FileNotFoundError):
            self.load()

    def test_source_edits_change_the_migration_digest_without_rebinding_the_adapter(self):
        initial = self.load()
        source = self.directory / self.data['profiles'][0]['source']
        source.write_bytes(source.read_bytes() + b'\n')
        changed = self.load()
        self.assertNotEqual(initial[0]['sha256'], changed[0]['sha256'])
        self.assertEqual(GEN.render(initial), GEN.render(changed))

    def test_check_mode_never_rewrites_stale_output(self):
        self.load()
        output = self.directory / 'Registration.h'
        output.write_bytes(b'stale\n')
        result = subprocess.run([sys.executable, str(BUILD / 'generate_weapon_profile_identity.py'),
                                 '--manifest', str(self.manifest), '--output', str(output), '--check'],
                                capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 1)
        self.assertIn('stale', result.stderr)
        self.assertEqual(output.read_bytes(), b'stale\n')

    def test_duplicate_json_key_is_rejected(self):
        self.manifest.write_text('{"schemaVersion":1,"schemaVersion":1,"profiles":[]}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'Duplicate registry key'):
            GEN.load_registry(self.manifest)

    def test_registry_addition_is_metadata_not_implicit_dispatch(self):
        new = dict(self.data['profiles'][1], id=2, symbol='Unadapted', weapon='Unadapted',
                   graph='Objects/Weapons/Handheld/Unadapted/animationsystem1p.inc',
                   profile='Objects/Weapons/Handheld/Unadapted/BF2OE/Unadapted.ini')
        self.data['profiles'].append(new)
        projected = GEN.render(self.load()).decode('ascii')
        self.assertIn('WeaponProfileCount=3u', projected)
        self.assertIn('WeaponProfileIdUnadapted=2u', projected)
        self.assertNotIn('WeaponProfileLoad', projected)
        hook = (RESOURCE / 'RuntimeBody.hpp').read_text(encoding='utf-8-sig')
        self.assertIn('WeaponProfileGraphIndex(path)==WeaponProfileIdMk47&&WeaponProfileRegistrations[WeaponProfileIdMk47].adapter==WeaponProfileAdapterMk47Native', hook)
        self.assertNotIn('WeaponProfileGraphIndex(path)>=0', hook)
        for name in ('WeaponProfileBinding.h', 'SlidePoseReference.h'):
            source = (CORE / name).read_text(encoding='utf-8-sig')
            self.assertIn('index==WeaponProfileIdMcx&&reg.adapter==WeaponProfileAdapterMcxPrivate', source)
            self.assertIn('index==WeaponProfileIdMk47&&reg.adapter==WeaponProfileAdapterMk47Native', source)

    def test_storage_iteration_and_receipt_bounds_share_count(self):
        assertions = {
            'WeaponProfileState.h': ('WeaponProfiles[WeaponProfileCount]', 'if(index>=WeaponProfileCount)return;'),
            'WeaponProfileBinding.h': ('index<WeaponProfileCount', 'if(index>=WeaponProfileCount)return false;'),
            'DefaultSideInput.h': ('index>=WeaponProfileCount',),
            'McxReloadOrdinary.h': ('r.profileIndex<WeaponProfileCount', 'r.profileIndex>=WeaponProfileCount'),
        }
        for name, expected in assertions.items():
            source = (CORE / name).read_text(encoding='utf-8-sig')
            with self.subTest(file=name):
                for token in expected:
                    self.assertIn(token, source)
                self.assertNotRegex(source, r'WeaponProfiles\[[012]\]|profileIndex\s*[<>]=?\s*2\b')


class ProductionRegistrationPaths(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if sys.platform not in ('linux', 'darwin'):
            raise unittest.SkipTest('Host shared-library fixture requires Linux/macOS; no EXE fallback')
        compiler = shlex.split(os.environ.get('CXX', 'c++'))
        if not compiler or not shutil.which(compiler[0]):
            raise RuntimeError('A host C++ compiler is required')
        resource = (RESOURCE / 'UnifiedMcxResource.hpp').read_text(encoding='utf-8-sig')
        runtime = (RESOURCE / 'RuntimeBody.hpp').read_text(encoding='utf-8-sig')
        binding = (CORE / 'WeaponProfileBinding.h').read_text(encoding='utf-8-sig')
        mcx = (CORE / 'McxM3.h').read_text(encoding='utf-8-sig')
        source = '''#include <cstring>
#include <climits>
#include <cstdint>
#define __declspec(x)
#define __thiscall
using U=unsigned int;
using u32=unsigned int;
#include "WeaponProfileState.h"
static char weaponMemory[8],templateMemory[8],vtableMemory[8],textMemory[32];
static const char* currentName;
static U currentLength,currentCapacity,currentFlags;
static void* testNameGetter(void*){return currentFlags&16?0:textMemory;}
static std::uintptr_t readIdentityCell(void* object,int offset){
 if(object==weaponMemory&&offset==0x14)return currentFlags&2?0:(std::uintptr_t)templateMemory;
 if(object==templateMemory&&offset==0)return currentFlags&4?0:(std::uintptr_t)vtableMemory;
 if(object==vtableMemory&&offset==0x28)return currentFlags&8?0:1;
 if(object==textMemory&&offset==0x14)return currentLength;
 if(object==textMemory&&offset==0x18)return currentCapacity;
 if(object==textMemory&&offset==4)return currentFlags&32?0:(std::uintptr_t)currentName;
 return 0;
}
template<class T>static T field(void* object,int offset){return (T)readIdentityCell(object,offset);}
template<class T>static T method(void*,int){return (T)testNameGetter;}
#include "WeaponTemplateName.h"
'''
        source += function(binding, 'static int WeaponProfileIndex(void* weapon)') + '\n'
        source += function(mcx, 'static bool mcx_template_name(void* w)') + '\n'
        source += function(runtime, 'static bool equals(const char* a,const char* b)') + '\n'
        for signature in ('static bool UnifiedMcxResourceGraphPath(const char* path)',
                          'static int WeaponProfileGraphIndex(const char* path)'):
            source += function(resource, signature) + '\n'
        source += '''
extern "C" int graph_index(const char* path){return WeaponProfileGraphIndex(path);}
extern "C" int mcx_request(const char* path){return UnifiedMcxResourceGraphPath(path);}
static void prepareName(const char* name,U flags,U capacity){
 currentName=name;currentLength=(U)std::strlen(name);currentFlags=flags;
 currentCapacity=capacity==UINT_MAX?(currentLength<16?15:currentLength):capacity;
 std::memset(textMemory,0,sizeof(textMemory));
 if(currentLength<16)std::memcpy(textMemory+4,name,currentLength);
}
extern "C" int template_index(const char* name,U flags,U capacity){
 prepareName(name,flags,capacity);return WeaponProfileIndex(flags&1?0:weaponMemory);
}
extern "C" int mcx_template_match(const char* name,U flags,U capacity){
 prepareName(name,flags,capacity);return mcx_template_name(flags&1?0:weaponMemory);
}
extern "C" int state_bounds(){
 for(U i=0;i<WeaponProfileCount;i++){
  WeaponProfiles[i]=WeaponProfileRecord();WeaponProfiles[i].generation=7;
  WeaponProfiles[i].status=1;WeaponProfiles[i].issued=1;WeaponProfiles[i].validated=1;
 }
 WeaponProfileInvalidate(WeaponProfileCount);WeaponProfileInvalidate(UINT_MAX);
 if(WeaponProfileReject(WeaponProfileCount,55)||WeaponProfileReject(UINT_MAX,55))return 1;
 for(U i=0;i<WeaponProfileCount;i++)if(WeaponProfiles[i].generation!=7||WeaponProfiles[i].status!=1||!WeaponProfiles[i].issued||!WeaponProfiles[i].validated)return 2;
 WeaponProfileInvalidate(WeaponProfileIdMcx);
 const WeaponProfileRecord& mcx=WeaponProfiles[WeaponProfileIdMcx];
 if(mcx.generation!=8||mcx.status||mcx.issued||mcx.validated||mcx.factory)return 3;
 if(WeaponProfileReject(WeaponProfileIdMk47,55))return 4;
 const WeaponProfileRecord& mk47=WeaponProfiles[WeaponProfileIdMk47];
 if(mk47.generation!=7||mk47.status!=2||mk47.issued||mk47.factory)return 5;
 WeaponProfiles[WeaponProfileIdMcx].generation=UINT_MAX;WeaponProfileInvalidate(WeaponProfileIdMcx);
 return WeaponProfiles[WeaponProfileIdMcx].generation==1?0:6;
}
'''
        temporary = tempfile.TemporaryDirectory(prefix='bf2oe-registry-native-')
        cls.addClassCleanup(temporary.cleanup)
        directory = Path(temporary.name)
        cpp = directory / 'fixture.cpp'
        cpp.write_text(source, encoding='utf-8')
        library = directory / ('fixture.dylib' if sys.platform == 'darwin' else 'fixture.so')
        result = subprocess.run(compiler + ['-std=c++11', '-fPIC', '-dynamiclib' if sys.platform == 'darwin' else '-shared',
                                          '-I', str(CORE), str(cpp), '-o', str(library)],
                                capture_output=True, text=True, timeout=60)
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        cls.native = ctypes.CDLL(str(library))
        for name in ('graph_index', 'mcx_request'):
            method = getattr(cls.native, name)
            method.argtypes = [ctypes.c_char_p]
            method.restype = ctypes.c_int
        cls.native.state_bounds.restype = ctypes.c_int
        for name in ('template_index', 'mcx_template_match'):
            method = getattr(cls.native, name)
            method.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint]
            method.restype = ctypes.c_int

    def test_exact_paths_aliases_case_and_slash_normalization(self):
        for row in GEN.load_registry():
            path = row['graph']
            for value in (path, path[8:], '/' + path, path.lower(), path.replace('/', '\\')):
                with self.subTest(path=value):
                    self.assertEqual(self.native.graph_index(value.encode('ascii')), row['id'])
                    self.assertEqual(self.native.mcx_request(value.encode('ascii')), int(row['symbol'] == 'Mcx'))

    def test_unknown_non_graph_and_overlong_paths_are_denied(self):
        for path in ('', 'x' * 193, 'Objects/Weapons/Handheld/Unknown/AnimationSystem1p.inc',
                     '//Objects/Weapons/Handheld/RIF_MCX_MULTI/AnimationSystem1p.inc',
                     'Objects/Weapons/Handheld/RIF_MCX_MULTI/Other.inc',
                     'Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/weapon.con',
                     'Objects/Weapons/Handheld/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini',
                     'Objects/Weapons/Handheld/usrif_mk47/animationsystem1p.inc.extra'):
            with self.subTest(path=path):
                self.assertEqual(self.native.graph_index(path.encode('ascii')), -1)
                self.assertEqual(self.native.mcx_request(path.encode('ascii')), 0)

    def test_generation_state_preserves_boundaries_and_wrap_rules(self):
        self.assertEqual(self.native.state_bounds(), 0)

    def test_named_template_ids_case_length_and_wrong_weapon(self):
        for name, expected in ((b'RIF_MCX_MULTI', 0), (b'rif_mcx_multi', 0),
                               (b'usrif_mk47', 1), (b'USRIF_MK47', 1),
                               (b'RIF_MCX_MULTX', -1), (b'RIF_MCX_MULTI_extra', -1),
                               (b'', -1), (b'OtherWeapon', -1), (b'x' * 96, -1)):
            with self.subTest(name=name):
                self.assertEqual(self.native.template_index(name, 0, 0xffffffff), expected)
                self.assertEqual(self.native.mcx_template_match(name, 0, 0xffffffff), int(expected == 0))

    def test_null_template_boundaries_and_invalid_native_string_are_denied(self):
        for flags, capacity in ((1, 15), (2, 15), (4, 15), (8, 15), (16, 15),
                                (32, 16), (0, 2), (0, 4097)):
            with self.subTest(flags=flags, capacity=capacity):
                self.assertEqual(self.native.template_index(b'RIF_MCX_MULTI', flags, capacity), -1)
                self.assertEqual(self.native.mcx_template_match(b'RIF_MCX_MULTI', flags, capacity), 0)
        self.assertEqual(self.native.template_index(b'RIF_MCX_MULTI', 0, 16), 0)


if __name__ == '__main__':
    unittest.main(verbosity=2)
