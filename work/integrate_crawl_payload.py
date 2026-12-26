from pathlib import Path
import json,struct,hashlib,pefile
abi=json.loads((Path(__file__).resolve().parent/'bf2-native/native-config-generated.json').read_text())
T=Path(__file__).resolve().parent;N=T/'artifacts/bf2-native-v440';P=T/'crawl'
old=(N/'runtime-template.exe').read_bytes();image=pefile.PE(data=old);pay=pefile.PE(str(P/'crawl_payload.exe'));meta=json.loads((N/'runtime.json').read_text())
# Link timestamps are not runtime identity; normalize copied payload debug entries.
for entry in getattr(pay,"DIRECTORY_ENTRY_DEBUG",[]):entry.struct.TimeDateStamp=0
pay=pefile.PE(data=pay.write())
assert not pay.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
start=image.OPTIONAL_HEADER.SizeOfImage;first=min(s.VirtualAddress for s in pay.sections if s.Misc_VirtualSize)
pay.relocate_image(image.OPTIONAL_HEADER.ImageBase+start-first);base=pay.OPTIONAL_HEADER.ImageBase
exports={s.name.decode():base+s.address for s in pay.DIRECTORY_ENTRY_EXPORT.symbols}
sections=[s for s in pay.sections if s.Name.rstrip(b'\0')!=b'.reloc' and s.Misc_VirtualSize]
align=lambda x,a:(x+a-1)//a*a
body=bytearray(align(max(s.VirtualAddress+s.Misc_VirtualSize for s in sections)-first,4096))
for s in sections:body[s.VirtualAddress-first:s.VirtualAddress-first+len(s.get_data())]=s.get_data()
observer=exports['CustomKitMountObserver'];struct.pack_into('<I',body,observer-image.OPTIONAL_HEADER.ImageBase-start,meta['exports']['CustomKitP349ObserveMount'])
ptr=exports['IntegratedCrawlConfig'];struct.pack_into('<I',body,ptr-image.OPTIONAL_HEADER.ImageBase-start,meta['exports']['RuntimeConfig']+abi['Offsets']['CrawlEnabled'])
override=exports['CrawlWeaponOverride'];struct.pack_into('<I',body,override-image.OPTIONAL_HEADER.ImageBase-start,meta['exports']['WeaponProfileCrawlMode'])
rig=exports['CrawlRigQuery'];struct.pack_into('<I',body,rig-image.OPTIONAL_HEADER.ImageBase-start,meta['exports']['BF2OECrawlRigShape'])
relocs={e.rva:e.type for b in image.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.type}
for b in pay.DIRECTORY_ENTRY_BASERELOC:
 for e in b.entries:
  if e.type:relocs[e.rva+base-image.OPTIONAL_HEADER.ImageBase]=e.type
relocs[ptr-image.OPTIONAL_HEADER.ImageBase]=3
relocs[observer-image.OPTIONAL_HEADER.ImageBase]=3
relocs[override-image.OPTIONAL_HEADER.ImageBase]=3
relocs[rig-image.OPTIONAL_HEADER.ImageBase]=3
blocks={}
for rva,typ in sorted(relocs.items()):blocks.setdefault(rva&~4095,[]).append(typ<<12|rva&4095)
rb=bytearray()
for page,entries in blocks.items():
 if len(entries)%2:entries.append(0)
 rb+=struct.pack('<II',page,8+2*len(entries))+struct.pack('<'+'H'*len(entries),*entries)
