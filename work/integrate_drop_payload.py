from pathlib import Path
import json,hashlib,struct,base64
import pefile
abi=json.loads((Path(__file__).resolve().parent/'bf2-native/native-config-generated.json').read_text())
T=Path(__file__).resolve().parent;N=T/'artifacts/bf2-native-v440';DROP=T/'drop'
meta=json.loads((N/'runtime.json').read_text());old=(N/'runtime-template.exe').read_bytes();image=pefile.PE(data=old);pay=pefile.PE(str(DROP/'payload.exe'))
# Link timestamps are not runtime identity; normalize copied payload debug entries.
for entry in getattr(pay,"DIRECTORY_ENTRY_DEBUG",[]):entry.struct.TimeDateStamp=0
pay=pefile.PE(data=pay.write())
assert not pay.OPTIONAL_HEADER.DATA_DIRECTORY[1].VirtualAddress
baseline=(N/'baseline.exe').read_bytes();bp=pefile.PE(data=baseline)
hooks=json.loads((DROP/'MANIFEST.json').read_text())['hooks']
for h in hooks:
 off=bp.get_offset_from_rva(h['va']-0x400000);expected=bytes.fromhex(h['expected']);assert old[off:off+len(expected)]==expected,(hex(h['va']),'hook conflicts')
 for p in meta['conditional']:
  assert not max(off,p['Offset'])<min(off+len(expected),p['Offset']+len(bytes.fromhex(p['Before']))),(h,p)
first=min(x.VirtualAddress for x in pay.sections if x.Misc_VirtualSize);start=image.OPTIONAL_HEADER.SizeOfImage;pay.relocate_image(0x400000+start-first);exports={x.name.decode():pay.OPTIONAL_HEADER.ImageBase+x.address for x in pay.DIRECTORY_ENTRY_EXPORT.symbols}
sections=[x for x in pay.sections if x.Name.rstrip(b'\0')!=b'.reloc' and x.Misc_VirtualSize];align=lambda v,a:(v+a-1)//a*a
size=align(max(x.VirtualAddress+x.Misc_VirtualSize for x in sections)-first,0x1000);body=bytearray(size)
for x in sections:body[x.VirtualAddress-first:x.VirtualAddress-first+len(x.get_data())]=x.get_data()
# Pointer is a relocatable payload datum, its own HIGHLOW record is preserved below.
struct.pack_into('<I',body,exports['IntegratedDropConfig']-0x400000-start,meta['exports']['RuntimeConfig']+abi['Offsets']['RealEquipmentDropEnabled'])
struct.pack_into('<I',body,exports['IntegratedDropMotionConfig']-0x400000-start,meta['exports']['RuntimeConfig']+abi['Offsets']['RealEquipmentDropMassMilli'])
struct.pack_into('<I',body,exports['EquipmentLifecycleKitAcceptedCallback']-0x400000-start,meta['exports']['EquipmentKitAccepted'])
struct.pack_into('<I',body,exports['TravelerSuppressDropCallback']-0x400000-start,meta['exports']['CustomKitP349SuppressTravelerDrop'])
struct.pack_into('<I',body,exports['CustomKitDestructCallback']-0x400000-start,meta['exports']['CustomKitP349OnKitDestruct'])
# Preserve core/AI relocation records and append relocated drop records.
relocs={}
for b in image.DIRECTORY_ENTRY_BASERELOC:
 for e in b.entries:
  if e.type:relocs[e.rva]=e.type
for b in pay.DIRECTORY_ENTRY_BASERELOC:
 for e in b.entries:
  if e.type:relocs[e.rva+pay.OPTIONAL_HEADER.ImageBase-0x400000]=e.type
relocs[meta['exports']['CustomKitP349ReceiveNext']-0x400000]=3
relocs[exports['IntegratedDropConfig']-0x400000]=3
relocs[exports['IntegratedDropMotionConfig']-0x400000]=3
relocs[exports['EquipmentLifecycleKitAcceptedCallback']-0x400000]=3
relocs[exports['TravelerSuppressDropCallback']-0x400000]=3
relocs[exports['CustomKitDestructCallback']-0x400000]=3
blocks={}
for rva,typ in sorted(relocs.items()):blocks.setdefault(rva&~4095,[]).append((typ<<12)|(rva&4095))
rb=bytearray()
for page,entries in blocks.items():
 if len(entries)%2:entries.append(0)
 rb+=struct.pack('<II',page,8+len(entries)*2)+struct.pack('<'+'H'*len(entries),*entries)
relocoff=len(body);body+=rb;vsize=len(body);body+=bytes(align(len(body),image.OPTIONAL_HEADER.FileAlignment)-len(body))
data=bytearray(old);head=image.sections[-1].get_file_offset()+40;assert head+40<=image.OPTIONAL_HEADER.SizeOfHeaders and data[head:head+40]==bytes(40)
raw=align(len(data),image.OPTIONAL_HEADER.FileAlignment);data+=bytes(raw-len(data));data+=body
struct.pack_into('<8sIIIIIIHHI',data,head,b'.wfcfg\0\0',vsize,start,len(body),raw,0,0,0,0,0xE0000060)
struct.pack_into('<H',data,image.FILE_HEADER.get_file_offset()+2,image.FILE_HEADER.NumberOfSections+1)
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfImage'),align(start+vsize,4096))
struct.pack_into('<II',data,image.OPTIONAL_HEADER.DATA_DIRECTORY[5].get_file_offset(),start+relocoff,len(rb))
struct.pack_into('<I',data,image.get_offset_from_rva(meta['exports']['CustomKitP349ReceiveNext']-0x400000),exports['HookKitPickupBegin'])
conditional=list(meta['conditional'])
for h in hooks:
 off=bp.get_offset_from_rva(h['va']-0x400000);before=bytes.fromhex(h['expected']);after=b'\xe9'+struct.pack('<i',exports[h['export']]-h['va']-5)+b'\x90'*(len(before)-5);data[off:off+len(before)]=after
 conditional.append({'Group':'equipment-receive-shared' if h['va']==0x5A9B77 else 'kit-destruct-shared' if h['va']==0x597690 else 'real-equipment-drop','Offset':off,'Before':before.hex(),'After':after.hex()});None
struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),0);finalpe=pefile.PE(data=data);struct.pack_into('<I',data,image.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),finalpe.generate_checksum())
(N/'runtime-template.exe').write_bytes(data)

meta.update(template_sha256=hashlib.sha256(data).hexdigest(),conditional=conditional,config_version=meta['jetpack']['config_version'],config_words=json.loads((T/'bf2-native/project.json').read_text(encoding='utf-8-sig'))['NativeConfigBytes']//4,drop_exports=exports,drop_hooks=hooks,drop_config=meta['exports']['RuntimeConfig']+abi['Offsets']['RealEquipmentDropEnabled'],drop_motion_config=meta['exports']['RuntimeConfig']+abi['Offsets']['RealEquipmentDropMassMilli'])
(N/'runtime.json').write_text(json.dumps(meta,indent=2))
print('DROP_INTEGRATED',meta['template_sha256'])
