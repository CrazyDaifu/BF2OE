"""Compile reviewed fixture sources, then emulate only their newly built ELF.
Never opens or runs BF2/game DLLs/EXEs or historical scripts. GCC + Unicorn are
existing dependencies; this runner installs nothing. Production sources are used
unchanged. All engine APIs and object lifecycles are explicit fixture doubles.
"""
from pathlib import Path
import argparse, hashlib, json, re, shutil, struct, subprocess, tempfile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_INTR
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'ammo-classification-validation'

def emulate(blob):
    assert blob[:5]==b'\x7fELF\x01', 'Only the self-built ELF32 is supported'
    entry, phoff=struct.unpack_from('<II',blob,24)
    entsize,count=struct.unpack_from('<HH',blob,42)
    loads=[]
    for i in range(count):
        kind,off,va,_,size,mem,_,_=struct.unpack_from('<8I',blob,phoff+i*entsize)
        if kind==1: loads.append((off,va,size,mem))
    uc=Uc(UC_ARCH_X86,UC_MODE_32)
    lo=min(v for _,v,_,_ in loads)&~4095
    hi=(max(v+m for _,v,_,m in loads)+4095)&~4095
    uc.mem_map(lo,hi-lo)
    for off,va,size,_ in loads: uc.mem_write(va,blob[off:off+size])
    uc.mem_map(0x70000000,0x100000)
    uc.reg_write(UC_X86_REG_ESP,0x700ff000)
    messages=[]; results=[]
    def interrupt(u,n,_):
        assert n==0x80,n
        call=u.reg_read(UC_X86_REG_EAX)
        if call==1:
            results.append(u.reg_read(UC_X86_REG_EBX));u.emu_stop()
        elif call==4:
            messages.append(bytes(u.mem_read(u.reg_read(UC_X86_REG_ECX),u.reg_read(UC_X86_REG_EDX))).decode())
            u.reg_write(UC_X86_REG_EAX,u.reg_read(UC_X86_REG_EDX))
        else: raise AssertionError(call)
    uc.hook_add(UC_HOOK_INTR,interrupt)
    uc.emu_start(entry,0,count=1000000000)
    return results==[0], ''.join(messages),results

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--baseline-probe', action='store_true')
    p.add_argument('--focused-only', action='store_true')
    p.add_argument('--baseline-root', type=Path, help='Read-only prior source tree; required with --baseline-probe')
    args=p.parse_args()
    if args.baseline_probe and not args.baseline_root: p.error('--baseline-probe requires --baseline-root; the prior source is never modified')
    if args.baseline_root and not args.baseline_probe: p.error('--baseline-root is only for --baseline-probe')
    source_root=args.baseline_root.resolve() if args.baseline_probe else ROOT
    OUT.mkdir(exist_ok=True)
    sources=['round_ammo_classification_u493.cpp']
    if not args.baseline_probe and not args.focused_only:
        sources += ['round_ammo_runtime_u13.cpp','round_ammo_fast_runtime_u19.cpp','round_ammo_samples_u19.cpp','ammo_snapshot_u19.cpp']
    results=[]
    with tempfile.TemporaryDirectory(prefix='u493-ammo-') as temp:
        fixture_root=ROOT
        if args.baseline_probe:
            fixture_root=Path(temp)/'baseline'
            # The new probe and reviewed object doubles use the old production
            # headers in a disposable mirror. Never write into the frozen tree.
            for name in ['round_ammo_classification_u493.cpp','round_ammo_runtime_u13.cpp']:
                dest=fixture_root/'tests-unified'/name;dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(ROOT/'tests-unified'/name,dest)
            for name in ['McxChamber.h','RoundAmmoAccounting.h','RoundAmmoRuntime.h','RoundAmmoHud.h','RoundAmmoDiagnostics.h']:
                dest=fixture_root/'work/native/action_core'/name;dest.parent.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(source_root/'work/native/action_core'/name,dest)
        for source in sources:
            binary=Path(temp)/'fixture'
            cmd=['g++','-m32','-nostdlib','-static','-fno-pie','-no-pie','-fno-builtin','-fno-exceptions','-fno-rtti','-fno-stack-protector','-O2']
            if args.baseline_probe: cmd.append('-DAMMO_IDENTITY_BASELINE_PROBE')
            cmd += [str(fixture_root/'tests-unified'/source),'-o',str(binary)]
            compiled=subprocess.run(cmd,capture_output=True,text=True)
            stem='baseline' if args.baseline_probe else Path(source).stem
            (OUT/(stem+'_compile.log')).write_text(compiled.stdout+compiled.stderr)
            compiled.check_returncode()
            passed,output,codes=emulate(binary.read_bytes())
            (OUT/(stem+'_result.log')).write_text(output)
            print(output,end='')
            results.append({'source':source,'passed':passed,'exitCodes':codes,'output':output.strip()})
    files=['work/native/action_core/RoundAmmoAccounting.h','work/native/action_core/RoundAmmoRuntime.h','work/native/action_core/RoundAmmoDiagnostics.h','work/native/action_core/RoundAmmoHud.h','work/bf2-native/Host/Application/AmmoSnapshotDecoder.cs']
    contract=None
    if not args.baseline_probe:
        runtime=(ROOT/'work/native/action_core/RoundAmmoRuntime.h').read_text()
        decoder=(ROOT/'work/bf2-native/Host/Application/AmmoSnapshotDecoder.cs').read_text()
        reasons=dict((name,int(value)) for name,value in re.findall(r'(RoundAmmo\w+)=(\d+)',runtime.split('enum RoundAmmoReason {',1)[1].split('};',1)[0]))
        labels=re.findall(r'"([^"]+)"',decoder.split('string[] reasons={',1)[1].split('};',1)[0])
        expected={'RoundAmmoLiveShared':'LiveSharedAmmoSource','RoundAmmoReverseShared':'ReverseSharedAmmoTarget','RoundAmmoInfinite':'InfiniteMagazineCount','RoundAmmoSingleSlot':'SingleSlotNativeModel','RoundAmmoInvalidCapacity':'InvalidMagazineCapacity','RoundAmmoExcessSlots':'SlotCountExceedsTemplate','RoundAmmoInvalidCurrent':'InvalidLoadedRounds','RoundAmmoInvalidSpare':'InvalidSpareRounds','RoundAmmoConsumerMismatch':'FirearmConsumerOwnerMismatch'}
        assert len(labels)==len(reasons)==24
        for name,label in expected.items(): assert labels[reasons[name]]==label,(name,label)
        assert 'internal const int Bytes=284;' in decoder and 'Version=1;' in decoder
        assert labels[reasons['RoundAmmoWrongSession']]=='LegacySessionRestriction'
        assert 'SinglePlayer' not in decoder and 'W(b,13)' not in decoder
        contract={'checks':14,'passed':True,'scope':'Static native-reason to Host-label consistency, no gameplay mode output, and unchanged 284-byte/version1 decoder contract; C# execution belongs to the Windows build.'}
        print('U493_AMMO_HOST_REASON_CONTRACT_PASS checks=14')
    report={'hostReasonContract':contract,'passed':all(r['passed'] for r in results),'mode':'baseline counterexamples' if args.baseline_probe else 'focused production source regressions','results':results,'sourceSha256':{f:hashlib.sha256((source_root/f).read_bytes()).hexdigest() for f in files},'scope':'Only self-built i386 fixtures in Unicorn; engine APIs/lifecycles are doubles. No BF2 execution, new binary reverse engineering, Windows/MSVC build or in-game validation.'}
    target='baseline_result.json' if args.baseline_probe else 'classification_result.json'
    (OUT/target).write_text(json.dumps(report,indent=2)+'\n')
    assert report['passed'], report
if __name__=='__main__': main()
