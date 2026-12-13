from pathlib import Path
import struct,subprocess,json,os,re
T=Path(__file__).resolve().parent;O=T/'artifacts';O.mkdir(exist_ok=True)
assembler=os.environ['BF2OE_ML']
meta=json.loads((T.parent/'artifacts/bf2-native-v440/runtime.json').read_text())
blob_rva=meta['exports']['NativeErrorWrapperReserve']-0x400000
source=(T/'source/error_wrapper.asm').read_text()
source,count=re.subn(r'BLOB_RVA EQU [0-9a-f]+h',f'BLOB_RVA EQU 0{blob_rva:x}h',source,flags=re.I)
assert count==1
(O/'error_wrapper.generated.asm').write_text(source)
subprocess.run([assembler,'/nologo','/c','/coff','/Fo'+str(O/'error_wrapper.obj'),str(O/'error_wrapper.generated.asm')],check=True)
b=(O/'error_wrapper.obj').read_bytes();machine,nsec,ts,symoff,nsym,opt,flags=struct.unpack_from('<HHIIIHH',b)
assert machine==0x14c and opt==0
sections=[]
for i in range(nsec):
 at=20+i*40;name=b[at:at+8].rstrip(b'\0');size,raw,reloc,line,nrel,nline,chars=struct.unpack_from('<IIIIHHI',b,at+16)
 sections.append((name,size,raw,nrel,chars))
text=next(s for s in sections if s[0].startswith(b'.text'));assert text[3]==0,'Wrapper COFF unexpectedly needs relocation'
blob=b[text[2]:text[2]+text[1]]
stringoff=symoff+nsym*18;strings=b[stringoff:];symbols={};i=0
while i<nsym:
 at=symoff+i*18;name=b[at:at+8]
 if name[:4]==bytes(4):name=strings[struct.unpack_from('<I',name,4)[0]:].split(b'\0')[0]
 else:name=name.rstrip(b'\0')
 value,sec,typ,storage,aux=struct.unpack_from('<IhHBB',b,at+8)
 if sec>0:symbols[name.decode()]=value
 i+=1+aux
assert symbols['_BlobStart']==0 and symbols['_BlobEnd']==len(blob)
(O/'error_wrapper.bin').write_bytes(blob)
report={'Bytes':len(blob),'ReservedBytes':449,'FitsReservedCode':len(blob)==449,'BlobRva':blob_rva,'COFFRelocations':text[3],'Symbols':symbols}
(O/'blob.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
