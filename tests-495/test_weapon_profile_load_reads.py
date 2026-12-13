"""Exercise production resource readers through a fake VFS in a temporary DLL."""
from pathlib import Path
import argparse
import contextlib
import ctypes
import os
import re
import shutil
import subprocess
import tempfile
import unittest
import zipfile


ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / 'work/native/action_core'
RESOURCE = ROOT / 'work/native/custom_kit_p349'
MCX = 'Objects/Weapons/Handheld/RIF_MCX_MULTI'
MK47 = 'Objects/Weapons/Handheld/usrif_mk47'
ORDINARY = 'Objects/Weapons/Handheld/OrdinaryFixture'
MCX_GRAPH = MCX + '/AnimationSystem1p.inc'
MK47_GRAPH = MK47 + '/animationsystem1p.inc'
MCX_MESH = MCX + '/Meshes/rif_mcx_multi.bundledmesh'
OBJECTS = None


def profile_path(directory):
    return directory + '/BF2OE/' + directory.rsplit('/', 1)[-1] + '.ini'


def function(source, name):
    pattern = r'^(?:static|extern "C")\s+[^\n]*\b' + re.escape(name) + r'\([^;\n]*\)\s*\{'
    starts = list(re.finditer(pattern, source, re.M))
    if len(starts) != 1:
        raise ValueError('Expected one function definition: ' + name)
    start = starts[0]
    depth = 1
    for position in range(start.end(), len(source)):
        depth += (source[position] == '{') - (source[position] == '}')
        if not depth:
            return source[start.start():position + 1]
    raise ValueError('Unclosed function: ' + name)


VFS_DOUBLE = r'''
#include <map>
#include <string>
#include <vector>
#include <algorithm>
#include <cstring>
using U=unsigned int;
using B=unsigned char;
#include "WeaponProfileState.h"
#include "WeaponProfileTweakName.h"
#define FIXTURE_EXPORT extern "C" __declspec(dllexport)
static bool equals(const char* a,const char* b){return WeaponProfile::EqualCommand(a,b);}

struct File {
 std::vector<B> bytes;
 U opens,reads,closes;
 bool present,overRead;
};
struct OpenFile {File* file;size_t position;};
static std::map<std::string,File> mounted;
static bool unavailable;
static U parseCalls;
static char fileSystem;
static std::string key(const char* path){
 std::string result(path);
 for(char& c:result)c=c=='\\'?'/':WeaponProfile::Fold(c);
 if(!result.empty()&&result[0]=='/')result.erase(0,1);
 if(result.compare(0,8,"objects/")==0)result.erase(0,8);
 return result;
}
static void* WeaponProfileVfs(){return unavailable?nullptr:&fileSystem;}
static void* WeaponProfileOpen(void* fs,const char* path){
 if(fs!=&fileSystem)return nullptr;
 File& file=mounted[key(path)];++file.opens;
 return file.present?new OpenFile{&file,0}:nullptr;
}
static U WeaponProfileRead(void* handle,void* destination,U count){
 auto& open=*static_cast<OpenFile*>(handle);
 ++open.file->reads;
 if(open.file->overRead)return count+1;
 size_t copied=(std::min)(open.file->bytes.size()-open.position,(size_t)count);
 if(copied){std::memcpy(destination,open.file->bytes.data()+open.position,copied);open.position+=copied;}
 return (U)copied;
}
static void WeaponProfileClose(void* handle){
 auto* open=static_cast<OpenFile*>(handle);++open->file->closes;delete open;
}
static bool ObservedParse(WeaponProfile::Parser& parser,const char* bytes,U count,WeaponProfile::Profile& profile){
 ++parseCalls;
 return parser.Read(bytes,count,profile);
}
FIXTURE_EXPORT void fixture_mount(const char* path,const B* bytes,U count){
 File& file=mounted[key(path)];
 file.present=true;
 file.bytes.assign(bytes,bytes+count);
}
FIXTURE_EXPORT void fixture_unmount(const char* path){mounted[key(path)].present=false;}
FIXTURE_EXPORT void fixture_overread(const char* path){mounted[key(path)].overRead=true;}
FIXTURE_EXPORT void fixture_vfs_unavailable(U value){unavailable=value!=0;}
FIXTURE_EXPORT U fixture_counter(const char* path,U counter){
 const File& file=mounted[key(path)];
 return counter==0?file.opens:counter==1?file.reads:file.closes;
}
FIXTURE_EXPORT U fixture_parse_calls(){return parseCalls;}
'''


GRAPH_DOUBLE = r'''
FIXTURE_EXPORT void fixture_reset(){
 mounted.clear();unavailable=false;parseCalls=0;
 WeaponProfileDebug=WeaponProfileDebugData();
 WeaponProfileLocation=WeaponProfileLocationData();
 UnifiedMcxResourceDebug=UnifiedMcxResourceStats();
 for(auto& profile:WeaponProfiles)profile=WeaponProfileRecord();
 AmmoProfile::count=0;AmmoProfile::crawlOverrides=0;AmmoProfile::adsReloadDisabled=0;AmmoProfile::debug=AmmoProfile::Diagnostics();
}
FIXTURE_EXPORT U fixture_load_profile(U index){
 WeaponProfileInvalidate(index);
 return WeaponProfileLoad(index);
}
FIXTURE_EXPORT U fixture_action_reason(){return WeaponProfileDebug.reason;}
'''


