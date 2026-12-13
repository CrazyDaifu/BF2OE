"""Compile production audio_route.hpp as x86 and test with mocked Win32 APIs.
Read-only PE inspection; no uploaded DLL, Windows loader, audio API, or game runs.
Requires g++, binutils, pefile and unicorn. This is not an MSVC/game acceptance run.
"""
from pathlib import Path
import argparse, struct, subprocess, tempfile, zipfile
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EAX

root=Path(__file__).resolve().parent.parent
parser=argparse.ArgumentParser()
parser.add_argument('--payload-dir',type=Path)
args=parser.parse_args()
names=['BF2Audio.dll','BF2OpenAL.dll','BF2OpenAL_EAXBase.dll']
if args.payload_dir:
 payload=[(args.payload_dir/name).read_bytes() for name in names]
else:
 with zipfile.ZipFile(root.parents[1]/'bf2-native/Assets/BF2AudioRedux-1.3.0.zip') as archive:
  payload=[archive.read('BF2AudioRedux/'+name) for name in names]
source=(root/'ai_route.hpp').read_text()
sha=source[source.index('class Sha256 {'):source.index('\nstruct Operations {')]
paths=source[source.index('static DWORD length('):source.index('static bool same_file(')]
def extra_export(data, extra_name=b'zzAdditionalExport'):
 """Append an ordinary data section with a rebuilt export directory; no code."""
 pe=pefile.PE(data=data);data=bytearray(data)
 align=lambda value,boundary:(value+boundary-1)//boundary*boundary
 rva=align(pe.OPTIONAL_HEADER.SizeOfImage,pe.OPTIONAL_HEADER.SectionAlignment)
 raw=align(len(data),pe.OPTIONAL_HEADER.FileAlignment)
 old=pe.DIRECTORY_ENTRY_EXPORT;entries=[(x.name,x.ordinal,x.address) for x in old.symbols if x.name]
 wrapper=next((x.address for x in old.symbols if x.name==b'alSourcei'),entries[0][2])
 entries.append((extra_name,max(x[1] for x in entries)+1,wrapper));entries.sort()
 base=old.struct.Base;functions=max(x[1] for x in entries)-base+1
 area=bytearray(40+functions*4+len(entries)*6);eat=40;npt=eat+functions*4;notable=npt+len(entries)*4
 for n,(name,ordinal,address) in enumerate(entries):
  struct.pack_into('<I',area,eat+(ordinal-base)*4,address)
  struct.pack_into('<I',area,npt+n*4,rva+len(area));struct.pack_into('<H',area,notable+n*2,ordinal-base)
  area+=name+b'\0'
 struct.pack_into('<IIHHIIIIIII',area,0,0,0,0,0,old.struct.Name,base,functions,len(entries),rva+eat,rva+npt,rva+notable)
 section_at=pe.sections[-1].get_file_offset()+40
 assert section_at+40<=pe.OPTIONAL_HEADER.SizeOfHeaders
 rawsize=align(len(area),pe.OPTIONAL_HEADER.FileAlignment)
 struct.pack_into('<8sIIIIIIHHI',data,section_at,b'.audtest',len(area),rva,rawsize,raw,0,0,0,0,0x40000040)
 struct.pack_into('<H',data,pe.FILE_HEADER.get_field_absolute_offset('NumberOfSections'),len(pe.sections)+1)
 struct.pack_into('<I',data,pe.OPTIONAL_HEADER.get_field_absolute_offset('SizeOfImage'),align(rva+len(area),pe.OPTIONAL_HEADER.SectionAlignment))
 export_at=pe.OPTIONAL_HEADER.DATA_DIRECTORY[0].get_file_offset();struct.pack_into('<II',data,export_at,rva,len(area))
 data+=b'\0'*(raw-len(data))+area+b'\0'*(rawsize-len(area))
 return data
