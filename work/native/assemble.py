from pathlib import Path
import sys,struct,json,hashlib
import pefile
from verify_input_focus_trace import verify_trace_storage
from weapon_action_patches import apply_weapon_action_patches
from player_rank_membership_patch import apply as apply_player_rank_membership_patch
from player_presence_patch import apply as apply_player_presence_patch
from collision_batch_metrics_patch import apply as apply_collision_batch_metrics_patch
task_root=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(task_root/'tools/bf2-hold-aim'))
from make_candidate import build
from verify_windows_image import verify_image
out=task_root/'artifacts/bf2-native-v440'
source_path=out/'baseline.exe'
if not source_path.is_file(): raise FileNotFoundError(source_path)
old=source_path.read_bytes()
clean=bytearray(old)
# Normalize the payload linker's IMAGE_DEBUG_DIRECTORY TimeDateStamp before
# copying payload sections into BF2.exe. MSVC changes this timestamp on every
# link even when runtime code/data are otherwise identical, which previously
# made equivalent builds fail strict compatibility checks.
payload_path=out/'payload.exe'
payload_bytes=bytearray(payload_path.read_bytes())
# Persisted module flags and shared callback pointers must have physical backing.
# The normal loader zero-fills BSS, but file-offset projection cannot patch it.
material=pefile.PE(data=bytes(payload_bytes))
for section in material.sections:
    wanted=(section.Misc_VirtualSize+material.OPTIONAL_HEADER.FileAlignment-1)//material.OPTIONAL_HEADER.FileAlignment*material.OPTIONAL_HEADER.FileAlignment
    if wanted<=section.SizeOfRawData:continue
    at=section.PointerToRawData+section.SizeOfRawData;extra=wanted-section.SizeOfRawData
    payload_bytes[at:at]=bytes(extra)
    for later in material.sections:
        if later is not section and later.PointerToRawData>=at:
            later.PointerToRawData+=extra
            struct.pack_into('<I',payload_bytes,later.get_field_absolute_offset('PointerToRawData'),later.PointerToRawData)
    section.SizeOfRawData=wanted
    struct.pack_into('<I',payload_bytes,section.get_field_absolute_offset('SizeOfRawData'),wanted)
payload_path.write_bytes(payload_bytes)
payload_pe=pefile.PE(data=bytes(payload_bytes),fast_load=True)
payload_debug=payload_pe.OPTIONAL_HEADER.DATA_DIRECTORY[6]
if payload_debug.VirtualAddress and payload_debug.Size>=0x1c:
    payload_debug_off=payload_pe.get_offset_from_rva(payload_debug.VirtualAddress)
    struct.pack_into('<I',payload_bytes,payload_debug_off+4,0)
    payload_path.write_bytes(payload_bytes)
build(source_path,payload_path,out,hashlib.sha256(clean).hexdigest())
baseline=pefile.PE(str(out/'baseline.exe'))
payload=pefile.PE(str(payload_path))
rebased=baseline.OPTIONAL_HEADER.ImageBase+baseline.OPTIONAL_HEADER.SizeOfImage-0x1000
symbols={s.name.decode():rebased+s.address for s in payload.DIRECTORY_ENTRY_EXPORT.symbols}
trace_export=next(s for s in payload.DIRECTORY_ENTRY_EXPORT.symbols if s.name==b'InputFocusTrace')
trace_payload_bytes=payload_path.read_bytes()
trace_payload_storage=verify_trace_storage(trace_payload_bytes,payload.OPTIONAL_HEADER.ImageBase+trace_export.address)
data=bytearray((out/'BF2.hold-aim.exe').read_bytes());pe=pefile.PE(data=data)
for site,name in [(0x5ae805,'MouseLeft'),(0x5ae826,'MouseRight')]:
    offset=pe.get_offset_from_rva(site-0x400000)
    assert data[offset:offset+6]==bytes.fromhex('d99b48020000')
    data[offset:offset+6]=b'\xe9'+struct.pack('<i',symbols[name]-site-5)+b'\x90'
cfg=pe.get_offset_from_rva(symbols['RuntimeConfig']-0x400000)
abi=json.loads((task_root/'bf2-native/native-config-generated.json').read_text())
# JSON keeps signed setting defaults (for example -1 = original font palette);
# the image stores their corresponding 32-bit bit patterns.
assert struct.unpack_from('<'+str(abi['ConfigWords'])+'I',data,cfg)==tuple(value&0xffffffff for value in abi['Defaults'])
site=0x5a7c68;offset=pe.get_offset_from_rva(site-0x400000)
assert data[offset:offset+6]==bytes.fromhex('ff90f8000000')
data[offset:offset+6]=b'\xe8'+struct.pack('<i',symbols['OmniStrafePredicate']-site-5)+b'\x90'
site=0x4ee050;offset=pe.get_offset_from_rva(site-0x400000)
assert data[offset:offset+5]==bytes.fromhex('558bec85c9')
data[offset:offset+5]=b'\xe9'+struct.pack('<i',symbols['OmniSprintRequest']-site-5)
# Record optional hooks: disabled features retain the original instructions.
conditional=[]
# F-00 COOP 255 BOT: relax three BF2 1.5 B420 engine clamps. Mandatory
# infrastructure (group coop-bot-cap); no settings key or optional consumer.
for coop_offset,coop_before,coop_after in [
    (0x2ceae,'83f8307e036a3058','83f830eb036a3058'),
    (0xc68ea,'83f8207e1a','83f8407e1a'),
    (0xc6924,'83fe405e7e1e','83fe405eeb1e'),
]:
    coop_before_bytes=bytes.fromhex(coop_before)
    assert bytes(data[coop_offset:coop_offset+len(coop_before_bytes)])==coop_before_bytes,'F-00 original bytes mismatch at 0x%x'%coop_offset
    data[coop_offset:coop_offset+len(coop_before_bytes)]=bytes.fromhex(coop_after)
    conditional.append(dict(Group='coop-bot-cap',Offset=coop_offset,Before=coop_before,After=coop_after))
# Avoid scanning the rest of the ranked-player list after membership is known.
# This is a same-size local branch rewrite, with no new hook or cached state.
conditional.extend(apply_player_rank_membership_patch(data,pe))
conditional.extend(apply_player_presence_patch(data,pe,symbols))
conditional.extend(apply_collision_batch_metrics_patch(data,pe,symbols))
# Always install one short distance-LOD carrier; its runtime setting is OFF by
# default. The caller owns the original 2EE758 six-byte instruction.
far_site=0x2ee758
far_offset=pe.get_offset_from_rva(far_site)
far_before=bytes.fromhex('8b835c010000')
assert bytes(data[far_offset:far_offset+len(far_before)])==far_before,'Far Bot precision seam changed'
far_after=b'\xe9'+struct.pack('<i',symbols['FarBotCollisionPrecisionHook']-(0x400000+far_site)-5)+b'\x90'
data[far_offset:far_offset+len(far_before)]=far_after
# Share only a proven all-zero particle-gas classification within the actual
# outer player pass. The original blur/immunity and gas effects remain native.
for site,beforehex,name in [
    (0x40d2cd,'8bd88b4304','ParticleGasPassBeginHook'),
    (0x40d2eb,'32db83bef400000000','ParticleGasPassEndHook'),
    (0x501df5,'8b16538bce','ParticleGasEmptyHook'),
]:
    offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex(beforehex)
    assert data[offset:offset+len(before)]==before,(name,'native gas seam changed')
    after=b'\xe9'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    data[offset:offset+len(before)]=after
    conditional.append(dict(Group='ai-enhancement',Offset=offset,Before=before.hex(),After=after.hex()))
