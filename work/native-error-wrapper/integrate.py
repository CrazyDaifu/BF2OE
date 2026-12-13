from pathlib import Path
import json,struct,base64,gzip,hashlib,sys
import pefile
T=Path(__file__).resolve().parent;W=T.parent;S=W/'bf2-native';A=W/'artifacts/bf2-native-v440'
sys.path.insert(0,str(S));from catalog_codec import read_catalog,encode_catalog
sha=lambda b:hashlib.sha256(b).hexdigest()
def load(p):return json.loads(p.read_text(encoding='utf-8-sig'))
def save(p,v):p.write_text(json.dumps(v,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
c=read_catalog(A/'features.json.gz');meta=load(A/'runtime.json');original=(A/'runtime-template.exe').read_bytes()
assert sha(original)==c['TemplateSHA256']==meta['template_sha256']
blob=(T/'artifacts/error_wrapper.bin').read_bytes();assert len(blob)==449
p=pefile.PE(data=original);sections_before=tuple((bytes(x.Name),x.VirtualAddress,x.Misc_VirtualSize,x.PointerToRawData,x.SizeOfRawData,x.Characteristics) for x in p.sections);section_count=int(p.FILE_HEADER.NumberOfSections)
hud_rva=meta['exports']['HudProductArtifacts']-p.OPTIONAL_HEADER.ImageBase;hud_raw=p.get_offset_from_rva(hud_rva);hud_empty=struct.pack('<5I',0x31414448,1,84,0,0)+bytes(64)
assert original[hud_raw:hud_raw+84]==hud_empty,'HUD artifact slot is not the canonical empty reservation before product backfill'
assert section_count==len(sections_before) and section_count>0 and p.OPTIONAL_HEADER.SizeOfHeaders==0x400
hats=[x for x in p.sections if x.Name.rstrip(b'\0')==b'.hat'];assert len(hats)==1;s=hats[0]
assert s.Characteristics==0x60000020
rva=meta['exports']['NativeErrorWrapperReserve']-p.OPTIONAL_HEADER.ImageBase;raw=p.get_offset_from_rva(rva)
assert s.VirtualAddress<=rva and rva+len(blob)<s.VirtualAddress+s.Misc_VirtualSize
assert original[raw:raw+len(blob)]==b'\x90'*449 and original[raw+len(blob)]==0xc3
assert json.loads((T/'artifacts/blob.json').read_text())['BlobRva']==rva
callrva=0x4a0f0;callraw=p.get_offset_from_rva(callrva);before=bytes.fromhex('ff1578f88700');assert original[callraw:callraw+6]==before
call=b'\xe8'+struct.pack('<i',rva-callrva-5)+b'\x90'
entry=next(e for b in p.DIRECTORY_ENTRY_BASERELOC for e in b.entries if e.rva==callrva+2 and e.type==3)
relraw=entry.struct.get_file_offset();relbefore=original[relraw:relraw+2];relafter=struct.pack('<H',entry.struct.Data&0xfff)
assert relbefore==bytes.fromhex('f230') and relafter==bytes.fromhex('f200')
candidate=bytearray(original);candidate[raw:raw+len(blob)]=blob
struct.pack_into('<I',candidate,p.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),0)
struct.pack_into('<I',candidate,p.OPTIONAL_HEADER.get_field_absolute_offset('CheckSum'),pefile.PE(data=bytes(candidate)).generate_checksum())
final=pefile.PE(data=bytes(candidate));assert final.verify_checksum() and len(candidate)==len(original)
assert final.OPTIONAL_HEADER.SizeOfImage==p.OPTIONAL_HEADER.SizeOfImage and final.OPTIONAL_HEADER.AddressOfEntryPoint==p.OPTIONAL_HEADER.AddressOfEntryPoint
assert final.OPTIONAL_HEADER.DATA_DIRECTORY[5].VirtualAddress==p.OPTIONAL_HEADER.DATA_DIRECTORY[5].VirtualAddress and final.OPTIONAL_HEADER.DATA_DIRECTORY[5].Size==p.OPTIONAL_HEADER.DATA_DIRECTORY[5].Size
assert int(final.FILE_HEADER.NumberOfSections)==section_count and len(final.sections)==section_count
sections_after=tuple((bytes(x.Name),x.VirtualAddress,x.Misc_VirtualSize,x.PointerToRawData,x.SizeOfRawData,x.Characteristics) for x in final.sections);assert sections_after==sections_before
for a,b in zip(p.sections,final.sections):assert a.PointerToRawData==b.PointerToRawData and a.SizeOfRawData==b.SizeOfRawData and a.VirtualAddress==b.VirtualAddress and a.Characteristics==b.Characteristics
stock=bytearray(gzip.decompress((W/'inputs/stock-bf2-150.gz').read_bytes()));struct.pack_into('<I',stock,c['ChecksumOffset'],0x640c20);assert sha(stock)==c['BaselineSHA256']
edits=[];i=0
while i<len(stock):
 if stock[i]==candidate[i]:i+=1;continue
 start=i
 while i<len(stock) and stock[i]!=candidate[i]:i+=1
 edits.append({'Offset':start,'Before':base64.b64encode(stock[start:i]).decode(),'After':base64.b64encode(candidate[start:i]).decode()})
c['Edits']=edits;c['Append']=base64.b64encode(candidate[len(stock):]).decode();c['TemplateSHA256']=sha(candidate)
meta['template_sha256']=sha(candidate)
info={'Schema':1,'SourceTemplateSHA256':sha(original),'PreHudTemplateSHA256':sha(candidate),'TemplateSHA256':sha(candidate),'BlobRva':rva,'BlobRawOffset':raw,'BlobBytes':len(blob),'BlobSHA256':sha(blob),'PayloadBase64':base64.b64encode(blob).decode(),'CallRva':callrva,'CallRawOffset':callraw,'CallBefore':before.hex(),'CallAfter':call.hex(),'RelocationRawOffset':relraw,'RelocationBefore':relbefore.hex(),'RelocationAfter':relafter.hex(),'SectionVirtualSizeBefore':s.Misc_VirtualSize,'SectionVirtualSizeAfter':s.Misc_VirtualSize,'SectionCountUnchanged':section_count,'RawOffsetsUnchanged':True,'PIC':True,'NewRelocations':0,'Placement':'fresh native export reservation'}
meta['nativeErrorWrapper']=info
(A/'runtime-template.exe').write_bytes(candidate);(A/'features.json.gz').write_bytes(encode_catalog(c));save(A/'runtime.json',meta);save(S/'native-error-wrapper.json',info);save(T/'artifacts/integration.json',info)
definition=load(S/'current-catalog-definition.json')
definition['HostStaticPatches']=[x for x in definition['HostStaticPatches'] if x['Group']!='fullscreen-native-error' or x['Offset']==0x494d3]
definition['HostStaticPatches'].extend([{'Group':'fullscreen-native-error','Offset':callraw,'Before':before.hex(),'After':call.hex()},{'Group':'fullscreen-native-error','Offset':relraw,'Before':relbefore.hex(),'After':relafter.hex()}])
module=next(m for m in definition['Modules'] if m['Id']=='fullscreen-native-error')
module['Description']='开启并应用后，游戏执行已支持的原生报错回调时，会先尝试让当前进程的可见主窗口最小化，再创建原始错误框。设置持续有效，无需修改器常驻；之后应用其它功能或升级重建时保留。关闭并应用或恢复 BF2.exe 可恢复原版。原始正文、按钮和错误返回/退出流程保留。下方“错误诊断”为可选采集工具。'
module['Validation']='449-byte PIC wrapper, original callback ABI and actual own Win32 window/MessageBox checks passed; BF2 fullscreen user test pending.'
save(S/'current-catalog-definition.json',definition)
contracts=load(S/'feature-contracts.json');contracts['AppendToggleSites']=[x for x in contracts['AppendToggleSites'] if x['Group']!='fullscreen-native-error'];contracts['AppendToggleSites'].append({'Group':'fullscreen-native-error','Offset':relraw,'Length':2});save(S/'feature-contracts.json',contracts)
print(json.dumps({k:info[k] for k in ['TemplateSHA256','BlobBytes','BlobRva','BlobRawOffset','CallAfter','RelocationRawOffset','RawOffsetsUnchanged','NewRelocations']},indent=2))

project=load(S/'project.json');project['NativeSHA256']=info['TemplateSHA256'];save(S/'project.json',project)