LOADER_DOUBLE = r'''
#include <cstdint>
struct Str {};
using Ctor=void (*)(Str*,const char*);
using Dtor=void (*)(Str*);
using Load=U (*)(void*,U,U,U,U,U,U,U,U,U,U);
static bool Busy,CustomKitP349Enabled;
static U UnifiedMcxResourceIssued;
static struct {U loads,hudMain,originalResult,closed,busy;char lastPath[192];} CustomKitP349ExternalTrace;
static bool hudMain(const char*){return false;}
static void bootstrap(void*){}
static char factoryTokens[2];
static void* activeFactory;
static void* WeaponProfileLoadingFactory(){return activeFactory;}
static U NativeLoad(void*,U,U,U,U,U,U,U,U,U,U);
static Load CustomKitP349OriginalLoad=NativeLoad;
static std::string scripts[2],nestedProfilePath;
static std::vector<B> nestedProfile;
static bool nestNext;
static bool switchFactoryOnLoad;
static U loaderResult;
struct CapturedCall {U script,mcxAmmo,mk47Ammo,ordinaryAmmo;};
static std::vector<CapturedCall> calls;
static bool copyString(const Str* token,char* destination,U limit){
 auto index=reinterpret_cast<std::uintptr_t>(token);
 if(index<1||index>2||scripts[index-1].size()>=limit)return false;
 std::memcpy(destination,scripts[index-1].c_str(),scripts[index-1].size()+1);
 return true;
}
static U FixtureAmmo(const char* name){return AmmoProfile::Lookup(name,(U)std::strlen(name));}
'''


DISPATCH_DOUBLE = r'''
static U NativeLoad(void*,U script,U,U,U,U,U,U,U,U,U){
 calls.push_back({script,FixtureAmmo("RIF_MCX_MULTI"),FixtureAmmo("usrif_mk47"),FixtureAmmo("OrdinaryFixture")});
 if(nestNext){
  nestNext=false;
  if(!nestedProfilePath.empty())fixture_mount(nestedProfilePath.c_str(),nestedProfile.data(),(U)nestedProfile.size());
  void* outer=activeFactory;
  activeFactory=&factoryTokens[1];
  CustomKitP349LoadHook(nullptr,nullptr,2,0,0,0,0,0,0,0,0,0);
  activeFactory=outer;
 }
 if(switchFactoryOnLoad)activeFactory=&factoryTokens[1];
 return loaderResult;
}
FIXTURE_EXPORT void fixture_reset_dispatch(){
 fixture_reset();calls.clear();nestNext=false;loaderResult=1;
 switchFactoryOnLoad=false;
 activeFactory=nullptr;UnifiedMcxResourceIssued=0;
}
FIXTURE_EXPORT U fixture_load_script(const char* path){
 scripts[0]=path;
 activeFactory=&factoryTokens[0];
 return CustomKitP349LoadHook(nullptr,nullptr,1,0,0,0,0,0,0,0,0,0);
}
FIXTURE_EXPORT void fixture_set_nested(const char* script,const char* profile,const B* bytes,U size){
 scripts[1]=script;
 nestNext=true;
 nestedProfilePath=profile;
 nestedProfile.assign(bytes,bytes+size);
}
FIXTURE_EXPORT void fixture_set_loader_result(U result){loaderResult=result;}
FIXTURE_EXPORT void fixture_switch_factory_on_load(){switchFactoryOnLoad=true;}
FIXTURE_EXPORT U fixture_calls(){return (U)calls.size();}
FIXTURE_EXPORT U fixture_call_script(U index){return calls[index].script;}
FIXTURE_EXPORT U fixture_call_ammo(U index,U weapon){return weapon==0?calls[index].mcxAmmo:weapon==1?calls[index].mk47Ammo:calls[index].ordinaryAmmo;}
FIXTURE_EXPORT U fixture_ammo(const char* weapon){return FixtureAmmo(weapon);}
FIXTURE_EXPORT U fixture_crawl(const char* weapon){return AmmoProfile::LookupCrawl(weapon,(U)std::strlen(weapon));}
FIXTURE_EXPORT U fixture_ads_reload(const char* weapon){return AmmoProfile::AdsReloadAllowed(weapon,(U)std::strlen(weapon));}
FIXTURE_EXPORT U fixture_ads_disabled_count(){return AmmoProfile::adsReloadDisabled;}
FIXTURE_EXPORT U fixture_lens_effects(const char* weapon){
 const auto found=AmmoProfile::FindWeapon(weapon,(U)std::strlen(weapon));
 return found.source&&!found.conflict?found.source->settings.effects:0;
}
FIXTURE_EXPORT U fixture_ammo_reason(){return AmmoProfile::debug.lastError;}
FIXTURE_EXPORT U fixture_observer_reads(U ammo){return ammo?AmmoProfile::debug.reads:WeaponProfileDebug.reads;}
FIXTURE_EXPORT U fixture_location_stage(){return WeaponProfileLocation.stage;}
FIXTURE_EXPORT U fixture_location_offset(){return WeaponProfileLocation.byteOffset;}
FIXTURE_EXPORT U fixture_location_line(){return WeaponProfileLocation.line;}
FIXTURE_EXPORT U fixture_location_column(){return WeaponProfileLocation.column;}
FIXTURE_EXPORT U fixture_parse_diagnostic(const char* bytes,U size,U field){
 WeaponProfile::Parser parser;
 WeaponProfile::Profile profile;
 if(parser.Read(bytes,size,profile))return 0;
 return field==0?parser.errorAt:field==1?parser.errorLine:parser.errorColumn;
}
FIXTURE_EXPORT U fixture_generation(U index){return WeaponProfiles[index].generation;}
FIXTURE_EXPORT U fixture_issued(U index){return WeaponProfiles[index].issued;}
FIXTURE_EXPORT U fixture_mcx_issued(){return UnifiedMcxResourceIssued;}
FIXTURE_EXPORT U fixture_mcx_reason(){return UnifiedMcxResourceDebug.reason;}
FIXTURE_EXPORT U fixture_factory(U index){
 void* value=WeaponProfiles[index].factory;
 return value==&factoryTokens[0]?1:value==&factoryTokens[1]?2:0;
}
'''