# The pass begins after getPlayers() returned. All three seams are register/
# indirect instructions: no absolute operand or conditional HIGHLOW ownership.
# Four independent weapon-action groups, including only the class-owned HUD
# setter slot. Validate exact bytes/ownership/thunk ABI before mutating sites.
weapon_action_sites=json.loads((task_root/'bf2-native/current-catalog-definition.json').read_text(encoding='utf-8-sig'))['OwnedSites']
conditional.extend(apply_weapon_action_patches(data,pe,symbols,weapon_action_sites))
# N27: preserve each native declaration command, then neutralize only the
# negative-mode weapon PostProcess zoom factor. Existing HIGHLOW fixups on
# these vtable words relocate the replacement payload addresses as usual.
for slot_va,original_va,name in [
    (0x8e14e4,0x58479a,'ModPostProcessInterferenceCommand'),
    (0x8e162c,0x5849e0,'ModPostProcessFrequencyCommand'),
    (0x8e3c54,0x5896a9,'ModPostProcessWeaponHudCommand'),
]:
    off=pe.get_offset_from_rva(slot_va-0x400000)
    before=struct.pack('<I',original_va)
    assert bytes(data[off:off+4])==before,(hex(slot_va),bytes(data[off:off+4]).hex())
    rel=[e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries
         if e.rva==slot_va-0x400000 and e.type==3]
    assert len(rel)==1,(hex(slot_va),len(rel))
    after=struct.pack('<I',symbols[name]);data[off:off+4]=after
    conditional.append(dict(Group='lens-disable-mod-postprocess-zoom',Offset=off,Before=before.hex(),After=after.hex()))

# N22 historical cleanup depth: iterate only an exact 83ADB0 next override.
# This core fix has no conditional setting; retain unknown overrides natively.
site=0x83adec;offset=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('8b4e048b01')
assert data[offset:offset+5]==before
after=b'\xe9'+struct.pack('<i',symbols['CleanupNextIterativeHook']-site-5)
data[offset:offset+5]=after

# Manage the opt-in handheld laser in the native EffectBundle lifetime.
# Both seams are required, including teardown that can bypass the next update.
laser_lifetime_sites=(
    (0x643400, '558bec51f6450c04', 'HandheldLaserUpdateHook'),
    (0x642b40, '558bec83ec1c', 'HandheldLaserRemoveHook'),
)
laser_lifetime_patches=[]
for site, before_hex, name in laser_lifetime_sites:
    offset=pe.get_offset_from_rva(site-0x400000)
    before=bytes.fromhex(before_hex)
    assert bytes(data[offset:offset+len(before)])==before, (name, 'EffectBundle seam changed')
    after=b'\xe9'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    laser_lifetime_patches.append((offset,after))
for offset, after in laser_lifetime_patches:
    data[offset:offset+len(after)]=after


# 4.9.5: exact native Player identity boundaries; shared core, no feature gate.
# 4C5C10 receives output in ECX and Player** in EDX, then builds event args.
# Connect (event 0E) protects reused addresses; disconnect (0F) retires one Player.
for site in (0x4c80e8,0x4ce55a,0x4cce69):
    offset=pe.get_offset_from_rva(site-0x400000)
    before=b'\xe8'+struct.pack('<i',0x4c5c10-site-5)
    assert bytes(data[offset:offset+5])==before
    data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols['CustomKitP349PlayerHistoryBoundaryHook']-site-5)

# EXE:X542/E348, B420/O150: ordinary CRT CALL after __getmainargs. The
# four-argument stdcall carrier preserves the native WinMain arguments/result.
site=0x83D618;offset=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('e83356bcff')
assert data[offset:offset+5]==before
after=b'\xe8'+struct.pack('<i',symbols['MissingTextureWinMain']-site-5)
data[offset:offset+5]=after
conditional.append(dict(Group='native-startup',Offset=offset,Before=before.hex(),After=after.hex()))

# Diagnostic candidate: original COM calls run exactly once in the wrappers;
# each wrapper restores all GPRs and replays the displaced CMP/TEST flags.
for site,beforehex,name in [(0x6d8608,'ff51283d1e000780','MouseInputProbeGetDataHook'),(0x6d8643,'ff511c85c0','MouseInputProbeAcquireHook')]:
    offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex(beforehex)
    assert data[offset:offset+len(before)]==before
    after=b'\xe9'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    data[offset:offset+len(before)]=after
    # Core sites are unconditional Edits and OwnedSites Group='*' (owner core).
    # They do not introduce a persisted setting or conditional feature group.

# EXE X256 / E166: DI_BUFFEROVERFLOW is a successful GetDeviceData result
# with valid returned records. Registry fixed policy installs this correction;
# negative errors and INPUTLOST recovery remain native. Keep Before/After
# metadata for host projection and old-image recognition, not a second policy.
site=0x6d8655;offset=pe.get_offset_from_rva(site-0x400000)
assert data[offset-2:offset+2]==bytes.fromhex('3bc37431')
data[offset]=0x7d
conditional.append(dict(Group='mouse-fix',Offset=offset,Before='74',After='7d'))

# Static BF2 1.50 fixes recovered from maguc00/BF2SE plugins.
# AI Commander Fix: enable UAV, vehicle drop, artillery and supply drop.
for site,before in [(0x5401bf,'3bc2'),(0x54024d,'3bc1'),(0x5404a8,'3bc1'),(0x5423be,'3bc1')]:
    offset=pe.get_offset_from_rva(site-0x400000)
    old=bytes.fromhex(before); assert data[offset:offset+2]==old
    after=bytes.fromhex('39c0'); data[offset:offset+2]=after
    conditional.append(dict(Group='ai-commander',Offset=offset,Before=old.hex(),After=after.hex()))

# Weapon Unlock: original JL +14h becomes NOP/NOP.
site=0x5028c5;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes.fromhex('7c14'); assert data[offset:offset+2]==old
after=bytes.fromhex('9090'); data[offset:offset+2]=after
conditional.append(dict(Group='weapon-unlock',Offset=offset,Before=old.hex(),After=after.hex()))

# Prevent only HUD interpretation of an opted-in ADS action14. The underlying
# InputPacket remains intact for the later single-edge dual-aim handler.
# All four action14 tests in this native HUD filter are patched as one group.
for site in (0x7536f6,0x75374a,0x753852,0x7538c0):
    offset=pe.get_offset_from_rva(site-0x400000)
    before=bytes([0xe8])+struct.pack('<i',0x4dc880-site-5)
    assert data[offset:offset+5]==before
    after=bytes([0xe8])+struct.pack('<i',symbols['AimModeHudSelect']-site-5)
    data[offset:offset+5]=after
    conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
