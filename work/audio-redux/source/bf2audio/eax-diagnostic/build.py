from pathlib import Path
import runpy,subprocess,struct,json
R=Path(__file__).resolve().parents[2];T=R/'temp/eax-diagnostic-build';T.mkdir(parents=True,exist_ok=True)
def fixed(s,n):
 b=s.encode('ascii')+b'\0';assert len(b)<=n;return b+bytes(n-len(b))
def helper():
 cmd='''@echo off
call "C:\\Program Files\\Microsoft Visual Studio\\18\\Community\\VC\\Auxiliary\\Build\\vcvars32.bat" -vcvars_ver=14.44
if errorlevel 1 exit /b 1
cl /nologo /c /O2 /GS- /GR- /Zl /Gy- /arch:IA32 /Fo:temp\\eax-diagnostic-build\\diagnostic.obj bf2audio\\eax-diagnostic\\diagnostic.cpp
'''
 (T/'build.cmd').write_text(cmd)
 with (T/'build.log').open('wb') as f:subprocess.run(['cmd','/d','/c',str(T/'build.cmd')],cwd=R,stdout=f,stderr=subprocess.STDOUT,check=True)
 obj=(T/'diagnostic.obj').read_bytes();machine,count,_,symoff,ns,opt,_=struct.unpack_from('<HHIIIHH',obj);assert machine==0x14c and opt==0
 sections=[struct.unpack_from('<8sIIIIIIHHI',obj,20+i*40) for i in range(count)];strings=obj[symoff+ns*18:];symbols={};i=0
 while i<ns:
  name,value,num,_,_,aux=struct.unpack_from('<8sIhHBB',obj,symoff+i*18)
  if name[:4]==bytes(4):name=strings[struct.unpack_from('<I',name,4)[0]:].split(b'\0',1)[0]
  else:name=name.rstrip(b'\0')
  symbols[i]=(name.decode(),value,num);i+=1+aux
 code=bytearray();starts={};selected=[]
 for sn,s in enumerate(sections,1):
  if s[0].startswith(b'.text'):
   while len(code)%16:code.append(0x90)
   starts[sn]=len(code);code.extend(obj[s[4]:s[4]+s[3]]);selected.append((sn,s))
 links=[]
 for sn,s in selected:
  for i in range(s[7]):
   at,index,kind=struct.unpack_from('<IIH',obj,s[5]+i*10);name,val,num=symbols[index];assert kind==0x14 and num in starts,(name,kind,num)
   at+=starts[sn];target=starts[num]+val;delta=struct.unpack_from('<i',code,at)[0]+target-at-4;struct.pack_into('<i',code,at,delta);links.append(dict(offset=at,target=target,symbol=name))
 entries=[starts[n]+v for name,v,n in symbols.values() if name=='_EaxDiagnostic' and n in starts];assert len(entries)==1
 names=['GetEnvironmentVariableW','CreateFileW','WriteFile','CloseHandle','GetFileSizeEx','GetTickCount','GetCurrentThreadId','GetCurrentProcessId']
 events=['none','object_create','preset_loaded','device_published','wait_global_off','wait_device_off','wait_callback','wait_resolver','wait_query','wait_no_current','wait_foreign_current','applied','submit_failed','log_limit','applied_floor','applied_active']
 keys=['EAXEV2 event=',' tick=',' tid=',' reverb=',' device=',' expected=',' detail=',' epoch=',' hash=',' room=',' roomLF=',' flags=',' seq=',' pid=']
 data=fixed('kernel32.dll',16)+b''.join(fixed(n,32) for n in names)+b''.join(fixed(n,24) for n in events)+b''.join(fixed(n,16) for n in keys)
 env='BF2AUDIO_EAX_LOG'.encode('utf-16le')+bytes(2);data+=env+bytes(64-len(env))
 (T/'coff-links.json').write_text(json.dumps(links,indent=2))
 return dict(code=bytes(code),entry=entries[0],strings=data,level_events=True),links
if __name__=='__main__':
 diagnostic,links=helper();ready=runpy.run_path(str(R/'bf2audio/eax-ready/build.py'))
 def payload(rva):return ready['payload'](rva,diagnostic)
 ready['builder']['main'](payload_builder=payload,prefix='bf2audio-eax-level-diagnostic-',allocation=0x304,extra_specs=[(0x1546f,bytes.fromhex('c6 83 e0 00 00 00 01'),'loaded'),(0x5bec,bytes.fromhex('89 46 2c eb 3c'),'audio_init',b'\xe9')])
 for kind in ('win7-near-bass','formal-1.2.0'):
  o=R/'artifacts'/('bf2audio-eax-level-diagnostic-'+kind+'-candidate');m=json.loads((o/'manifest.json').read_text());m.update(diagnostic=dict(schema='EAXEV2',accepted_level_threshold=-10000,enabled_by='BF2AUDIO_EAX_LOG absolute output path; unset by default',state_bytes=536,per_object_line_limit=512,file_size_soft_limit=1048576,coff_internal_rel32=links));(o/'manifest.json').write_text(json.dumps(m,indent=2),encoding='utf-8')