def graph_source(shared_dispatch=False):
    source = (RESOURCE / 'UnifiedMcxResource.hpp').read_text(encoding='utf-8-sig')
    if shared_dispatch:
        observer = (CORE / 'AmmoProfileResource.hpp').read_text(encoding='utf-8-sig')
        observer_include = '#include "../action_core/AmmoProfileResource.hpp"'
        if observer_include in source:
            source = source.replace(observer_include, observer, 1)
        else:
            source += '\n' + observer
    for name in ('WeaponProfileVfs', 'WeaponProfileOpen', 'WeaponProfileRead', 'WeaponProfileClose'):
        source = source.replace(function(source, name), '', 1)
    count = source.count('parser.Read(')
    if count != 1:
        raise ValueError('Expected one production profile parser entry')
    source = source.replace('parser.Read(', 'ObservedParse(parser,', 1)
    return VFS_DOUBLE + source + GRAPH_DOUBLE


def dispatch_source():
    runtime = (RESOURCE / 'RuntimeBody.hpp').read_text(encoding='utf-8-sig')
    binding = (CORE / 'WeaponProfileBinding.h').read_text(encoding='utf-8-sig')
    return '\n'.join((graph_source(True), LOADER_DOUBLE, function(binding, 'WeaponProfileComplete'),
                      function(runtime, 'CustomKitP349LoadHook'), DISPATCH_DOUBLE))


def msvc_x64():
    installer = (Path(os.environ['ProgramFiles(x86)']) /
                 'Microsoft Visual Studio/Installer/vswhere.exe')
    install = subprocess.check_output(
        [installer, '-latest', '-products', '*', '-requires',
         'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'],
        text=True).strip()
    vcvars = Path(install) / 'VC/Auxiliary/Build/vcvarsall.bat'
    if not vcvars.is_file():
        raise RuntimeError('An installed Visual Studio x64 C++ toolchain is required.')
    env = {**os.environ, 'BF2OE_PROFILE_FIXTURE_VCVARS': str(vcvars)}
    result = subprocess.run('cmd.exe /d /u /c call "%BF2OE_PROFILE_FIXTURE_VCVARS%" x64 && set',
                            env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=True)
    for line in result.stdout.decode('utf-16-le').splitlines():
        name, sep, value = line.partition('=')
        if sep and name:
            env[name] = value
    return env


@contextlib.contextmanager
def compile_fixture(source):
    parent = ROOT / 'temp'
    parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='weapon-profile-vfs-', dir=parent) as own:
        directory = Path(own)
        cpp = directory / 'fixture.cpp'
        cpp.write_text(source, encoding='utf-8')
        library = directory / 'fixture.dll'
        env = msvc_x64()
        path = next(value for key, value in reversed(tuple(env.items())) if key.upper() == 'PATH')
        compiler = shutil.which('cl.exe', path=path)
        if not compiler:
            raise RuntimeError('The Visual Studio x64 C++ compiler was not found.')
        result = subprocess.run(
            [compiler, '/nologo', '/LD', '/EHsc', '/std:c++14', '/utf-8', '/MT',
             '/I' + str(CORE), '/I' + str(RESOURCE), str(cpp), '/Fe:' + str(library)],
            cwd=directory, env=env, capture_output=True, text=True, errors='replace')
        if result.returncode:
            raise RuntimeError(result.stdout + result.stderr)
        native = ctypes.CDLL(str(library))
        try:
            yield native
        finally:
            import _ctypes
            _ctypes.FreeLibrary(native._handle)


class ResourceReads(unittest.TestCase):
    @classmethod
    def open_fixture(cls, source):
        cls.native = cls.enterClassContext(compile_fixture(source))
        u = ctypes.c_uint
        c = ctypes.c_char_p
        cls.native.fixture_mount.argtypes = [c, c, u]
        cls.native.fixture_counter.argtypes = [c, u]
        cls.native.fixture_unmount.argtypes = [c]
        cls.native.fixture_overread.argtypes = [c]
        cls.native.fixture_load_profile.argtypes = [u]

    def setUp(self):
        self.native.fixture_reset()
        self.mount_defaults()

    def mount_defaults(self):
        source = ROOT / 'build-tools/weapon-profile-sources'
        self.mcx_graph = (source / 'RIF_MCX_MULTI/AnimationSystem1p.inc').read_bytes()
        self.mk47_graph = (source / 'usrif_mk47/animationsystem1p.inc').read_bytes()
        self.mount(MCX_GRAPH, self.mcx_graph)
        self.mount(MK47_GRAPH, self.mk47_graph)
        self.mount(profile_path(MCX), b'rem default MCX profile\n')
        self.mount(profile_path(MK47), b'rem default MK47 profile\n')

    def mount(self, path, content):
        self.native.fixture_mount(path.encode('ascii'), content, len(content))

    def counter(self, path, counter=0):
        return self.native.fixture_counter(path.encode('ascii'), counter)

    def assert_mesh_unopened(self):
        self.assertEqual([self.counter(MCX_MESH, count) for count in range(3)], [0, 0, 0])