# N-03a: the six HUD action tests for c_PINextItem/c_PIPrevItem (actions 60/61)
# become a V-key-gated wheel filter. Disabled/hybrid aim retains native behavior.
for site in (0x753088,0x753095,0x75317b,0x753190,0x753658,0x7536a7):
    offset=pe.get_offset_from_rva(site-0x400000)
    before=bytes([0xe8])+struct.pack('<i',0x4dc880-site-5)
    assert data[offset:offset+5]==before,('N-03a wheel action site changed',hex(site))
    after=bytes([0xe8])+struct.pack('<i',symbols['WeaponMultiZoomHudAction']-site-5)
    data[offset:offset+5]=after
    conditional.append(dict(Group='weapon-multi-zoom',Offset=offset,Before=before.hex(),After=after.hex()))
# R188S3 FB-05: observe the first mouse-poll enqueue call (0x6d86c4). It runs
# after custom-kit's resident 0x6d8688 hook, so captured wheel events are already
# zeroed and cannot accumulate here. The original 0x6ae4c0 enqueue always runs.
site=0x6d86c4
offset=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('e8f75dfdff')
assert data[offset:offset+5]==before,('N-03a wheel enqueue site changed',hex(site))
after=bytes([0xe8])+struct.pack('<i',symbols['WeaponMultiZoomWheelEvent']-site-5)
data[offset:offset+5]=after
conditional.append(dict(Group='weapon-multi-zoom',Offset=offset,Before=before.hex(),After=after.hex()))

# U2: one existing context-list dispatch seam. No second Play or time updater.
for site in (0x78b409,0x78b41c,0x78b45f,0x78b46f):
    offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex('ff52388987a0000000');assert data[offset:offset+9]==before
    after=b'\xe8'+struct.pack('<i',symbols['SideWeaponHudIndexHook']-site-5)+b'\x90'*4
    data[offset:offset+9]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
# U7 VehicleHud's local active-weapon/sub-HUD delegation. Keep its branches.
for site,old,name in [(0x68a1a1,'ff503883f8ff','SideWeaponHudNestedCompareHook'),(0x68a16b,'ff52385f5e','SideWeaponHudNestedReturnHook'),(0x68a245,'ff50385f5e','SideWeaponHudNestedReturnHook')]:
    offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex(old);assert data[offset:offset+len(before)]==before
    after=b'\xe8'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    data[offset:offset+len(before)]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
# Standing non-sprint gait selector: local default SIDE only; real zoom unchanged.
# Actual four-line HUD consumer; original updater retained by wrapper.
site=0x7a89f4;offset=pe.get_offset_from_rva(site-0x400000)
before=b'\xe8'+struct.pack('<i',0x7a5690-site-5);assert data[offset:offset+5]==before
after=b'\xe8'+struct.pack('<i',symbols['DynamicCrosshairTick']-site-5)
data[offset:offset+5]=after;conditional.append(dict(Group='dynamic-crosshair',Offset=offset,Before=before.hex(),After=after.hex()))
site=0x5a5ec9;offset=pe.get_offset_from_rva(site-0x400000);before=b'\xe8'+struct.pack('<i',0x5a5c70-site-5);assert data[offset:offset+5]==before
after=b'\xe8'+struct.pack('<i',symbols['SideMovementWalking']-site-5);data[offset:offset+5]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
site=0x5aecc0;offset=pe.get_offset_from_rva(site-0x400000);before=b'\xe8'+struct.pack('<i',0x5a7c50-site-5);assert data[offset:offset+5]==before
after=b'\xe8'+struct.pack('<i',symbols['SideMovementPhysics']-site-5);data[offset:offset+5]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
site=0x5a7d45;offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex('d90550c89300');assert data[offset:offset+6]==before
after=b'\xe8'+struct.pack('<i',symbols['SideMovementFinalHook']-site-5)+b'\x90';data[offset:offset+6]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
matches=[e for b in pe.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.rva==site+2-0x400000 and e.type==3];assert len(matches)==1
off=matches[0].struct.get_file_offset();before=bytes(data[off:off+2]);data[off:off+2]=b'\0\0';conditional.append(dict(Group='aim-mode-hud',Offset=off,Before=before.hex(),After='0000'))

# HIP semantics are local to these identified movement consumers. Do not
# change zoom state or the shared firearm/deviation getters.
for site in (0x5a7ca7,0x5a69ac,0x5ac13f):
    offset=pe.get_offset_from_rva(site-0x400000);before=b'\xe8'+struct.pack('<i',0x5a61a0-site-5);assert data[offset:offset+5]==before
    after=b'\xe8'+struct.pack('<i',symbols['SideMovementFactor']-site-5);data[offset:offset+5]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
site=0x5ab8b8;offset=pe.get_offset_from_rva(site-0x400000);before=bytes.fromhex('ff9208010000');assert data[offset:offset+6]==before
after=b'\xe8'+struct.pack('<i',symbols['SideMovementZoom']-site-5)+b'\x90';data[offset:offset+6]=after;conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))
site=0x7f6aac;offset=pe.get_offset_from_rva(site-0x400000)
before=b'\xe8'+struct.pack('<i',0x7fe200-site-5)
assert data[offset:offset+5]==before
after=b'\xe8'+struct.pack('<i',symbols['DefaultSideInstanceApply']-site-5)
data[offset:offset+5]=after
conditional.append(dict(Group='aim-mode-hud',Offset=offset,Before=before.hex(),After=after.hex()))

# DefaultZoomComp complete-object setZoomLod consumer; native implementation retained.
# Registry fixed Aim policy installs this shared entry. Holster and live SIDE
# ownership remain runtime decisions; Conditional retains old-image identity.
site=0x8f59fc;offset=pe.get_offset_from_rva(site-0x400000)
before=struct.pack('<I',0x606980);assert bytes(data[offset:offset+4])==before
after=struct.pack('<I',symbols['SideZoomLod']);data[offset:offset+4]=after
conditional.append(dict(Group='zoom-lod-shared',Offset=offset,Before=before.hex(),After=after.hex()))

def optional(site,old,name,group):
    offset=pe.get_offset_from_rva(site-0x400000)
    if name.startswith('Ads'):
        assert data[offset:offset+len(old)]==old
        data[offset:offset+len(old)]=b'\xe8'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(old)-5)
    conditional.append(dict(Group=group,Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+len(old)]).hex()))
optional(0x5a7c68,bytes.fromhex('ff90f8000000'),'OmniStrafePredicate','direction')

# SingleFireComp shot-commit cadence: replace only the integer interval load.
# Original: mov eax,[esi+148h] / mov ecx,[eax+40h]
site=0x60339f;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes.fromhex('8b86480100008b4840')
assert data[offset:offset+len(old)]==old
after=b'\x56\xe8'+struct.pack('<i',symbols['FineRpmInterval']-(site+1)-5)+b'\x59\x8b\xc8'
assert len(after)==len(old)
data[offset:offset+len(old)]=after
conditional.append(dict(Group='fine-rpm',Offset=offset,Before=old.hex(),After=after.hex()))