checks=0
with tempfile.TemporaryDirectory(prefix='bf2oe-audio-native-') as directory:
 p=Path(directory)
 (p/'audio_test_sha256.inc').write_text(sha)
 (p/'audio_test_path.inc').write_text(paths)
 command=['g++','-m32','-std=c++11','-O1','-fshort-wchar','-ffreestanding','-fno-builtin','-fno-exceptions','-fno-rtti','-fno-pic','-fno-pie','-fno-stack-protector','-fno-asynchronous-unwind-tables','-I',str(root),'-I',str(p),'-c',str(root/'tests/audio_route_fixture.cpp'),'-o',str(p/'fixture.o')]
 subprocess.run(command,check=True)
 subprocess.run(['ld','-m','elf_i386','-Ttext=0x100000','-Tdata=0x120000','-e','FixturePrepare',str(p/'fixture.o'),'-o',str(p/'fixture.elf')],check=True)
 subprocess.run(['objcopy','-O','binary',str(p/'fixture.elf'),str(p/'fixture.bin')],check=True)
 symbols={line.split()[2]:int(line.split()[0],16) for line in subprocess.check_output(['nm',str(p/'fixture.elf')],text=True).splitlines() if len(line.split())==3}
 binary=(p/'fixture.bin').read_bytes()
 class Fixture:
  def __init__(self,files=None):
   if files is None:files=[data+b"fixture overlay" for data in payload]
   self.u=Uc(UC_ARCH_X86,UC_MODE_32)
   for address,size in [(0x100000,0x100000),(0x300000,0x100000),(0x1000000,0x2000000),(0x4000000,0x600000)]:self.u.mem_map(address,size)
   self.u.mem_write(0x100000,binary)
   for i,data in enumerate(files):
    address=0x1000000+i*0x800000;self.u.mem_write(address,bytes(data));self.put('FixtureFiles',address,i);self.put('FixtureSizes',len(data),i)
   self.put('FixtureVersionMinor',2)
   self.put('FixtureVersionBuild',7601)
  def put(self,name,value,index=0):self.u.mem_write(symbols[name]+4*index,struct.pack('<I',value))
  def get(self,name,index=0):return struct.unpack('<I',self.u.mem_read(symbols[name]+4*index,4))[0]
  def call(self,name,*args):
   self.u.reg_write(UC_X86_REG_ESP,0x3ff000)
   self.u.mem_write(0x3ff000,struct.pack('<'+'I'*(len(args)+1),0x1ff000,*args))
   self.u.emu_start(symbols[name],0x1ff000,count=3000000000)
   assert self.u.reg_read(UC_X86_REG_ESP)==0x3ff004, name+' stack ownership'
   return self.u.reg_read(UC_X86_REG_EAX)
  def check(self):assert self.get('FixtureWrongCall')==0
 def tested():
  global checks;checks+=1
 def prepare_failure(files,expected):
  f=Fixture([data+b"fixture overlay" for data in files]);assert f.call('FixturePrepare')==expected
  assert f.get('FixtureActiveFiles')==0 and f.get('FixtureLoadCount')==0;f.check();tested()
 # Exact official payload has only the original factory/shutdown exports.
 pe=pefile.PE(data=payload[0]);assert [(x.ordinal,x.name) for x in pe.DIRECTORY_ENTRY_EXPORT.symbols]==[(1,b'getSoundEngine'),(2,b'shutdownSoundEngine')]
 f=Fixture(payload);assert f.call('FixturePrepare')==0;assert f.call('FixtureOfficial')==7
 assert f.get('FixtureActiveFiles')==7 and f.get('FixtureLoadCount')==0;tested()
 # LastError and one EXE-owned reference per request; no control/factory probes.
 f.put('FixtureError',1234);assert f.call('FixtureLoad')==200
 assert f.get('FixtureLastLoadIncoming')==1234 and f.get('FixtureError')==4321
 assert f.get('FixtureRefs')==1 and f.get('FixtureProcCount')==2 and f.get('FixtureCloses')==0
 assert f.call('FixtureObservation')==1 and f.call('FixtureSelected')==1;tested()
 assert f.call('FixtureLoad')==200 and f.get('FixtureRefs')==2 and f.get('FixtureLoadCount')==2
 assert f.get('FixtureOpens')==3 and f.get('FixtureActiveFiles')==7;tested()
 # Snapshot-only observation: nothing loaded to manufacture an ACTIVE status.
 f.put('FixtureLoadedMask',7);assert f.call('FixtureObserve')==0 and f.call('FixtureObservation')==2
 assert f.get('FixtureLoadCount')==2 and f.get('FixtureProcCount')==4;tested()
 # Stale frontend observation is replaced by a fresh snapshot, not dereferenced.
 f.put('FixtureLoadedMask',0);f.put('FixtureRefs',0);f.put('FixtureModuleOffset',10)
 assert f.call('FixtureObserve')==0 and f.call('FixtureObservation')==0
 assert f.call('FixtureLoad')==210 and f.get('FixtureFreeCount')==0 and f.get('FixtureActiveFiles')==7;f.check();tested()
 f.call('FixtureRelease');assert f.get('FixtureCloses')==3 and f.get('FixtureRefs')==1;tested()
 # Different hashes / overlay lengths are identification differences, not denial.
 changed=[bytearray(data) for data in payload]
 for data in changed:data[-1]^=1
 f=Fixture(changed);assert f.call('FixturePrepare')==0 and f.call('FixtureOfficial')==0;tested()
 f=Fixture([data+b'custom overlay' for data in payload]);assert f.call('FixturePrepare')==0 and f.call('FixtureOfficial')==0;tested()
 # Additional exports, including long unrelated names, are allowed.
 for extra_name in [b'zzAdditionalExport',b'zz'+b'Extra'*40]:
  f=Fixture([extra_export(data,extra_name) for data in payload]);assert f.call('FixturePrepare')==0;tested()
 # PE version-resource-related header fields are not exact-version allowlists.
 changed=[bytearray(data+b"fixture overlay") for data in payload]
 for data in changed:
  pe=pefile.PE(data=data);struct.pack_into('<H',data,pe.OPTIONAL_HEADER.get_field_absolute_offset('MajorImageVersion'),123)
 f=Fixture(changed);assert f.call('FixturePrepare')==0;tested()
 # A valid shorter PE32 optional header may declare only its used directories.
 changed=[bytearray(data+b'fixture overlay') for data in payload]
 pe=pefile.PE(data=changed[0]);coff=pe.DOS_HEADER.e_lfanew+4;optional=coff+20
 oldtable=optional+pe.FILE_HEADER.SizeOfOptionalHeader;newtable=optional+104;tablebytes=40*pe.FILE_HEADER.NumberOfSections
 changed[0][newtable:newtable+tablebytes]=bytes(changed[0][oldtable:oldtable+tablebytes])
 struct.pack_into('<H',changed[0],coff+16,104);struct.pack_into('<I',changed[0],optional+92,1)
 f=Fixture(changed);assert f.call('FixturePrepare')==0;tested()
 # A declared directory count beyond the actual optional header remains invalid.
 struct.pack_into('<I',changed[0],optional+92,16);prepare_failure(changed,193)
 # A changed wrapper ordinal is valid: only actual ordinal stubs constrain pairing.
 changed=[bytearray(data+b"fixture overlay") for data in payload]
 pe=pefile.PE(data=changed[2]);exports=pe.DIRECTORY_ENTRY_EXPORT;names_by_index=[x.name for x in exports.symbols]
 a=names_by_index.index(b'alSourcei');b=names_by_index.index(b'alSourcef');at=pe.get_offset_from_rva(exports.struct.AddressOfNameOrdinals)
 wa=struct.unpack_from('<H',changed[2],at+a*2)[0];wb=struct.unpack_from('<H',changed[2],at+b*2)[0]
 struct.pack_into('<H',changed[2],at+a*2,wb);struct.pack_into('<H',changed[2],at+b*2,wa)
 f=Fixture(changed);assert f.call('FixturePrepare')==0;tested()
 # Same-sized valid PE with the wrong required ordinal cannot silently pair.
 changed=[bytearray(data+b"fixture overlay") for data in payload]
 pe=pefile.PE(data=changed[2]);exports=pe.DIRECTORY_ENTRY_EXPORT;names_by_index=[x.name for x in exports.symbols]
 a=names_by_index.index(b'alBufferData');b=names_by_index.index(b'alBufferf');at=pe.get_offset_from_rva(exports.struct.AddressOfNameOrdinals)
 wa=struct.unpack_from('<H',changed[2],at+a*2)[0];wb=struct.unpack_from('<H',changed[2],at+b*2)[0]
 struct.pack_into('<H',changed[2],at+a*2,wb);struct.pack_into('<H',changed[2],at+b*2,wa)
 prepare_failure(changed,1154)
 # Missing original frontend export, invalid architecture, malformed PE bounds.
 for i in range(3):
  changed=list(payload);data=bytearray(payload[i]);pe=pefile.PE(data=data)
  struct.pack_into('<H',data,pe.FILE_HEADER.get_field_absolute_offset('Machine'),0x8664);changed[i]=data;prepare_failure(changed,193)
 changed=list(payload);data=bytearray(payload[0]);pe=pefile.PE(data=data);ex=pe.DIRECTORY_ENTRY_EXPORT.symbols[0];data[ex.name_offset]=ord('z');changed[0]=data;prepare_failure(changed,127)
 changed=list(payload);changed[1]=payload[1][:90];prepare_failure(changed,193)
 changed=list(payload);data=bytearray(payload[1]);struct.pack_into('<I',data,60,0xfffffff0);changed[1]=data;prepare_failure(changed,193)
 # File / snapshot failures fail closed, close all opened handles, and never load.
 for key,value,expected in [('FixtureMissingFile',2,2),('FixtureReadError',30,30),('FixtureSnapshotError',5,5),('FixtureFirstError',5,5),('FixtureNextError',5,5),('FixtureCompareError',1,13),('FixtureForeignMask',1,183),('FixtureForeignMask',2,183),('FixtureForeignMask',4,183),('FixtureVersionMinor',0,1150)]:
  f=Fixture();f.put(key,value);assert f.call('FixturePrepare')==expected,(key,f.get('FixtureError'));assert f.get('FixtureActiveFiles')==0 and f.get('FixtureLoadCount')==0;tested()
 # Win7 SP1 is a component target, not acceptance of the entire BF2OE host.
 for build,expected in [(0,1150),(7600,1150),(7601,0),(7602,0)]:
  f=Fixture();f.put('FixtureVersionMinor',1);f.put('FixtureVersionBuild',build)
  assert f.call('FixturePrepare')==expected,('Win7 build',build,f.get('FixtureError'))
  assert f.get('FixtureLoadCount')==0 and f.get('FixtureActiveFiles')==(7 if expected==0 else 0);tested()
 f=Fixture();f.put('FixtureSnapshotTransient',2);assert f.call('FixturePrepare')==0;tested()
 # Same-directory preloaded modules are allowed; only foreign paths conflict.
 f=Fixture();f.put('FixtureLoadedMask',7);assert f.call('FixturePrepare')==0;tested()
 # Failed first acquisition cleans files; invalid path/export frees only its reference.
 for key,value,expected,frees in [('FixtureLoadError',126,126,0),('FixtureWrongPath',1,1154,1),('FixtureMissingExport',1,127,1),('FixtureMissingExport',2,127,1),('FixtureForeignMask',2,183,0),('FixtureSnapshotError',5,5,0)]:
  f=Fixture();assert f.call('FixturePrepare')==0;f.put(key,value);assert f.call('FixtureLoad')==0
  assert f.get('FixtureError')==expected and f.get('FixtureFreeCount')==frees and f.get('FixtureActiveFiles')==0;tested()
 # Later failure must not release earlier EXE references or unlock its selected trio.
 f=Fixture();assert f.call('FixturePrepare')==0 and f.call('FixtureLoad')==200
 f.put('FixtureMissingExport',2);assert f.call('FixtureLoad')==0
 assert f.get('FixtureRefs')==1 and f.get('FixtureFreeCount')==1 and f.get('FixtureActiveFiles')==7;f.check();tested()
 # Exact native caller and IAT instruction bytes remain mandatory.
 f=Fixture();base=0x4000000;callsite=base+0x3e177a;caller=base+0x3e1780;name=base+0x500000
 f.u.mem_write(callsite,b'\xff\x15'+struct.pack('<I',base+0x47f1b8));f.u.mem_write(name,b'.\\bF2AuDio.DlL\0')
 assert f.call('FixtureRequest',name,caller,base)==1
 assert f.call('FixtureRequest',name,caller+1,base)==0
 f.u.mem_write(callsite,b'\x90');assert f.call('FixtureRequest',name,caller,base)==0;tested()
 # OFF and observer publication contracts are source-checked separately from mocks.
 startup=(root/'missing_texture_startup.cpp').read_text();route=(root/'audio_route.hpp').read_text()
 for forbidden in ['BF2AudioReduxControlV1','BF2_FRONTEND_','audioStatusWorker','audioSleep','audioQueryStarted','audio rc1']:
  assert forbidden not in startup+route,forbidden
 assert 'if(BF2OEAudioEnhancementEnabled()&&bf2oe_audio_route::native_request' in startup
 assert 'if(ex&&(file||flags))' in startup and '0x47F1B8' in startup and 'publishObservers(loadA,loadExA,procedure,freeLibrary)' in startup
 assert 'device state unobserved' in startup and 'System unsupported' not in startup
 tested()
print(f'PASS: {checks} x86 native audio protocol/static-PE scenarios; no DLL execution or game launch')
