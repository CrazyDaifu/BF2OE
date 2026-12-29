"""Actual reload-sound production functions, host mocks, no gameplay run.

Passive BF2 1.50 evidence:
* 624880 builds S_<weapon>_<tag>; 624a20 uses that legacy lookup.
* 624a4e/624a66: template manager +30(BFString, Sound type ID 985fd1).
* 624a78..624ac5: Sound interface +60/+78 -> definition +0c resource
  -> audio manager +1c(definition, weapon). Explicit mirrors only this tail.
* 93c9d8+10 points to 7e3af0, returning Sound type ID 985fd1.
* 608470 skips state 2; an empty reload slot still advances +45/+40.
* 6087d0 stops the +28/+2c handles while +49 admits native Stop.
No child-template layout assumptions; exact author name is sent to native lookup.
"""
from pathlib import Path
import ctypes
import gzip
import os
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CORE=ROOT/'work/native/action_core'
HERE=Path(__file__).resolve().parent

def function(source, signature):
    if source.count(signature)!=1: raise ValueError(signature)
    begin=source.index(signature); opening=source.index('{',begin); depth=0
    for i in range(opening,len(source)):
        if source[i]=='{': depth+=1
        elif source[i]=='}':
            depth-=1
            if not depth:return source[begin:i+1]
    raise ValueError(signature)