# Vehicle SpawnPoint completion runs immediately before the native PCO base
# initializer builds child runtimes. This is the deterministic point at which a
# newly added SpawnPoint child is guaranteed to participate in this PCO instance.
site=0x5fa583;offset=pe.get_offset_from_rva(site-0x400000)
old=b'\xe8'+struct.pack('<i',0x6271d0-site-5)
assert data[offset:offset+5]==old
after=b'\xe8'+struct.pack('<i',symbols['VehicleAiSpawnPcoInit']-site-5)
data[offset:offset+5]=after
conditional.append(dict(Group='vehicle-ai-spawn',Offset=offset,Before=old.hex(),After=after.hex()))

# Shared neutral sprint handoff entry; optional omni axes remain config-gated.
optional(0x4ee050,bytes.fromhex('558bec85c9'),'OmniSprintRequest','input-binding')
for site,name,old in [(0x5a7c8e,'AdsMoveSpeed','d9048d28c49e00'),(0x5a698b,'AdsQuerySpeed','d9048528c49e00'),(0x5ac115,'AdsStateSpeed','d9048528c49e00')]:
    optional(site,bytes.fromhex(old),name,'ads')
    # The removed absolute-address operand had a HIGHLOW relocation. Disable it
    # in the active relocated table, or rebasing would corrupt the new CALL.
    matches=[e for b in pe.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.rva==site+3-0x400000 and e.type==3]
    assert len(matches)==1
    off=matches[0].struct.get_file_offset();before=bytes(data[off:off+2]);data[off:off+2]=b'\0\0'
    conditional.append(dict(Group='ads',Offset=off,Before=before.hex(),After='0000'))

# v3.9.11: two mouse-axis consumers; do not hook the shared factor globally.
for site in (0x5a99af,0x5ae27b):
    offset=pe.get_offset_from_rva(site-0x400000)
    old=b'\xe8'+struct.pack('<i',0x5a61a0-site-5)
    assert data[offset:offset+5]==old
    after=b'\xe8'+struct.pack('<i',symbols['AdsMouseSensitivity']-site-5)
    data[offset:offset+5]=after
    conditional.append(dict(Group='ads-mouse',Offset=offset,Before=old.hex(),After=after.hex()))
