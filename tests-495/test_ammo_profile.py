"""Production parser/policy and read-only preflight; temporary Linux ELF only."""
from pathlib import Path
import os, subprocess, tempfile
ROOT=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='bf2oe-ammo-profile-') as td:
    td=Path(td)
    binary=td/'fixture'
    subprocess.run(['g++','-std=c++11','-O1','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer','-no-pie','-I'+str(ROOT/'work/native/action_core'),str(ROOT/'tests-495/ammo_profile_fixture.cpp'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True,env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0'))
    binary=td/'preflight'
    subprocess.run(['g++','-std=c++11',str(ROOT/'build-tools/profile_check.cpp'),'-o',str(binary)],check=True)
    profile=td/'BF2OE/five_round_sniper.ini'
    profile.parent.mkdir()
    (td/'five_round_sniper.tweak').write_text('ObjectTemplate.activeSafe GenericFireArm five_round_sniper\n')
    for text,code in [('Ammo.chamber on\n',0),('Ammo.chamber off\n',0),('rem defaults\n',0),
                      ('Ammo.chamber on\nAction.idle.sidezoom named\n',1),
                      ('WeaponProfile.weapon five_round_sniper\n',1),('{}',1)]:
        profile.write_text(text)
        result=subprocess.run([str(binary),str(profile)],capture_output=True,text=True)
        assert result.returncode==code,result.stdout+result.stderr
    print('PASS generic ammo-only preflight; unsupported action registration/JSON still rejected')
# The existing 32-bit engine doubles need Unicorn on non-x86 hosts. Reuse the
# repository's emulator, never execute a BF2 image or a Windows executable.
import importlib.util
spec=importlib.util.spec_from_file_location('ammo_emulator',ROOT/'tests-unified/run_round_ammo_classification_u493.py')
emulator=importlib.util.module_from_spec(spec)
spec.loader.exec_module(emulator)
with tempfile.TemporaryDirectory(prefix='bf2oe-ammo-runtime-') as td:
    binary=Path(td)/'fixture'
    subprocess.run(['g++','-m32','-nostdlib','-static','-fno-pie','-no-pie','-fno-builtin','-fno-exceptions','-fno-rtti','-fno-stack-protector','-O2',str(ROOT/'tests-unified/ammo_profile_runtime_495.cpp'),'-o',str(binary)],check=True)
    okay,output,status=emulator.emulate(binary.read_bytes())
    print(output,end='')
    assert okay,status
# Exact source routing: resident script observer, never Kit-UI gated; generic
# metadata has no action factory receipt and accounting does not reapply threshold.
import json
body=(ROOT/'work/native/custom_kit_p349/RuntimeBody.hpp').read_text()
hook=body[body.index('U __fastcall CustomKitP349LoadHook'):body.index('extern "C" U __cdecl CustomKitP349PrivateCommand')]
assert hook.index('AmmoProfileObserve(path)') < hook.index('if(matched)')
assert 'CustomKitP349Enabled' not in hook[:hook.index('AmmoProfileObserve(path)')]
contracts=json.loads((ROOT/'work/native/custom_kit_p349/hook_contract.json').read_text())
def walk(x):
    if isinstance(x,dict):
        yield x
        for v in x.values():yield from walk(v)
    elif isinstance(x,list):
        for v in x:yield from walk(v)
rows=[x for x in walk(contracts) if x.get('wrapper')=='CustomKitP349LoadHook' or x.get('symbol')=='CustomKitP349LoadHook']
# Contract schema stores the export in 'hook'; select directly if needed.
if not rows:rows=[x for x in walk(contracts) if 'CustomKitP349LoadHook' in x.values()]
assert rows and all(not x.get('conditionalGroup') for x in rows)
resource=(ROOT/'work/native/action_core/AmmoProfileResource.hpp').read_text()
assert 'WeaponProfileComplete' not in resource and 'WeaponProfileLoad(' not in resource
runtime=(ROOT/'work/native/action_core/RoundAmmoRuntime.h').read_text()
assert runtime.count('RoundAmmoRetain(v),0')==2
assert 'RoundAmmoRetain(v),RuntimeConfig.chamberCapacityThreshold' not in runtime
print('PASS resident observer/source wiring; no Kit gate or unregistered action receipt')