class ProfileReads(ResourceReads):
    @classmethod
    def setUpClass(cls):
        cls.open_fixture(graph_source())

    def test_profiles_read_once_without_opening_graphs(self):
        for index, directory in enumerate((MCX, MK47)):
            with self.subTest(weapon=directory):
                self.setUp()
                self.assertEqual(self.native.fixture_load_profile(index), 1)
                self.assertEqual(self.counter(profile_path(directory)), 1)
                self.assertEqual(self.native.fixture_parse_calls(), 1)
                self.assertEqual([self.counter(path) for path in (MCX_GRAPH, MK47_GRAPH)], [0, 0])
                self.assert_mesh_unopened()

    def test_missing_and_invalid_vfs_reads_are_closed_correctly(self):
        profile = profile_path(MCX)
        self.native.fixture_unmount(profile.encode('ascii'))
        self.assertEqual(self.native.fixture_load_profile(0), 0)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.counter(profile, 2), 0)
        self.setUp()
        self.native.fixture_overread(profile.encode('ascii'))
        self.assertEqual(self.native.fixture_load_profile(0), 0)
        self.assertEqual(self.native.fixture_action_reason(), 1)
        self.assertEqual(self.counter(profile, 2), 1)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assert_mesh_unopened()


class DispatchReads(ResourceReads):
    @classmethod
    def setUpClass(cls):
        cls.open_fixture(dispatch_source())
        cls.native.fixture_load_script.argtypes = [ctypes.c_char_p]
        cls.native.fixture_ammo.argtypes = [ctypes.c_char_p]
        cls.native.fixture_crawl.argtypes = [ctypes.c_char_p]
        cls.native.fixture_ads_reload.argtypes = [ctypes.c_char_p]
        cls.native.fixture_lens_effects.argtypes = [ctypes.c_char_p]
        cls.native.fixture_set_nested.argtypes = [ctypes.c_char_p, ctypes.c_char_p,
                                                  ctypes.c_char_p, ctypes.c_uint]
        cls.native.fixture_parse_diagnostic.argtypes = [ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint]

    def setUp(self):
        self.native.fixture_reset_dispatch()
        self.mount_defaults()

    @staticmethod
    def enabled_profile(chamber='on', directives=''):
        text = f'Ammo.chamber {chamber}\n{directives}'
        return text.encode('ascii')

    def load(self, path):
        return self.native.fixture_load_script(path.encode('ascii'))

    def ammo(self, weapon):
        return self.native.fixture_ammo(weapon.encode('ascii'))

    def nested(self, script, profile='', content=b''):
        self.native.fixture_set_nested(script.encode('ascii'), profile.encode('ascii'), content, len(content))

    def test_mcx_action_registration_does_not_read_visual_model(self):
        cases = [('no mesh', {}), ('edited mesh', {MCX_MESH: b'fixture model with another optic'})]
        if OBJECTS is not None:
            with zipfile.ZipFile(OBJECTS) as bundle:
                entries = {entry.lower(): entry for entry in bundle.namelist()}
                installed = {
                    path: bundle.read(entries[path.removeprefix('Objects/').lower()])
                    for path in (MCX_MESH, MCX_GRAPH, profile_path(MCX))
                }
                installed[profile_path(MCX)] = (
                    ROOT / 'build-tools/weapon-profile-sources/RIF_MCX_MULTI/BF2OE/RIF_MCX_MULTI.ini'
                ).read_bytes()
                cases.append(('installed graph and mesh with current MCX INI', installed))

        for label, files in cases:
            with self.subTest(mesh=label):
                self.setUp()
                for path, content in files.items():
                    self.mount(path, content)
                self.assertEqual(self.load(MCX_GRAPH), 1)
                self.assert_mesh_unopened()
                self.assertEqual(self.counter(MCX_GRAPH), 0)
                self.assertEqual(self.native.fixture_parse_calls(), 1)
                self.assertEqual(self.native.fixture_calls(), 1)
                self.assertEqual(self.native.fixture_mcx_issued(), 1)
                self.assertEqual(self.native.fixture_mcx_reason(), 0)
                self.assertEqual(self.native.fixture_issued(0), 1)
                self.assertEqual(self.native.fixture_factory(0), 1)

    def test_ordinary_observer_uses_one_read_and_no_action_receipt(self):
        profile = profile_path(ORDINARY)
        self.mount(profile, self.enabled_profile())
        tweak = ORDINARY + '/OrdinaryFixture.tweak'
        self.mount(tweak, b'ObjectTemplate.create GenericFireArm OrdinaryFixture\n')
        self.assertEqual(self.load(tweak), 1)
        self.assertEqual(self.counter(tweak), 1)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.counter(profile, 2), 1)
        self.assertEqual(self.native.fixture_parse_calls(), 1)
        self.assertEqual(self.native.fixture_calls(), 1)
        self.assertEqual(self.native.fixture_call_ammo(0, 2), 2)
        self.assertEqual(self.ammo('OrdinaryFixture'), 2)
        self.assertEqual(self.native.fixture_generation(0), 0)
        self.assertEqual(self.native.fixture_generation(1), 0)

    def test_ordinary_wrapper_uses_the_same_tweak_stem(self):
        profile = profile_path(ORDINARY)
        wrapper = ORDINARY + '/OrdinaryFixture.con'
        tweak = ORDINARY + '/OrdinaryFixture.tweak'
        self.mount(profile, self.enabled_profile())
        self.mount(tweak, b'ObjectTemplate.create GenericFireArm CustomTemplateName\n')
        self.mount(wrapper, b'include OrdinaryFixture.tweak\n')
        self.assertEqual(self.load(wrapper), 1)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual((self.counter(wrapper), self.counter(tweak)), (1, 1))
        self.assertEqual(self.ammo('CustomTemplateName'), 2)

    def test_crawl_overrides_use_the_existing_read_for_ordinary_and_registered_weapons(self):
        ordinary = ORDINARY + '/OrdinaryFixture.tweak'
        for directory, script, weapon in ((ORDINARY, ordinary, 'OrdinaryFixture'),
                                           (MCX, MCX_GRAPH, 'RIF_MCX_MULTI'),
                                           (MK47, MK47_GRAPH, 'usrif_mk47')):
            with self.subTest(weapon=weapon):
                self.setUp()
                if directory == ORDINARY:
                    self.mount(ordinary, b'ObjectTemplate.create GenericFireArm OrdinaryFixture\n')
                profile = profile_path(directory)
                for i, (directive, mode) in enumerate((('2', 3), ('0', 1), ('1', 2), ('', 0), ('3', 0)), 1):
                    self.mount(profile, ('Crawl.mode ' + directive + '\n').encode('ascii'))
                    self.assertEqual(self.load(script), 1)
                    self.assertEqual(self.native.fixture_crawl(weapon.encode('ascii')), mode)
                    self.assertEqual(self.counter(profile), i)
                    self.assertEqual(self.native.fixture_parse_calls(), i)

    def test_ads_reload_uses_existing_profile_reads_for_ordinary_and_registered_weapons(self):
        ordinary = ORDINARY + '/OrdinaryFixture.tweak'
        for directory, script, weapon in ((ORDINARY, ordinary, b'OrdinaryFixture'),
                                           (MCX, MCX_GRAPH, b'RIF_MCX_MULTI'),
                                           (MK47, MK47_GRAPH, b'usrif_mk47')):
            with self.subTest(weapon=weapon):
                self.setUp()
                if directory == ORDINARY:
                    self.mount(ordinary, b'ObjectTemplate.create GenericFireArm OrdinaryFixture\n')
                profile = profile_path(directory)
                for i, (directive, allowed) in enumerate((('off', 0), ('on', 1), ('off', 0),
                                                           ('', 1), ('off', 0), ('invalid', 1)), 1):
                    self.mount(profile, ('Reload.ads ' + directive + '\n').encode('ascii'))
                    self.assertEqual(self.load(script), 1)
                    self.assertEqual(self.native.fixture_ads_reload(weapon), allowed)
                    self.assertEqual(self.native.fixture_ads_disabled_count(), 1 - allowed)
                    self.assertEqual(self.counter(profile), i)
                    self.assertEqual(self.native.fixture_parse_calls(), i)
                self.mount(profile, b'Reload.ads off\n')
                self.assertEqual(self.load(script), 1)
                self.native.fixture_unmount(profile.encode('ascii'))
                self.assertEqual(self.load(script), 1)
                self.assertEqual(self.native.fixture_ads_reload(weapon), 1)
                self.assertEqual(self.native.fixture_ads_disabled_count(), 0)
                self.assertEqual(self.counter(profile), 8)
                self.assertEqual(self.native.fixture_parse_calls(), 7)

    def test_headerless_registered_profiles_use_registered_identity(self):
        for index, directory, graph, name in (
                (0, MCX, MCX_GRAPH, 'RIF_MCX_MULTI'), (1, MK47, MK47_GRAPH, 'usrif_mk47')):
            with self.subTest(weapon=name):
                self.setUp()
                profile = profile_path(directory)
                tweak = directory + '/' + name + '.tweak'
                self.mount(profile, b'Ammo.chamber on\n')
                self.assertEqual(self.load(graph), 1)
                self.assertEqual((self.counter(profile), self.native.fixture_parse_calls(),
                                  self.native.fixture_calls(), self.counter(tweak)), (1, 1, 1, 0))
                self.assertEqual(self.native.fixture_issued(index), 1)
                self.assertEqual(self.ammo(name), 2)
                self.mount(profile, b'WeaponProfile.weapon WrongTemplate\nAmmo.chamber on\n')
                self.assertEqual(self.load(graph), 1)
                self.assertEqual(self.native.fixture_issued(index), 0)
                self.assertEqual(self.ammo('WrongTemplate'), 0)
                self.assertEqual(self.native.fixture_calls(), 2)
                self.assertEqual(self.native.fixture_action_reason(), 6)

    def test_headerless_tweaks_bind_their_actual_template_in_multi_variant_folder(self):
        cases = (
            ('OrdinaryFixture', 'ActualFirstTemplate', 'on', 2),
            ('AnotherVariant', 'ActualSecondTemplate', 'off', 1),
        )
        for stem, template, chamber, result in cases:
            with self.subTest(stem=stem):
                path = ORDINARY + '/' + stem + '.tweak'
                profile = ORDINARY + '/BF2OE/' + stem + '.ini'
                self.mount(path, b'rem comment in a legacy encoding \xc4\xe3\xba\xc3\r\n'
                           b'beginRem\nObjectTemplate.activeSafe GenericFireArm Suppressed\nendRem\n'
                           b'  ObjectTemplate.activate SafeValue\n'
                           b'  objecttemplate.Activesafe genericfirearm "' + template.encode('ascii') + b'"\r'
                           b'ObjectTemplate.activeSafe Sound FxCandidate\n'
                           b'ObjectTemplate.activeSafe GenericFireArm ' + template.encode('ascii'))
                self.mount(profile, f'Ammo.chamber {chamber}\n'.encode('ascii'))
                alias = ('/' + path.removeprefix('Objects/')).upper().replace('/', '\\')
                self.assertEqual(self.load(alias), 1)
                self.assertEqual((self.counter(profile), self.counter(path), self.counter(path, 2)), (1, 1, 1))
                self.assertEqual(self.ammo(template.swapcase()), result)
                self.assertEqual(self.ammo(stem), 0)
        self.assertEqual(self.native.fixture_parse_calls(), 2)
        self.assertEqual(self.native.fixture_calls(), 2)

    def test_headerless_wrapper_requires_actual_same_stem_include(self):
        profile = profile_path(ORDINARY)
        tweak = ORDINARY + '/OrdinaryFixture.tweak'
        wrapper = ORDINARY + '/OrdinaryFixture.con'
        self.mount(profile, b'Ammo.chamber on\n')
        self.mount(tweak, b'ObjectTemplate.create GenericFireArm ActualTemplate\n')
        self.mount(wrapper, b'rem include Wrong.tweak\ninclude ".\\ordinaryfixture.TWEAK"\n')
        self.assertEqual(self.load(wrapper), 1)
        self.assertEqual((self.counter(profile), self.counter(wrapper), self.counter(tweak)), (1, 1, 1))
        self.assertEqual(self.ammo('ActualTemplate'), 2)
        self.assertEqual(self.ammo('OrdinaryFixture'), 0)
        for body in (b'include AnotherVariant.tweak\n',
                     b'include OrdinaryFixture.tweak\ninclude AnotherVariant.tweak\n',
                     b'if v_debug\ninclude OrdinaryFixture.tweak\nendif\n'):
            with self.subTest(wrapper=body):
                self.setUp()
                self.mount(profile, b'Ammo.chamber on\n')
                self.mount(tweak, b'ObjectTemplate.create GenericFireArm ActualTemplate\n')
                self.mount(wrapper, body)
                self.assertEqual(self.load(wrapper), 1)
                self.assertEqual((self.counter(profile), self.counter(wrapper), self.counter(tweak)), (1, 1, 0))
                self.assertEqual(self.ammo('ActualTemplate'), 0)
                self.assertEqual(self.native.fixture_parse_calls(), 1)
                self.assertEqual(self.native.fixture_calls(), 1)

    def test_headerless_tweak_rejects_missing_or_ambiguous_declaration(self):
        profile = profile_path(ORDINARY)
        tweak = ORDINARY + '/OrdinaryFixture.tweak'
        for invalid in (b'ObjectTemplate.create Sound Nope\n',
                        b'ObjectTemplate.create GenericFireArm ActualTemplate\n'
                        b'ObjectTemplate.activeSafe GenericFireArm DifferentTemplate\n',
                        b'beginRem\nObjectTemplate.create GenericFireArm ActualTemplate\nendRem\n',
                        b'if v_debug\nObjectTemplate.create GenericFireArm ActualTemplate\nendif\n'):
            with self.subTest(tweak=invalid):
                self.setUp()
                self.mount(profile, b'Ammo.chamber on\n')
                self.mount(tweak, invalid)
                self.assertEqual(self.load(tweak), 1)
                self.assertEqual((self.counter(profile), self.counter(tweak), self.counter(tweak, 2)), (1, 1, 1))
                self.assertEqual(self.ammo('ActualTemplate'), 0)
                self.assertEqual(self.ammo('OrdinaryFixture'), 0)
                self.assertEqual(self.native.fixture_parse_calls(), 1)
                self.assertEqual(self.native.fixture_calls(), 1)

    def test_headerless_installed_xm4_variants_match_their_actual_lens_identity(self):
        if OBJECTS is None:
            self.skipTest('use --objects-zip to exercise the actual mounted XM4 files')
        directory = 'Weapons/Handheld/bocw_xm4/'
        with zipfile.ZipFile(OBJECTS) as bundle:
            entries = {entry.lower(): entry for entry in bundle.namelist()}
            for stem in ('bocw_xm4', 'bocw_xm4_holoscout', 'bocw_xm4_holoscout_agsup'):
                ini = directory + 'BF2OE/' + stem + '.ini'
                tweak = directory + stem + '.tweak'
                wrapper = directory + stem + '.con'
                with self.subTest(stem=stem):
                    if any(path.lower() not in entries for path in (ini, tweak, wrapper)):
                        self.skipTest('the mounted object bundle does not contain the XM4 variant')
                    profile = bundle.read(entries[ini.lower()]).splitlines(keepends=True)
                    profile = b''.join(line for line in profile
                                       if not line.lstrip().lower().startswith(b'weaponprofile.'))
                    self.mount(ini, profile)
                    self.mount(tweak, bundle.read(entries[tweak.lower()]))
                    self.mount(wrapper, bundle.read(entries[wrapper.lower()]))
                    self.assertEqual(self.load(wrapper), 1)
                    self.assertEqual(self.native.fixture_lens_effects(stem.encode('ascii')), 3)
                    self.assertEqual((self.counter(ini), self.counter(wrapper), self.counter(tweak)), (1, 1, 1))
            self.assertEqual(self.native.fixture_calls(), 3)
            self.assertEqual(self.native.fixture_parse_calls(), 3)

    def test_installed_legacy_mk47_and_xm4_profiles_do_not_block_native_load(self):
        if OBJECTS is None:
            self.skipTest('use --objects-zip to exercise the actual mounted legacy files')
        with zipfile.ZipFile(OBJECTS) as bundle:
            entries = {entry.casefold(): entry for entry in bundle.namelist()}
            mk47 = profile_path(MK47).removeprefix('Objects/')
            native_modes = [
                ('usrif_mk47', mk47, MK47_GRAPH),
                *((stem, f'Weapons/Handheld/bocw_xm4/BF2OE/{stem}.ini',
                   f'Weapons/Handheld/bocw_xm4/{stem}.con')
                  for stem in ('bocw_xm4', 'bocw_xm4_holoscout', 'bocw_xm4_holoscout_agsup')),
            ]
            for weapon, path, native in native_modes:
                with self.subTest(weapon=weapon):
                    self.setUp()
                    if path.casefold() not in entries:
                        self.skipTest('the mounted object bundle lacks this INI')
                    source = bundle.read(entries[path.casefold()])
                    if not any(line.lstrip().lower().startswith(b'weaponprofile.') for line in source.splitlines()):
                        self.skipTest('the mounted INI was already migrated')
                    self.mount(path, source)
                    self.assertEqual(self.load(native), 1)
                    self.assertEqual(self.counter(path), 1)
                    self.assertEqual(self.native.fixture_calls(), 1)
                    self.assertEqual(self.native.fixture_parse_calls(), 1)
                    self.assertEqual(self.native.fixture_lens_effects(weapon.encode('ascii')), 0)
                    self.assertEqual(self.ammo(weapon), 0)
                    self.assertEqual(self.native.fixture_issued(1), 0)
                    self.assertEqual(self.native.fixture_ammo_reason(), 6)

    def test_legacy_profiles_are_not_opened_when_ini_is_missing(self):
        for directory, graph, template in (
                (MCX, MCX_GRAPH, 'RIF_MCX_MULTI'),
                (ORDINARY, ORDINARY + '/OrdinaryFixture.tweak', 'OrdinaryFixture')):
            with self.subTest(template=template):
                self.setUp()
                legacy = directory + '/BF2OE/weapon.con'
                self.native.fixture_unmount(profile_path(directory).encode('ascii'))
                self.mount(legacy, self.enabled_profile())
                self.assertEqual(self.load(graph), 1)
                self.assertEqual(self.counter(profile_path(directory)), 1)
                self.assertEqual(self.counter(legacy), 0)
                self.assertEqual(self.native.fixture_parse_calls(), 0)
                self.assertEqual(self.ammo(template), 0)
                self.assertEqual(self.native.fixture_issued(0), 0)

    def test_ordinary_animation_include_does_not_probe_a_profile(self):
        self.mount(profile_path(ORDINARY), self.enabled_profile())
        self.assertEqual(self.load(ORDINARY + '/OrdinaryFixture.inc'), 1)
        self.assertEqual(self.counter(profile_path(ORDINARY)), 0)
        self.assertEqual(self.native.fixture_parse_calls(), 0)

    def test_registered_observers_share_read_and_parse_with_mount_aliases(self):
        for index, directory, graph, weapon in (
                (0, MCX, MCX_GRAPH, 'RIF_MCX_MULTI'), (1, MK47, MK47_GRAPH, 'usrif_mk47')):
            with self.subTest(weapon=weapon):
                self.setUp()
                profile = profile_path(directory)
                self.mount(profile, self.enabled_profile())
                alias = ('/' + graph.removeprefix('Objects/')).lower().replace('/', '\\')
                self.assertEqual(self.load(alias), 1)
                self.assertEqual(self.counter(profile), 1)
                self.assertEqual(self.counter(profile, 2), 1)
                self.assertEqual(self.counter(graph), 0)
                self.assertEqual(self.native.fixture_parse_calls(), 1)
                self.assertEqual([self.native.fixture_observer_reads(i) for i in range(2)], [1, 1])
                self.assertEqual(self.native.fixture_calls(), 1)
                self.assertEqual(self.native.fixture_call_ammo(0, index), 2)
                self.assertEqual(self.native.fixture_issued(index), 1)
                self.assertEqual(self.native.fixture_factory(index), 1)

    def test_graph_edits_do_not_preempt_the_native_loader(self):
        for index, graph, original in ((0, MCX_GRAPH, self.mcx_graph), (1, MK47_GRAPH, self.mk47_graph)):
            with self.subTest(graph=graph):
                self.setUp()
                self.mount(graph, b'rem customized\r\n' + original.replace(b'\r\n', b'\n'))
                self.assertEqual(self.load(graph), 1)
                self.assertEqual(self.native.fixture_calls(), 1)
                self.assertEqual(self.counter(graph), 0)
                self.assertEqual(self.native.fixture_issued(index), 1)

    def test_action_rejection_keeps_accepted_ammo_before_native(self):
        profile = profile_path(MK47)
        self.mount(profile, self.enabled_profile(directives='Action.optic.hip.toAlt unsupported\n'))
        self.assertEqual(self.load(MK47_GRAPH), 1)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.counter(MK47_GRAPH), 0)
        self.assertEqual(self.native.fixture_parse_calls(), 1)
        self.assertEqual(self.native.fixture_calls(), 1)
        self.assertEqual(self.native.fixture_call_ammo(0, 1), 2)
        self.assertEqual(self.native.fixture_issued(1), 0)
        self.assertEqual(self.native.fixture_location_stage(), 2)

    def test_missing_and_invalid_profiles_do_not_preserve_stale_ammo(self):
        profile = profile_path(MCX)
        self.mount(profile, self.enabled_profile())
        self.load(MCX_GRAPH)
        malformed = self.enabled_profile('bad')
        self.mount(profile, malformed)
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.counter(profile), 2)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assertEqual(self.native.fixture_calls(), 2)
        self.assertEqual(self.native.fixture_parse_calls(), 2)
        self.assertEqual(self.native.fixture_call_ammo(1, 0), 1)
        self.assertEqual(self.native.fixture_issued(0), 0)
        self.assertEqual(self.native.fixture_action_reason(), self.native.fixture_ammo_reason())
        self.assertEqual(self.native.fixture_mcx_reason(), 2)
        self.assertEqual(self.native.fixture_location_stage(), 1)
        self.assertEqual(
            [self.native.fixture_location_offset(), self.native.fixture_location_line(),
             self.native.fixture_location_column()],
            [self.native.fixture_parse_diagnostic(malformed, len(malformed), i) for i in range(3)])
        self.native.fixture_unmount(profile.encode('ascii'))
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.counter(profile), 3)
        self.assertEqual(self.counter(profile, 2), 2)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assertEqual(self.native.fixture_calls(), 3)
        self.assertEqual(self.native.fixture_parse_calls(), 2)
        self.assertEqual(self.native.fixture_call_ammo(2, 0), 0)
        self.assertEqual(self.native.fixture_issued(0), 0)

    def test_unavailable_vfs_leaves_ammo_and_calls_the_native_loader(self):
        profile = profile_path(MCX)
        self.mount(profile, self.enabled_profile())
        self.load(MCX_GRAPH)
        self.native.fixture_vfs_unavailable(1)
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assertEqual(self.native.fixture_parse_calls(), 1)
        self.assertEqual(self.native.fixture_calls(), 2)
        self.assertEqual(self.native.fixture_call_ammo(1, 0), 2)
        self.assertEqual(self.native.fixture_issued(0), 0)
        self.assertEqual(self.native.fixture_action_reason(), 20)
        self.assertEqual([self.native.fixture_observer_reads(i) for i in range(2)], [2, 1])

    def test_out_of_bound_profile_is_read_once_and_rejected_by_both(self):
        profile = profile_path(MCX)
        self.mount(profile, self.enabled_profile(directives='rem ' + 'x' * 17000))
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.counter(profile, 2), 1)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assertEqual(self.native.fixture_parse_calls(), 1)
        self.assertEqual(self.native.fixture_calls(), 1)
        self.assertEqual(self.native.fixture_call_ammo(0, 0), 0)
        self.assertEqual(self.native.fixture_issued(0), 0)
        self.assertEqual(self.native.fixture_action_reason(), 1)
        self.assertEqual(self.native.fixture_ammo_reason(), 1)

    def test_native_failure_blocks_receipt_but_not_metadata(self):
        profile = profile_path(MCX)
        self.mount(profile, self.enabled_profile())
        self.native.fixture_set_loader_result(0)
        self.assertEqual(self.load(MCX_GRAPH), 0)
        self.assertEqual(self.counter(profile), 1)
        self.assertEqual(self.native.fixture_parse_calls(), 1)
        self.assertEqual(self.native.fixture_calls(), 1)
        self.assertEqual(self.native.fixture_call_ammo(0, 0), 2)
        self.assertEqual(self.native.fixture_issued(0), 0)
        self.assertEqual(self.native.fixture_mcx_issued(), 0)
        self.assertEqual(self.native.fixture_action_reason(), 40)
        self.assertEqual(self.native.fixture_mcx_reason(), 4)

    def test_different_factory_after_native_load_blocks_mcx_actions(self):
        self.native.fixture_switch_factory_on_load()
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.native.fixture_calls(), 1)
        self.assertEqual(self.native.fixture_issued(0), 0)
        self.assertEqual(self.native.fixture_mcx_issued(), 0)
        self.assertEqual(self.native.fixture_factory(0), 0)
        self.assertEqual(self.native.fixture_action_reason(), 40)
        self.assertEqual(self.native.fixture_mcx_reason(), 4)
        self.assert_mesh_unopened()

    def test_nested_registered_loads_retain_separate_current_factory(self):
        self.mount(profile_path(MCX), self.enabled_profile())
        self.mount(profile_path(MK47), self.enabled_profile('off'))
        self.nested(MK47_GRAPH)
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.native.fixture_calls(), 2)
        self.assertEqual(self.native.fixture_parse_calls(), 2)
        self.assertEqual([self.native.fixture_call_script(i) for i in range(2)], [1, 2])
        self.assertEqual(self.native.fixture_call_ammo(0, 0), 2)
        self.assertEqual(self.native.fixture_call_ammo(1, 1), 1)
        for index, directory in ((0, MCX), (1, MK47)):
            self.assertEqual(self.counter(profile_path(directory)), 1)
            self.assertEqual(self.native.fixture_generation(index), 1)
            self.assertEqual(self.native.fixture_issued(index), 1)
            self.assertEqual(self.native.fixture_factory(index), index + 1)

    def test_nested_same_registration_and_later_reload_use_fresh_observation(self):
        profile = profile_path(MCX)
        self.mount(profile, self.enabled_profile())
        self.nested(MCX_GRAPH, profile, self.enabled_profile('off'))
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.native.fixture_generation(0), 2)
        self.assertEqual(self.native.fixture_mcx_issued(), 1)
        self.assertEqual(self.native.fixture_mcx_reason(), 0)
        self.assertEqual(self.native.fixture_factory(0), 2)
        self.assertEqual([self.native.fixture_call_ammo(i, 0) for i in range(2)], [2, 1])
        self.assertEqual(self.ammo('RIF_MCX_MULTI'), 1)
        self.mount(profile, self.enabled_profile())
        self.assertEqual(self.load(MCX_GRAPH), 1)
        self.assertEqual(self.native.fixture_generation(0), 3)
        self.assertEqual(self.native.fixture_factory(0), 1)
        self.assertEqual(self.native.fixture_calls(), 3)
        self.assertEqual(self.native.fixture_parse_calls(), 3)
        self.assertEqual(self.counter(profile), 3)
        self.assertEqual(self.counter(MCX_GRAPH), 0)
        self.assertEqual(self.native.fixture_call_ammo(2, 0), 2)
        self.assertEqual(self.ammo('RIF_MCX_MULTI'), 2)


if __name__ == '__main__':
    options = argparse.ArgumentParser()
    options.add_argument('--objects-zip', type=Path, help='Also test the installed MCX files in this archive.')
    parsed, remaining = options.parse_known_args()
    OBJECTS = parsed.objects_zip
    unittest.main(argv=[__file__] + remaining)