relocoff=len(body);body+=rb
last=image.sections[-1];assert last.Characteristics&0xe0000000==0xe0000000
raw=last.PointerToRawData+start-last.VirtualAddress;assert raw>=len(old)
data=bytearray(old)+bytes(raw-len(old))+body;data+=bytes(align(len(data),512)-len(data))
struct.pack_into('<I',data,last.get_field_absolute_offset('Misc_VirtualSize'),len(data)-last.PointerToRawData)
struct.pack_into('<I',data,last.get_field_absolute_offset('SizeOfRawData'),len(data)-last.PointerToRawData)
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfImage'),align(start+len(body),4096))
struct.pack_into('<II',data,image.OPTIONAL_HEADER.DATA_DIRECTORY[5].get_file_offset(),start+relocoff,len(rb))
hooks=[(0x63f6f0,'558bec8a450888416d5dc20400','StartupMountHook'),(0x7fd1f0,'558bec81ec10010000','@CrawlLoader@12'),(0x7ff490,'558bec518b4108','@MovementDispatch@12'),(0x61f837,'8b8eb8020000','PlanePreHook'),(0x61f9b9,'8b4d088b03','PlanePartHook'),(0x61f9cd,'5f5e5b8be55d','PlanePostHook')]
# The B420 minizip opener takes the filename in EDX and the open mode on the stack.
hooks.append((0x747a50,'558bec538b5d08','@OpenOwnedZip@12'))
conditional=list(meta['conditional'])
for va,expected,name in hooks:
 off=image.get_offset_from_rva(va-image.OPTIONAL_HEADER.ImageBase);before=bytes.fromhex(expected);assert data[off:off+len(before)]==before,(hex(va),'hook overlap')
 target=exports[name];after=b'\xe9'+struct.pack('<i',target-va-5)+b'\x90'*(len(before)-5);data[off:off+len(after)]=after
 conditional.append(dict(Group='resource-startup' if name in ('StartupMountHook','@OpenOwnedZip@12') else 'crawl',Offset=off,Before=before.hex(),After=after.hex()))
# Smoke-only call sites, matched to the B420 baseline. Keep the original callee in each wrapper.
for va,original,name in [(0x6fe4e8,0x6fb5f0,'@FogLoading@8'),(0x6fe4f9,0x6fe230,'@FogLoaded@8'),
                         (0x643052,0x641be0,'@FogStarted@8'),(0x642f33,0x642bc0,'@FogStopped@8'),
                         (0x643321,0x642bc0,'@FogStopped@8'),(0x643369,0x642bc0,'@FogStopped@8'),
                         (0x4cf522,0x4c8380,'@FogStep@12')]:
 off=image.get_offset_from_rva(va-image.OPTIONAL_HEADER.ImageBase)
 before=b'\xe8'+struct.pack('<i',original-va-5)
 if data[off:off+5]!=before:raise ValueError('Smoke site overlap at '+hex(va))
 after=b'\xe8'+struct.pack('<i',exports[name]-va-5)
 data[off:off+5]=after
 conditional.append(dict(Group='smoke-mount',Offset=off,Before=before.hex(),After=after.hex()))
smoke_flag=raw+exports['SmokeMountEnabled']-image.OPTIONAL_HEADER.ImageBase-start
assert raw<=smoke_flag and smoke_flag+4<=raw+len(body) and data[smoke_flag:smoke_flag+4]==bytes(4), 'smoke mount flag must be an initially disabled payload word'
conditional.append(dict(Group='smoke-mount',Offset=smoke_flag,Before='00000000',After='01000000'))
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),0);p=pefile.PE(data=data);struct.pack_into('<I',data,p.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),p.generate_checksum())
(N/'runtime-template.exe').write_bytes(data);meta.update(conditional=conditional,crawl=dict(exports=exports,config_offset=meta['config_offset']+304,config_bytes=40,resourceVersion='0.3.3',slotFallback='original-animation plane repair after replacement refusal',Limits='8 recyclable working owners/64 immutable clones; stable process-lifetime palettes capped at16MiB; no pending eviction'),template_sha256=hashlib.sha256(data).hexdigest());(N/'runtime.json').write_text(json.dumps(meta,indent=2)+'\n')
print('CRAWL_INTEGRATED',len(hooks),'hooks',hashlib.sha256(data).hexdigest())