slot=pe.get_offset_from_rva(0x940da8-0x400000)
old=bytes(data[slot:slot+4]);assert old==struct.pack('<I',0x7f6c90)
data[slot:slot+4]=struct.pack('<I',symbols['ProneReloadPose'])
conditional.append(dict(Group='reload',Offset=slot,Before=old.hex(),After=bytes(data[slot:slot+4]).hex()))
for site,original,name in [(0x753693,0x79e610,'DirectNextItem'),(0x7536e2,0x79e660,'DirectPrevItem')]:
    offset=pe.get_offset_from_rva(site-0x400000);old=bytes(data[offset:offset+5])
    assert old==b'\xe8'+struct.pack('<i',original-site-5)
    data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols[name]-site-5)
    conditional.append(dict(Group='switch',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
site=0x4f2fb9;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes(data[offset:offset+6]);assert old==bytes.fromhex('8b9ba4feffff')
data[offset:offset+6]=b'\xe8'+struct.pack('<i',symbols['TwoWeaponCandidate']-site-5)+b'\x90'
conditional.append(dict(Group='two-weapon',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+6]).hex()))
for site,original,name in [(0x6afc30,0x6ae910,'GrenadeBindingPrimary'),(0x6afc6d,0x6aee40,'GrenadeBindingSecondary')]:
    offset=pe.get_offset_from_rva(site-0x400000);old=bytes(data[offset:offset+5])
    assert old==b'\xe8'+struct.pack('<i',original-site-5)
    data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols[name]-site-5)
    conditional.append(dict(Group='input-binding',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
# 4.9.4: this one native action37/38 consumer callsite only. Entry is untouched.
site=0x5af4b1;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes(data[offset:offset+5]);assert old==bytes.fromhex('e84a8bffff')
data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols['ProneSprintConsume']-site-5)
conditional.append(dict(Group='input-binding',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
site=0x620560;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes(data[offset:offset+6]);assert old==bytes.fromhex('558bec8b4508')
data[offset:offset+6]=b'\xe9'+struct.pack('<i',symbols['QuickFireStateHook']-site-5)+b'\x90'
conditional.append(dict(Group='grenade',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+6]).hex()))
for site,old,name in [(0x5e38e9,'038150020000','QuickEquipDelayHook'),(0x7f7430,'807e5900743e','QuickStartupHook')]:
    offset=pe.get_offset_from_rva(site-0x400000);original=bytes.fromhex(old)
    assert data[offset:offset+6]==original
    data[offset:offset+6]=(b'\xe8' if name=='QuickEquipDelayHook' else b'\xe9')+struct.pack('<i',symbols[name]-site-5)+b'\x90'
    conditional.append(dict(Group='quick-fast',Offset=offset,Before=old,After=bytes(data[offset:offset+6]).hex()))
site=0x7f746b;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes(data[offset:offset+5]);assert old==bytes.fromhex('8bcbff5048')
data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols['QuickStartupPlayHook']-site-5)
conditional.append(dict(Group='quick-fast',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
for site,original,name in [(0x6033be,0x621a60,'QuickLaunch'),(0x61014e,0x621a60,'QuickLaunch'),(0x7f75a0,0x7fe3c0,'QuickRecoverUpdateHook')]:
    offset=pe.get_offset_from_rva(site-0x400000);old=bytes(data[offset:offset+5])
    assert old==b'\xe8'+struct.pack('<i',original-site-5)
    data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols[name]-site-5)
    conditional.append(dict(Group='quick-fast',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
site=0x60c790;offset=pe.get_offset_from_rva(site-0x400000)
old=bytes(data[offset:offset+6]);assert old==bytes.fromhex('558bec568bf1')
data[offset:offset+6]=b'\xe9'+struct.pack('<i',symbols['QuickGrenadeReload']-site-5)+b'\x90'
conditional.append(dict(Group='quick-fast',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+6]).hex()))
slot=pe.get_offset_from_rva(0x940db8-0x400000)
old=bytes(data[slot:slot+4]);assert old==struct.pack('<I',0x7f6370)
data[slot:slot+4]=struct.pack('<I',symbols['AdsVisualMovement'])
conditional.append(dict(Group='weapon-visual',Offset=slot,Before=old.hex(),After=bytes(data[slot:slot+4]).hex()))

va=0x606c20;slot=pe.get_offset_from_rva(va-0x400000)
assert data[slot:slot+6]==bytes.fromhex('568bf18b460c')
data[slot:slot+6]=b'\xe9'+struct.pack('<i',symbols['ModernZoomTraceEntry']-va-5)+b'\x90'

# FB-02: clamp the 1p camera-spring zoom progress to the first ADS level.
# 0x61dcec: fld [ebp-0x34] ; fcomp [ebp-0x14] (6 bytes). Unconditional shared
# fix: hip/first ADS/single-ADS/zoom-out frames are no-ops; higher ADS levels
# keep the level-1 sway/recoil amplitude while optical zoom stays unchanged.
va=0x61dcec;slot=pe.get_offset_from_rva(va-0x400000)
assert data[slot:slot+6]==bytes.fromhex('d945ccd85dec')
data[slot:slot+6]=b'\xe9'+struct.pack('<i',symbols['SoldierSpringZoomClampHook']-va-5)+b'\x90'

va=0x7ff318;slot=pe.get_offset_from_rva(va-0x400000)
assert data[slot:slot+5]==b'\xe8'+struct.pack('<i',0x7f7a20-va-5)
data[slot:slot+5]=b'\xe8'+struct.pack('<i',symbols['ModernReloadZoomTransition']-va-5)

for va,original,name in [(0x8f5f78,0x608470,'ModernReloadSound'),(0x8f5f94,0x6087d0,'ModernReloadSoundStop')]:
    slot=pe.get_offset_from_rva(va-0x400000)
    before=bytes(data[slot:slot+4]);assert before==struct.pack('<I',original)
    after=struct.pack('<I',symbols[name]);data[slot:slot+4]=after
    conditional.append(dict(Group='modern-reload',Offset=slot,Before=before.hex(),After=after.hex()))
va=0x608903;slot=pe.get_offset_from_rva(va-0x400000)
before=bytes(data[slot:slot+5]);assert before==b'\xe8'+struct.pack('<i',0x608160-va-5)
after=b'\xe8'+struct.pack('<i',symbols['ModernReloadSoundDestroy']-va-5);data[slot:slot+5]=after
conditional.append(dict(Group='modern-reload',Offset=slot,Before=before.hex(),After=after.hex()))

slot=pe.get_offset_from_rva(0x8f5940-0x400000)
before=bytes(data[slot:slot+4]);assert before==struct.pack('<I',0x606e00)
after=struct.pack('<I',symbols['ModernReloadZoomNotice'])
data[slot:slot+4]=after
conditional.append(dict(Group='modern-reload',Offset=slot,Before=before.hex(),After=after.hex()))
slot=pe.get_offset_from_rva(0x941450-0x400000)
old=bytes(data[slot:slot+4]);assert old==struct.pack('<I',0x7ff240)
data[slot:slot+4]=struct.pack('<I',symbols['ModernReloadMessage'])
conditional.append(dict(Group='modern-reload',Offset=slot,Before=old.hex(),After=bytes(data[slot:slot+4]).hex()))
for site in [0x622428,0x622786]:
    offset=pe.get_offset_from_rva(site-0x400000);old=bytes(data[offset:offset+5])
    assert old==b'\xe8'+struct.pack('<i',0x622080-site-5)
    data[offset:offset+5]=b'\xe8'+struct.pack('<i',symbols['ModernReloadStart']-site-5)
    conditional.append(dict(Group='modern-reload',Offset=offset,Before=old.hex(),After=bytes(data[offset:offset+5]).hex()))
checksum=pe.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum')
for va,target,beforehex in [(0x4c5180,'RadialPrimaryEntryHook','558bec83ec44'),(0x4c53e0,'RadialFollowDispatchHook','e8ebedf7ff'),(0x441fff,'RadialLocalAmmoHook','ff53548d4de0'),(0x442045,'RadialLocalMedicHook','ff53548d4dc4')]:
 off=pe.get_offset_from_rva(va-0x400000);before=bytes.fromhex(beforehex);assert bytes(data[off:off+len(before)])==before
 after=(b'\xe9' if target=='RadialPrimaryEntryHook' else b'\xe8')+struct.pack('<i',symbols[target]-va-5)+b'\x90'*(len(before)-5)
 data[off:off+len(before)]=after;conditional.append(dict(Group='radial-gestures',Offset=off,Before=before.hex(),After=after.hex()))
struct.pack_into('<I',data,checksum,0)
struct.pack_into('<I',data,checksum,pefile.PE(data=data).generate_checksum())
slot=pe.get_offset_from_rva(0x941cf8-0x400000)
old=bytes(data[slot:slot+4]);assert old==struct.pack('<I',0x7ff0c0)
data[slot:slot+4]=struct.pack('<I',symbols['InspectIdle'])
conditional.append(dict(Group='inspect',Offset=slot,Before=old.hex(),After=bytes(data[slot:slot+4]).hex()))

# BF2 4.0.0: user-accepted local-player slide. Every exclusive machine-code
# site belongs to one "slide" Conditional group so disabling the feature restores
# the BF2/v3.9.11 bytes. The shared AnimationContext movement slot remains owned
# by "weapon-visual"; AdsVisualMovement now routes Slide presentation too.
def slide_vtable(slot_va,original_va,symbol,group='slide'):
    off=pe.get_offset_from_rva(slot_va-0x400000)
    before=bytes(data[off:off+4]);assert before==struct.pack('<I',original_va),(hex(slot_va),before.hex())
    rel=[e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries if e.rva==slot_va-0x400000 and e.type==3]
    assert len(rel)==1
    after=struct.pack('<I',symbols[symbol]);data[off:off+4]=after
    conditional.append(dict(Group=group,Offset=off,Before=before.hex(),After=after.hex()))

slide_vtable(0x8e7ee0,0x5ac100,'SlideP1Stance')
slide_vtable(0x917a2c,0x6ecf10,'SlideP1Consume')
slide_vtable(0x917a7c,0x6ece70,'SlideP1MoveSubmit','slide-dive-movement')

# Soldier::update's native -10 m/s skydive decision. Local infantry takes
# the original non-skydive branch; unowned calls replay the
# exact FLD/MOV pair. Remove the MOV absolute-operand relocation now overwritten
# by the relative JMP, or ASLR would corrupt its displacement.
site=0x5abaab;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('d94004a194c29e00')
assert bytes(data[off:off+8])==before
after=b'\xe9'+struct.pack('<i',symbols['JetP1SkydiveGate']-site-5)+b'\x90'*3
data[off:off+8]=after
conditional.append(dict(Group='jetpack-skydive',Offset=off,Before=before.hex(),After=after.hex()))
rel=[e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries if e.rva==site+4-0x400000 and e.type==3]
assert len(rel)==1
rel_off=rel[0].struct.get_file_offset();rel_before=bytes(data[rel_off:rel_off+2])
data[rel_off:rel_off+2]=b'\0\0'
conditional.append(dict(Group='jetpack-skydive',Offset=rel_off,Before=rel_before.hex(),After='0000'))

site=0x5a89a7;off=pe.get_offset_from_rva(site-0x400000)
before=bytes([0xe8])+struct.pack('<i',0x45b0f0-site-5);assert bytes(data[off:off+5])==before
after=bytes([0xe8])+struct.pack('<i',symbols['SlideP1CameraLerp']-site-5);data[off:off+5]=after
conditional.append(dict(Group='slide',Offset=off,Before=before.hex(),After=after.hex()))

slot_va=0x8ac5b8;off=pe.get_offset_from_rva(slot_va-0x400000)
before=struct.pack('<I',0x4fa300);assert bytes(data[off:off+4])==before
rel=[e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries if e.rva==slot_va-0x400000 and e.type==3];assert len(rel)==1
after=struct.pack('<I',symbols['SlideP1PlayerFov']);data[off:off+4]=after
conditional.append(dict(Group='slide-dive-fov',Offset=off,Before=before.hex(),After=after.hex()))

# Exact X132 getter body: original virtual target remains unchanged. Only the
# registered X544 camera caller is observed; every return is raw Player+C4.
site=0x4fa3c0;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('d981c4000000');assert bytes(data[off:off+6])==before and data[off+6]==0xc3
after=b'\xe9'+struct.pack('<i',symbols['BF2OELensFovGetterProbe']-site-5)+b'\x90'
data[off:off+6]=after
conditional.append(dict(Group='lens-fov-probe',Offset=off,Before=before.hex(),After=after.hex()))

# X544 receiver and raw outgoing word, before the untouched virtual call.
# The hook replays MOV EDX,[EAX]; PUSH ECX; MOV ECX,EAX and resumes at 453398.
site=0x453393;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('8b10518bc8');assert bytes(data[off:off+5])==before and bytes(data[off+5:off+8])==bytes.fromhex('ff5218')
after=b'\xe9'+struct.pack('<i',symbols['BF2OELensCameraReceiverHook']-site-5)
data[off:off+5]=after
conditional.append(dict(Group='lens-fov-probe',Offset=off,Before=before.hex(),After=after.hex()))

# B420 Player::update FOV block. ESI=Player, dt=[EBP+8], no live x87 value.
# A declined receipt replays this FLD and continues at A7; accepted presentation
# updates only C4 and skips the native constant-speed block to 00502625.
site=0x5025a1;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('d986c4000000');assert bytes(data[off:off+6])==before
after=b'\xe9'+struct.pack('<i',symbols['AdsFovUpdateHook']-site-5)+b'\x90'
data[off:off+6]=after
conditional.append(dict(Group='player-fov-update',Offset=off,Before=before.hex(),After=after.hex()))

impact_limits=[]
for site,name,old_value in [
    (0x855cb0,'soldier-terrain-speed-limit',9.1),
    (0x855cf0,'collision-impact-speed-limit',4.0),
    (0x855d10,'soldier-impact-speed-limit',10.0),
    (0x855d30,'soldier-impact-speed-limit-2',3.0),
]:
    off=pe.get_offset_from_rva(site-0x400000)
    before=b'h'+struct.pack('<f',old_value);assert bytes(data[off:off+5])==before,(hex(site),bytes(data[off:off+5]).hex())
    after=b'h'+struct.pack('<f',20.0);data[off:off+5]=after
    conditional.append(dict(Group='slide-dive-impact',Offset=off,Before=before.hex(),After=after.hex()))
    impact_limits.append(dict(Name=name,SiteVA=site,Old=old_value,New=20.0))

# BF2 4.1.0: four-segment passive health regeneration. All four ArmorGLComp
# vtable pointers are one conditional group; disabled means exact vanilla slots.
def health_vtable(slot_va,original_va,symbol):
    off=pe.get_offset_from_rva(slot_va-0x400000)
    before=bytes(data[off:off+4]);assert before==struct.pack('<I',original_va),(hex(slot_va),before.hex())
    rel=[e for block in pe.DIRECTORY_ENTRY_BASERELOC for e in block.entries if e.rva==slot_va-0x400000 and e.type==3]
    assert len(rel)==1
    after=struct.pack('<I',symbols[symbol]);data[off:off+4]=after
    conditional.append(dict(Group='health-regen',Offset=off,Before=before.hex(),After=after.hex()))

health_vtable(0x90b598,0x688550,'HealthRegenUpdate')
health_vtable(0x90b5b0,0x689750,'HealthRegenDamage')
health_vtable(0x90b5b4,0x688ee0,'HealthRegenHeal')
health_vtable(0x90b690,0x689910,'HealthRegenDestroy')
# N6: observe only the native local enemy KilledBy credit; this child hook is
# installed only while ordinary regeneration AND the explicit local option run.
site=0x75417e;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('8b178bcfff5220');assert bytes(data[off:off+7])==before
after=b'\xe9'+struct.pack('<i',symbols['HealthRegenLocalEnemyKillHook']-site-5)+b'\x90\x90'
data[off:off+7]=after
conditional.append(dict(Group='health-regen-kill-skip-delay',Offset=off,Before=before.hex(),After=after.hex()))
camera_pair_sites=[]
# N1 replaces only the sampler's envelope read inside a synchronous, locally
# admitted context-apply invocation. The wrappers replay every displaced native
# instruction; instance state and authored fade durations remain native.
native_transition_sites=[]
for site,raw,name in [
    (0x7f6a80,'558bec538b5d08','NativeTransitionApplyHook'),
    (0x7fe024,'d94128d84924','NativeTransitionEventWeightHook'),
    (0x7fe0b6,'d94128d84924','NativeTransitionDirectWeightHook'),
]:
    off=pe.get_offset_from_rva(site-0x400000)
    before=bytes.fromhex(raw);assert bytes(data[off:off+len(before)])==before
    after=b'\xe9'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    data[off:off+len(before)]=after
    # Context apply is now the common synchronous presentation-pass boundary.
    # Its wrapper preserves native execution with N1 OFF; N1 weight policies
    # remain conditional and NativeTransitionApplyEnter checks their own flag.
    if name!='NativeTransitionApplyHook':
        conditional.append(dict(Group='first-person-transition',Offset=off,
                                Before=before.hex(),After=after.hex()))
    native_transition_sites.append(dict(va=site,rva=site-0x400000,offset=off,
                                       before=before.hex(),after=after.hex(),
                                       continuationVA=site+len(before),export=name))
# Generic duration substitution is retired. All authored duration reads and
# their original relocations remain untouched, with either N1 switch state.
# C1 diagnostic: install the two existing shared boundaries unconditionally.
# The existing gameplay writers retain their own feature gates.
for va,target,original in [(0x7f5370,'LocalRootBoundaryHook',0x7f4e10),(0x61deb8,'RootHierarchyHook',0x7f5360)]:
 off=pe.get_offset_from_rva(va-0x400000);before=b'\xe8'+struct.pack('<i',original-va-5);assert bytes(data[off:off+5])==before
 after=b'\xe8'+struct.pack('<i',symbols[target]-va-5);data[off:off+5]=after
 camera_pair_sites.append(dict(va=va,rva=va-0x400000,offset=off,before=before.hex(),after=after.hex(),export=target))

# Local infantry vault. These call windows have no native HIGHLOW operand.
vault_sites=[]
for site,raw,name in [
    (0x6eadf9,'ddd8ff5048','VaultMovementPositionHook'),
    (0x4533a3,'8b108d4da0','VaultRendererCameraHook'),
]:
    rva=site-0x400000
    off=pe.get_offset_from_rva(rva)
    before=bytes.fromhex(raw)
    assert bytes(data[off:off+5])==before,(name,'native vault seam changed')
    assert not any(rva<=entry.rva<rva+5 and entry.type for block in pe.DIRECTORY_ENTRY_BASERELOC for entry in block.entries)
    after=b'\xe8'+struct.pack('<i',symbols[name]-site-5)
    data[off:off+5]=after
    vault_sites.append(dict(rva=rva,offset=off,before=raw,after=after.hex(),export=name))

# Local swim uses the native water response, Inside camera and Soldier flags.
# Each wrapper replays the displaced operations or supplies equivalent flag masks.
swim_sites=[]
for site,raw,name in [
    (0x6ead5c,'d9442410d84620','SwimIntegrateHook'),
    (0x6edfe8,'8a4dfb8b5588','SwimObserveWaterHook'),
    (0x5a2a19,'d986b4020000','SwimObserveEyeHook'),
    (0x5abc9c,'8b066a026a00','SwimArmVisibilityHook'),
    (0x5a7359,'8b108bc8ff522c','SwimEntryStowHook'),
    (0x7debc8,'8bc8ff5258','SwimAudioMixHook'),
    (0x7e2ce0,'8b4e188b01ff5014','SwimDeathVoiceHook'),
    (0x7e2cf6,'8b491c8b01','SwimReviveVoiceHook'),
    (0x4443dc,'e8cf320b00','SwimLocalRadioVoiceHook'),
    (0x4443af,'e8dc3b0b00','SwimNearbyRadioVoiceHook'),
    (0x4f76e8,'6a0153ff5220','SwimRadioSampleHook'),
    (0x78a9ba,'8b01ff505c','SwimDrowningInjuryVoiceHook'),
    (0x78ad4b,'8bcfff5254','SwimDrowningSprintVoiceHook'),
    (0x5abbe3,'c645fe00c645ff00','SwimDrowningHook'),
    (0x5ab973,'e8e82e0c00','SwimStaminaHook'),
]:
    rva=site-0x400000
    off=pe.get_offset_from_rva(rva)
    before=bytes.fromhex(raw)
    assert bytes(data[off:off+len(before)])==before,(name,'native swim seam changed')
    assert not any(rva<=entry.rva<rva+len(before) and entry.type for block in pe.DIRECTORY_ENTRY_BASERELOC for entry in block.entries)
    after=b'\xe8'+struct.pack('<i',symbols[name]-site-5)+b'\x90'*(len(before)-5)
    data[off:off+len(before)]=after
    swim_sites.append(dict(rva=rva,offset=off,before=raw,after=after.hex(),export=name))

# B420 HUD and specialist vtables retain their stock HIGHLOW relocation.
for site,original,name in [
    (0x926134,0x758770,'SwimHudRadioFilterHook'),
    (0x92630c,0x74fd50,'SwimHudRadioModeHook'),
    (0x933b18,0x7a0de0,'SwimHudRadioSelectHook'),
    (0x8a9f08,0x441ec0,'SwimCallSpecialistHook'),
]:
    rva=site-0x400000
    off=pe.get_offset_from_rva(rva)
    before=struct.pack('<I',original)
    assert bytes(data[off:off+4])==before,(name,'native swim command slot changed')
    assert any(entry.rva==rva and entry.type==3 for block in pe.DIRECTORY_ENTRY_BASERELOC for entry in block.entries)
    after=struct.pack('<I',symbols[name])
    data[off:off+4]=after
    swim_sites.append(dict(rva=rva,offset=off,before=before.hex(),after=after.hex(),export=name))

# C3 leaves its camera source and output windows native.
site=0x7f7390;off=pe.get_offset_from_rva(site-0x400000)
before=bytes.fromhex('558bec83ec30');assert bytes(data[off:off+6])==before
after=b'\xe9'+struct.pack('<i',symbols['MotionContextHook']-site-5)+b'\x90'
data[off:off+6]=after
camera_pair_sites.append(dict(va=site,rva=site-0x400000,offset=off,before=before.hex(),after=after.hex(),export='MotionContextHook'))
off=pe.get_offset_from_rva(0x5e3b87-0x400000);before=bytes.fromhex('8b01ff506c');assert bytes(data[off:off+5])==before
after=b'\xe8'+struct.pack('<i',symbols['FireAimBusyHook']-0x5e3b87-5);data[off:off+5]=after;conditional.append(dict(Group='fire-ads',Offset=off,Before=before.hex(),After=after.hex()))
off=pe.get_offset_from_rva(0x8f5974-0x400000);before=struct.pack('<I',0x606d10);assert bytes(data[off:off+4])==before
after=struct.pack('<I',symbols['ModernReloadZoomReset']);data[off:off+4]=after;conditional.append(dict(Group='modern-reload',Offset=off,Before=before.hex(),After=after.hex()))
# Lifecycle sites; startup/update are shared existing dispatchers.
# The only native AnimationInstance allocation and constructor. The two
# effective fade operands are stack locals in its native update function.
for va,old,new in ((0x7f7a64,'6a4c','6a5c'),
                   (0x7fe5b7,'d86124','d865f4'),(0x7fe5c8,'d94120','d945f8'),
                   (0x7fe5ec,'d87120','d875f8'),(0x7fe608,'d94120','d945f8'),
                   (0x7fe634,'d87120','d875f8'),(0x7fe64a,'d85924','d85df4'),
                   (0x7fe677,'d94124','d945f0'),(0x7fe68e,'d87124','d875f0')):
    off=pe.get_offset_from_rva(va-0x400000)
    before=bytes.fromhex(old)
    assert bytes(data[off:off+len(before)])==before,hex(va)
    data[off:off+len(before)]=bytes.fromhex(new)
for va,old,name,opcode in ((0x7f7a7c,'e80f690000','WeaponActionConstruct',b'\xe8'),
                            (0x7f7aef,'e84c640000','WeaponActionPreparePlay',b'\xe8'),
                            (0x7fe3c0,'558bec5153568bf18b4608','WeaponActionFadeUpdate',b'\xe9')):
    off=pe.get_offset_from_rva(va-0x400000)
    before=bytes.fromhex(old)
    assert bytes(data[off:off+len(before)])==before,hex(va)
    data[off:off+len(before)]=opcode+struct.pack('<i',symbols[name]-va-5)+b'\x90'*(len(before)-5)
for va,old in ((0x7fe671,'0f85b1feffff'),(0x7fe685,'0f859dfeffff'),(0x7fe6a5,'0f8b7dfeffff')):
    off=pe.get_offset_from_rva(va-0x400000)
    before=bytes.fromhex(old)
    assert bytes(data[off:off+6])==before,hex(va)
    data[off+2:off+6]=struct.pack('<i',symbols['WeaponActionFadeOutEnd']-va-6)
va=0x7fb1fa;off=pe.get_offset_from_rva(va-0x400000)
before=bytes.fromhex('e8e1a1c5ff');assert bytes(data[off:off+5])==before
after=b'\xe8'+struct.pack('<i',symbols['DirectInspectReleaseHook']-va-5);data[off:off+5]=after
for va,name,raw,kind in [(0x5a9377,'EquipmentSwitchGateHook','ff524884c0','call'),(0x7f7a20,'EquipmentPlayDispatch','558bec51817d1028230000','jump'),
 (0x608721,'EquipmentDeploySoundHook','395c8610740b8b4486108b108bc8ff5214','jump')]:
 off=pe.get_offset_from_rva(va-0x400000);before=bytes.fromhex(raw);assert bytes(data[off:off+len(before)])==before
 after=(b'\xe8' if kind=='call' else b'\xe9')+struct.pack('<i',symbols[name]-va-5)+b'\x90'*(len(before)-5);data[off:off+len(before)]=after
 if va==0x7f7a20:camera_pair_sites.append(dict(va=va,rva=va-0x400000,offset=off,before=before.hex(),after=after.hex(),export=name))
 else:conditional.append(dict(Group='equipment-lifecycle',Offset=off,Before=before.hex(),After=after.hex()))
# Unified MCX adapters share the existing Play/updater and input dispatcher.
# Only new declared HUD/refill leaves need new exact B420 windows.
for va,raw,name,group,kind in [
 (0x78b484,'8b87a0000000','AimModeGuiIndexHook','aim-mode-hud','call'),
 (0x622ff0,'8b4e5885c9','McxChamberRefillHook','mcx-chamber','jump')]:
 off=pe.get_offset_from_rva(va-0x400000);before=bytes.fromhex(raw);assert bytes(data[off:off+len(before)])==before
 after=(b'\xe8' if kind=='call' else b'\xe9')+struct.pack('<i',symbols[name]-va-5)+b'\x90'*(len(before)-5)
 data[off:off+len(before)]=after;conditional.append(dict(Group=group,Offset=off,Before=before.hex(),After=after.hex()))
va=0x8f5540;off=pe.get_offset_from_rva(va-0x400000);before=struct.pack('<I',0x622b40);assert bytes(data[off:off+4])==before
after=struct.pack('<I',symbols['McxChamberCanReload']);data[off:off+4]=after
conditional.append(dict(Group='mcx-chamber',Offset=off,Before=before.hex(),After=after.hex()))
# U13 round-counting consumers; native count getter remains unchanged.
for va,target,name in [(0x623369,0x622d40,'RoundAmmoSupplyNeeded'),(0x6233ae,0x622d40,'RoundAmmoSupplyNeeded'),(0x623384,0x623210,'RoundAmmoSupply'),(0x62345a,0x623210,'RoundAmmoSupply')]:
 off=pe.get_offset_from_rva(va-0x400000);before=b'\xe8'+struct.pack('<i',target-va-5);assert bytes(data[off:off+5])==before
 after=b'\xe8'+struct.pack('<i',symbols[name]-va-5);data[off:off+5]=after
 conditional.append(dict(Group='round-ammo',Offset=off,Before=before.hex(),After=after.hex()))
va=0x8f553c;off=pe.get_offset_from_rva(va-0x400000);before=struct.pack('<I',0x622f80);assert bytes(data[off:off+4])==before
after=struct.pack('<I',symbols['RoundAmmoFill']);data[off:off+4]=after
conditional.append(dict(Group='round-ammo',Offset=off,Before=before.hex(),After=after.hex()))
for va,raw in [(0x7a8ecc,'ff90a0000000'),(0x7a8ee1,'ff92a0000000'),(0x7a97fe,'ff92a0000000'),(0x7a9813,'ff90a0000000')]:
 off=pe.get_offset_from_rva(va-0x400000);before=bytes.fromhex(raw);assert bytes(data[off:off+6])==before
 after=b'\xe8'+struct.pack('<i',symbols['RoundAmmoHudCountHook']-va-5)+b'\x90';data[off:off+6]=after
 conditional.append(dict(Group='round-ammo',Offset=off,Before=before.hex(),After=after.hex()))
struct.pack_into('<I',data,checksum,0)
struct.pack_into('<I',data,checksum,pefile.PE(data=bytes(data)).generate_checksum())
trace_storage=verify_trace_storage(data,symbols['InputFocusTrace'])
assert data[trace_storage['fileOffset']:trace_storage['fileOffset']+trace_storage['bytes']]==trace_payload_bytes[trace_payload_storage['fileOffset']:trace_payload_storage['fileOffset']+trace_payload_storage['bytes']], 'InputFocusTrace changed during integration'
(out/'runtime-template.exe').write_bytes(data);verify_image(out/'runtime-template.exe')
metadata={
    'aiSessionApi':{'version':2,'policy':2,'snapshotBytes':96},
    # Build-owned RVA projection, NOT config_offset (a raw file offset).
    # Unbuilt branch has no valid packaged resolver; do not reuse old metadata.
    'aiSettingsQuery':{'version':1,'bytes':36,
        'queryRva':symbols['BF2OEQueryAiSettings']-pe.OPTIONAL_HEADER.ImageBase,

        'configRva':symbols['RuntimeConfig']-pe.OPTIONAL_HEADER.ImageBase,
        'configVersion':abi['ConfigVersion'],'configBytes':abi['ConfigWords']*4,
        'runtimeBindingAvailable':True},
    'inputFocusTrace':trace_storage,
    'nativeTransition':{'revision':3,'scope':'N1-existing-looped-movement-envelope-only',
                        'sites':native_transition_sites,'debugBytes':64,
                        'persistentInstanceWrites':False,'postBlendP4Writer':False,
                        'genericDurationFill':False,'transientPoseConfirmation':False},
    'infantryVault':{'sites':vault_sites},
    'infantrySwim':{'sites':swim_sites},
    'cameraPairTrace':{'sites':camera_pair_sites,'originalCopyCallRva':0x21cbaa,'originalCopyCallHex':'e81166e3ff'},
    'conditional':conditional,'config_offset':cfg,'checksum_offset':checksum,'exports':symbols,
    'template_sha256':hashlib.sha256(data).hexdigest(),
    'baseline_sha256':hashlib.sha256((out/'baseline.exe').read_bytes()).hexdigest(),
    'dive':{'config_version':abi['ConfigVersion'],'defaults':{'enabled':0,'duration_ms':900,'speed_percent':280,
                                          'vertical_milli_mps':5500,'fov_percent':30,
                                          'max_horizontal_milli_mps':36000},
            'ranges':{'fov_percent':[0,50]},'fov_hard_cap_rad':1.50},
    'jetpack':{'config_version':abi['ConfigVersion'],'defaults':{'enabled':0,'fuel_ms':4000,'recharge_delay_ms':2000,
                                             'recharge_ms':2000,'rise_percent':100,'horizontal_speed':10,
                                             'turn_ms':220,'fast_fall_accel':35}},
    'health_regen':{'config_version':abi['ConfigVersion'],'modes':{'original':0,'segmented':1,'full':2},
                    'defaults':{'mode':0,'enabled_mode':1,'damage_delay_ms':5000,'segment_fill_ms':800,'local_kill_skip_delay':False},
                    'kill_credit':{'site_static_va':0x75417e,'continuation_static_va':0x754185,'scope':'current-local-player-pending-damage-only','group':'health-regen-kill-skip-delay'},
                    'fixed':{'external_heal_grace_ms':400,'segments':4,'epsilon':0.0005}},
    'slide':{'config_version':abi['ConfigVersion'],'defaults':{'duration_ms':1200,'speed_percent':220,
                                            'trigger_speed_milli_mps':5000,'fov_percent':30,
                                            'camera_height_percent':30,'impact_speed_mps':20},
             'ranges':{'duration_ms':[1000,60000],'speed_percent':[100,600],
                       'trigger_speed_milli_mps':[1000,20000],'fov_percent':[0,50],
                       'camera_height_percent':[0,100],'impact_speed_mps':[7,50]},
             'fov_hard_cap_rad':1.50,'impact_limits':impact_limits}}
(out/'runtime.json').write_text(json.dumps(metadata,indent=2)+'\n')
print(json.dumps(metadata,indent=2))