class ReloadSoundReferences(unittest.TestCase):
    def test_passive_native_creation_evidence(self):
        raw=gzip.decompress((ROOT/'work/inputs/stock-bf2-150.gz').read_bytes())
        pe=struct.unpack_from('<I',raw,0x3c)[0]
        count,opt=struct.unpack_from('<H',raw,pe+6)[0],struct.unpack_from('<H',raw,pe+20)[0]
        base=struct.unpack_from('<I',raw,pe+24+28)[0]
        def at(va,n):
            rva=va-base
            for i in range(count):
                off=pe+24+opt+i*40
                size,start,rawsize,rawoff=struct.unpack_from('<IIII',raw,off+8)
                if start<=rva<start+max(size,rawsize):return raw[rawoff+rva-start:rawoff+rva-start+n]
            raise ValueError(hex(va))
        for va, expected in {
            0x624a4e:'68d15f9800', 0x624a66:'ff5730',
            0x624a78:'8b466083c660', 0x624a80:'ff5078',
            0x624a92:'ff520c',0x624ac5:'ff571c',
            0x7e3af0:'b8d15f9800c3',0x93c9e8:'f03a7e00',
            0x6248a8:'6a5f',
            0x60847e:'83fd02568bf10f84d6000000',
            0x6084bb:'837cbe10000f848e000000',
            0x608554:'c6464501c7464000000000',
            0x6087d3:'807e4900746b',
            0x6087e4:'8b4e2885c974058b11ff52348b4e2c85c974058b01ff5034',
        }.items():self.assertEqual(at(va,len(bytes.fromhex(expected))),bytes.fromhex(expected),hex(va))

    def test_actual_sound_and_transaction_functions(self):
        source=(CORE/'McxReloadOrdinary.h').read_text(encoding='utf-8-sig')
        fixture=(HERE/'reload_sound_reference_fixture.cpp.in').read_text(encoding='utf-8-sig')
        receipt=source[source.index('struct McxReloadReceipt {'):source.index('static ActionOwnerSession')]
        selectors=source[source.index('struct ReloadSoundReceipt {'):source.index('static bool ReloadSoundPrepare(')] + source[source.index('enum {ReloadSoundAlternateFirst'):source.index('struct McxReloadReceipt {')]
        candidate=source[source.index('struct ReloadProfileCandidate {'):source.index('static bool ReloadReadCandidate(')]
        fixture=fixture.replace('@@RECEIPT@@',receipt).replace('@@SELECTORS@@',selectors)
        fades=(CORE/'WeaponActionFades.h').read_text(encoding='utf-8-sig')
        fixture=fixture.replace('@@ACTION_FADES@@',fades[fades.index('struct WeaponActionInstanceFades'):fades.index('extern "C"')])
        plan=source[source.index('struct ReloadPlannedCandidate {'):source.index('static u32 ReloadProfilePlans(')]
        actual=candidate+plan+'\n'.join(function(source,s) for s in [
            'static void McxReloadCancel(){',
            'static void McxReloadCapture(void* actor,void* weapon,void* ammo,u32 start,bool fast=false){',
            'static bool ReloadReadCandidate(',
            'static u32 ReloadAlternateSound(const WeaponProfile::Profile& profile,u32 branch,u32 inheritedBranch){',
            'static bool ReloadSamePairSound(const WeaponProfile::Profile& profile,u32 branch,u32 primary,u32 alternate){',
            'static u32 ReloadProfileCandidates(void* context,bool empty,bool fast,u32 variant,ReloadProfileCandidate (&out)[2],u32& reused){',
            'static u32 ReloadProfilePlans(void* context,bool empty,bool fast,u32 variant,u32 ticks,float nativeSeconds,u32 commit,ReloadPlannedCandidate (&plans)[2],u32& reused){',
            'static void McxReloadAccepted(){',
            'static void McxReloadFinalizeAdmission(){',
            'static bool McxTacticalSoundTicket(void* component){',
            'static bool McxReloadSelection(void* context,void*& bundle,float& rate){',
            'static bool ReloadPlaybackResult(void* context,void* bundle,void* instance,void*& trigger){',
            'static bool McxReloadVisual(void* trigger,void* context){',
        ])
        reference=function(source,'static const WeaponProfile::SoundReference& ReloadSoundReference(const WeaponProfile::Profile& profile,u32 index){')
        fixture=fixture.replace('@@TRANSACTIONS@@',actual).replace('@@SOUND_REFERENCE@@',reference)
        scratch=(ROOT.parents[3] if ROOT.parent.name=='BF2OE-5.2.0' else ROOT)/'temp'
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='bf2oe-sound-reference-',dir=scratch) as tmp:
            cpp=Path(tmp)/'fixture.cpp'
            cpp.write_text(fixture,encoding='utf-8')
            if sys.platform=='win32':
                self.run_windows_fixture(cpp)
                return
            compiler=shlex.split(os.environ.get('CXX','c++'))
            if not compiler or not shutil.which(compiler[0]):raise RuntimeError('C++ compiler required')
            lib=Path(tmp)/('fixture.dylib' if sys.platform=='darwin' else 'fixture.so')
            result=subprocess.run(compiler+['-std=c++11','-O2','-fpermissive','-fno-strict-aliasing','-fPIC','-dynamiclib' if sys.platform=='darwin' else '-shared','-I',str(CORE),str(cpp),'-o',str(lib)],capture_output=True,text=True,timeout=60)
            self.assertEqual(result.returncode,0,result.stdout+result.stderr)
            native=ctypes.CDLL(str(lib));native.sound_reference_run.restype=ctypes.c_int;native.sound_reference_error.restype=ctypes.c_char_p
            checks=native.sound_reference_run()
            self.assertGreater(checks,90,native.sound_reference_error().decode())
            print(f'Reload sound production checks={checks}; synthetic engine, not Windows ABI/game QA.')

    def run_windows_fixture(self,cpp):
        from test_default_side_crosshair import vc_environment

        env,compiler=vc_environment()
        env.update(TEMP=str(cpp.parent),TMP=str(cpp.parent))
        dll=cpp.with_suffix('.dll')
        command=[compiler,'/nologo','/LD','/O2','/EHsc','/utf-8','/MT','/std:c++14',
                 '/DSOUND_REFERENCE_DLL','/I'+str(CORE),'/Fe'+str(dll),str(cpp),
                 '/link','/machine:x86','/NOIMPLIB','/EXPORT:Run=_Run@16']
        result=subprocess.run(command,cwd=cpp.parent,env=env,capture_output=True,text=True,errors='replace',timeout=60)
        self.assertEqual(result.returncode,0,result.stdout+result.stderr)
        windows=Path(os.environ['WINDIR'])
        runner=windows/'SysWOW64/rundll32.exe'
        if not runner.is_file():runner=windows/'System32/rundll32.exe'
        subprocess.run([str(runner),f'{dll},Run'],cwd=cpp.parent,check=True,timeout=30)
        report=(cpp.parent/'fixture-result.txt').read_text(encoding='ascii')
        count,detail=report.split('\n',1)
        self.assertGreater(int(count),90,detail)
        print(f'Reload sound production checks={count}; Windows x86 synthetic engine fixture.')

if __name__=='__main__':unittest.main(verbosity=2)
