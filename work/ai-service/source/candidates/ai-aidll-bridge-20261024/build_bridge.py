"""Append a no-CRT bridge and permanent inactive-first dispatch to frozen V022."""
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import runpy
import struct
import pefile

HERE=Path(__file__).resolve().parent;ROOT=HERE.parents[2]
BASE=ROOT/'releases/published/V022/AIDLL.dll'
BASE_SHA='E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81'

def align(value,boundary):return (value+boundary-1)//boundary*boundary
def jmp(src,dst,size):return b'\xe9'+struct.pack('<I',(dst-src-5)&0xffffffff)+b'\x90'*(size-5)

def main(*, output=None, layout_path=None):
    data=bytearray(BASE.read_bytes());assert hashlib.sha256(data).hexdigest().upper()==BASE_SHA
    p=pefile.PE(data=bytes(data));core=pefile.PE(str(HERE/'bridge_core.dll'))
    assert p.FILE_HEADER.Machine==core.FILE_HEADER.Machine==0x14c
    assert not getattr(core,'DIRECTORY_ENTRY_IMPORT',[]),'bridge core must not import CRT/Win32'
    image_base=p.OPTIONAL_HEADER.ImageBase;sa=p.OPTIONAL_HEADER.SectionAlignment;fa=p.OPTIONAL_HEADER.FileAlignment
    next_rva=align(max(s.VirtualAddress+max(s.Misc_VirtualSize,s.SizeOfRawData) for s in p.sections),sa)
    new_sections=[];relocs=set()
    for block in p.DIRECTORY_ENTRY_BASERELOC:
        for entry in block.entries:
            assert entry.type in (0,3)
            if entry.type:relocs.add(entry.rva)
    original_relocs=set(relocs)
    core_sections=[s for s in core.sections if s.Name.rstrip(b'\0')!=b'.reloc']
    core_delta=next_rva-min(s.VirtualAddress for s in core_sections)
    for i,section in enumerate(core_sections):
        raw=bytearray(core.get_data(section.VirtualAddress,max(section.Misc_VirtualSize,section.SizeOfRawData)))
        for block in getattr(core,'DIRECTORY_ENTRY_BASERELOC',[]):
            for entry in block.entries:
                assert entry.type in (0,3)
                if entry.type and section.VirtualAddress<=entry.rva<section.VirtualAddress+len(raw):
                    at=entry.rva-section.VirtualAddress;value=struct.unpack_from('<I',raw,at)[0]
                    assert core.OPTIONAL_HEADER.ImageBase<=value<core.OPTIONAL_HEADER.ImageBase+core.OPTIONAL_HEADER.SizeOfImage
                    struct.pack_into('<I',raw,at,value-core.OPTIONAL_HEADER.ImageBase+image_base+core_delta)
                    relocs.add(entry.rva+core_delta)
        new_sections.append(dict(name=b'.bcod' if i==0 else b'.brod',rva=section.VirtualAddress+core_delta,data=raw,characteristics=section.Characteristics))
        next_rva=max(next_rva,align(section.VirtualAddress+core_delta+max(section.Misc_VirtualSize,len(raw)),sa))
    control_symbol=next(e for e in core.DIRECTORY_ENTRY_EXPORT.symbols if e.name==b'_BF2AIBridgeControl@4')
    control_rva=control_symbol.address+core_delta
    code_rva=next_rva;data_rva=code_rva+sa
    local=runpy.run_path(str(HERE.parent/'ai-path-expanded-20261023/payload.py'))['SITES']
    cluster=runpy.run_path(str(HERE.parent/'ai-compute-batch-20261024/payload.py'))['SITES']
    code=bytearray(0x40*(len(local)+len(cluster)));control=bytearray(176)
    struct.pack_into('<8s8I',control,0,b'BF2BRG01',2,176,0,0,0,0,0,17)
    entries=[]
    for lane,sites in ((1,local),(2,cluster)):
        for kind,site in sites.items():
            index=len(entries);at=index*0x40;thunk_rva=code_rva+at;trampoline_rva=thunk_rva+0x10;dispatch_rva=data_rva+40+index*4
            original=site['original'];rva=site['rva'];assert p.get_data(rva,len(original))==original
            assert not any(rva<=v<rva+len(original) for v in original_relocs),'relocated displaced instruction needs explicit rewrite'
            code[at:at+6]=b'\xff\x25'+struct.pack('<I',image_base+dispatch_rva);relocs.add(thunk_rva+2)
            trampoline=original+jmp(trampoline_rva+len(original),rva+len(original),5)
            code[at+0x10:at+0x10+len(trampoline)]=trampoline
            target=image_base+trampoline_rva
            struct.pack_into('<I',control,40+index*4,target);relocs.add(data_rva+40+index*4)
            struct.pack_into('<I',control,108+index*4,target);relocs.add(data_rva+108+index*4)
            patched=jmp(rva,thunk_rva,len(original));offset=p.get_offset_from_rva(rva);data[offset:offset+len(patched)]=patched
            entries.append(dict(lane=lane,kind=kind,rva=rva,original_hex=original.hex(),patched_hex=patched.hex(),dispatch_rva=dispatch_rva,
                inactive_rva=data_rva+108+index*4,trampoline_rva=trampoline_rva,trampoline_hex=trampoline.hex(),trampoline_size=len(trampoline),
                thunk_rva=thunk_rva,thunk_size=6,thunk_hex=bytes(code[at:at+6]).hex(),active_entry_offset=0x100+(kind-1)*0x200))
    assert len(entries)==17
    # Permanent read-only scheduler observation has no lane dispatch or mailbox
    # reference. Keep Control/its 17 entries and their existing offsets intact.
    updater=runpy.run_path(str(HERE.parent/'ai-native-timing-20261028/updater_timing.py'))
    updater_rva=data_rva+sa
    updater_code,updater_data,updater_windows,updater_relocs=updater['build'](updater_rva,data_rva,image_base)
    control.extend(bytes(updater['DATA_OFFSET']-len(control)));control.extend(updater_data)
    assert len(control)<=sa
    for window in updater_windows:
        rva=window['rva'];original=bytes.fromhex(window['original_hex'])
        assert p.get_data(rva,len(original))==original,'scheduler observation original window mismatch'
        displaced={v for v in original_relocs if rva<=v<rva+len(original)}
        assert displaced==set(window['original_relocations']),'scheduler observation relocation mismatch'
        relocs.difference_update(displaced)
        patched=jmp(rva,window['target_rva'],len(original))
        at=p.get_offset_from_rva(rva);data[at:at+len(patched)]=patched
        window['patched_hex']=patched.hex()
    relocs.update(updater_relocs)
    new_sections.extend((dict(name=b'.brgx',rva=code_rva,data=code,characteristics=0x60000020),dict(name=b'.brgd',rva=data_rva,data=control,characteristics=0xc0000040)))
    new_sections.append(dict(name=b'.astx',rva=updater_rva,data=updater_code,characteristics=0x60000020))
    relocation_rva=align(updater_rva+len(updater_code),sa);pages=defaultdict(list)
    for rva in sorted(relocs):pages[rva&~0xfff].append((3<<12)|(rva&0xfff))
    reloc_data=bytearray()
    for page,values in sorted(pages.items()):
        if len(values)%2:values.append(0)
        reloc_data.extend(struct.pack('<II',page,8+len(values)*2)+struct.pack('<'+'H'*len(values),*values))
    new_sections.append(dict(name=b'.brgr',rva=relocation_rva,data=reloc_data,characteristics=0x42000040))
    first_header=p.sections[-1].get_file_offset()+40
    assert first_header+len(new_sections)*40<=min(p.OPTIONAL_HEADER.SizeOfHeaders,min(s.PointerToRawData for s in p.sections if s.SizeOfRawData))
    assert not any(data[first_header:first_header+len(new_sections)*40])
    sizes=[]
    for i,section in enumerate(new_sections):
        raw_offset=align(len(data),fa);raw_size=align(len(section['data']),fa);data.extend(bytes(raw_offset+raw_size-len(data)))
        data[raw_offset:raw_offset+len(section['data'])]=section['data']
        data[first_header+i*40:first_header+(i+1)*40]=struct.pack('<8sIIIIIIHHI',section['name'],len(section['data']),section['rva'],raw_size,raw_offset,0,0,0,0,section['characteristics'])
        sizes.append(dict(name=section['name'].decode(),rva=section['rva'],virtual_size=len(section['data']),raw_size=raw_size))
    image_size=align(relocation_rva+len(reloc_data),sa)
    struct.pack_into('<H',data,p.FILE_HEADER.get_field_absolute_offset('NumberOfSections'),len(p.sections)+len(new_sections))
    struct.pack_into('<I',data,p.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfImage'),image_size)
    code_size=p.OPTIONAL_HEADER.SizeOfCode+sum(align(len(s['data']),fa) for s in new_sections if s['characteristics']&0x20)
    struct.pack_into('<I',data,p.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfCode'),code_size)
    reloc_dir=p.OPTIONAL_HEADER.DATA_DIRECTORY[5];struct.pack_into('<II',data,reloc_dir.get_file_offset(),relocation_rva,len(reloc_data))
    checksum=p.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum');struct.pack_into('<I',data,checksum,0)
    struct.pack_into('<I',data,checksum,pefile.PE(data=bytes(data)).generate_checksum())
    output=Path(output) if output is not None else HERE/'output'
    output.mkdir(parents=True,exist_ok=True);(output/'AIDLL.dll').write_bytes(data)
    manifest=dict(schema='BF2_AIDLL_STATIC_BRIDGE_V2',abi_version=2,base_sha256=BASE_SHA,image_sha256=hashlib.sha256(data).hexdigest().upper(),
        image_size=image_size,file_size=len(data),preferred_base=image_base,control_rva=control_rva,data_rva=data_rva,bridge_data_size=176,
        request_size=256,shared_descriptor_size=64,mapping_size=0xA71000,mapping_offset=0x1000,formal_sizes={26:0x490000,30:0xA70000},
        parent_flag_offset=16,active_local_offset=20,active_cluster_offset=24,local_base_offset=28,cluster_base_offset=32,
        owner_module_offset=0x40,owner_control_rva_offset=0x44,dispatch_entries=entries,sections=sizes,relocation_entries=len(relocs),
        original_exports=[dict(name=e.name.decode(),rva=e.address) for e in p.DIRECTORY_ENTRY_EXPORT.symbols],
        initialization='Explicit WINAPI BridgeControl(request*) only, no DllMain changes.',scope='STATIC_CANDIDATE_NO_GAME_DEPLOYMENT')
    manifest['updater_timing']=dict(schema='native-updater-aggregate-v1',
        data_rva=data_rva+updater['DATA_OFFSET'],snapshot_size=updater['SNAPSHOT_SIZE'],
        storage_size=updater['SIZE'],code_rva=updater_rva,code_size=len(updater_code),windows=updater_windows,
        scope='process-lifetime elapsed TSC aggregates; permanent image only; no lane ABI change')
    (output/'ABI.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
    lines=['#pragma once','#include <cstdint>','namespace bf2_bridge {',f'inline constexpr std::uint32_t BridgeControlRva=0x{control_rva:X},DataRva=0x{data_rva:X},BridgeDataRva=DataRva,BridgeImageSize=0x{image_size:X};',
        'struct HookRange { std::uint32_t lane,kind,rva,size,dispatch_rva,trampoline_rva,thunk_rva,thunk_size,trampoline_size; };','inline constexpr HookRange HookRanges[]={']
    for e in entries:lines.append('{'+','.join('0x%X'%v for v in (e['lane'],e['kind'],e['rva'],len(bytes.fromhex(e['original_hex'])),e['dispatch_rva'],e['trampoline_rva'],e['thunk_rva'],e['thunk_size'],e['trampoline_size']))+'},')
    lines.append('};')
    for key,label in (('original_hex','OriginalBytes'),('patched_hex','PatchedBytes')):
        lines.append('inline constexpr unsigned char '+label+'[17][8]={')
        for entry in entries:lines.append('{'+','.join('0x%02X'%v for v in bytes.fromhex(entry[key]))+'},')
        lines.append('};')
    lines.append('}');(Path(layout_path) if layout_path is not None else HERE/'bridge_layout.hpp').write_text('\n'.join(lines)+'\n',encoding='utf-8')
    check=pefile.PE(str(output/'AIDLL.dll'));assert check.OPTIONAL_HEADER.AddressOfEntryPoint==p.OPTIONAL_HEADER.AddressOfEntryPoint
    assert [(e.name,e.address) for e in check.DIRECTORY_ENTRY_EXPORT.symbols]==[(e.name,e.address) for e in p.DIRECTORY_ENTRY_EXPORT.symbols]
    assert check.OPTIONAL_HEADER.DATA_DIRECTORY[10].VirtualAddress==p.OPTIONAL_HEADER.DATA_DIRECTORY[10].VirtualAddress
    assert set(e.rva for b in check.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.type)==relocs
    print(json.dumps({k:manifest[k] for k in ('image_sha256','image_size','control_rva','data_rva','relocation_entries')},indent=2))

if __name__=='__main__':main()
