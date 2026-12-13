"""Read-only same-build identity producer; never runs any image or game."""
from pathlib import Path
import hashlib,json,re,struct
import pefile

# Mode 2 runs on the original canvas, projection and input paths. Verify their
# stock bytes in the composed image without installing a legacy HUD plan.
STOCK_CANVAS_WINDOWS=(
 (0x42d315,'8b03528bcb'),(0x3c1e6e,'8b4510d900'),(0x3ad488,'6800004844'),
 (0x352b53,'c7450c00004844'),(0x352b91,'c745f80000c8c3'),
 (0x537820,'b0588300'),(0x537824,'f0588300'),(0x537828,'40598300'),
 (0x362054,'e8c7a30300'),(0x00c519,'e8d2c9ffff'))

def query_window_bytes(payload, link_map):
 # Limit the query to its own linker extent, including local and non-exported
 # functions in the boundary search.
 with pefile.PE(str(payload)) as image:
  symbol=next((s for s in image.DIRECTORY_ENTRY_EXPORT.symbols if s.name==b'BF2OEQueryHudSettings'),None)
  if symbol is None:raise ValueError('HUD query export missing in the linked payload')
  section=image.get_section_by_rva(symbol.address)
  if section is None or not section.Characteristics&0x20000000:
   raise ValueError('HUD query export does not point to linked code')
  base=image.OPTIONAL_HEADER.ImageBase
  entry=base+symbol.address
  limit=base+section.VirtualAddress+section.SizeOfRawData
 rows=re.findall(r'^\s+[\da-fA-F]+:[\da-fA-F]+\s+(\S+)\s+([\da-fA-F]+)\s+f(?:\s|$)',
                 Path(link_map).read_text(encoding='utf-8-sig'),re.M)
 query_addresses={int(address,16) for name,address in rows if name=='_BF2OEQueryHudSettings'}
 if query_addresses!={entry}:raise ValueError('HUD query link-map entry differs from the linked export')
 following=min((int(address,16) for _,address in rows if entry<int(address,16)<limit),default=limit)
 extent=following-entry
 if not 16<=extent<=4096:raise ValueError('HUD query needs a bounded linked code window')
 return extent

def produce(template,metadata,config_header,manifest):
 raw=Path(template).read_bytes();m=json.loads(Path(metadata).read_text(encoding='utf-8-sig'))
 if hashlib.sha256(raw).hexdigest()!=m['template_sha256']:raise ValueError('final native provenance mismatch')
 p=pefile.PE(data=raw);base=p.OPTIONAL_HEADER.ImageBase;size=p.OPTIONAL_HEADER.SizeOfImage
 if p.FILE_HEADER.Machine!=0x14c or p.OPTIONAL_HEADER.Magic!=0x10b:raise ValueError('not PE32 x86')
 source=Path(config_header).read_text();fields=re.search(r'struct Config \{ u32 (.*?); \};',source).group(1).split(',')
 fields=[f.strip() for f in fields];cv=int(re.search(r'RuntimeConfigVersion=(\d+)',source).group(1))
 if fields.index('hudWidescreenMode')*4!=660:raise ValueError('HUD config offset changed')
 cfg=m['exports']['RuntimeConfig']-base;query=m['exports']['BF2OEQueryHudSettings']-base;art=m['exports']['HudProductArtifacts']-base
 def read(rva,n):
  ss=[s for s in p.sections if s.VirtualAddress<=rva and rva+n<=s.VirtualAddress+s.SizeOfRawData]
  if len(ss)!=1 or rva<0 or n<1 or rva+n>size:raise ValueError('non-file-backed range')
  at=p.get_offset_from_rva(rva)
  if at+n>len(raw):raise ValueError('raw range')
  return raw[at:at+n]
 if read(cfg,8)!=struct.pack('<II',0x32434642,cv):raise ValueError('config initial identity')
 read(cfg,len(fields)*4)
 if read(art,12)!=struct.pack('<III',0x31414448,1,84):raise ValueError('artifact DATA ABI')
 # Bind only the current EXE admission contract's three direct source windows.
 # They are the same local windows the loader validates in a target process;
 # do not resurrect the retired broader 26-window file-profile gate.
 text=Path(manifest).read_text(encoding='utf-8')
 block=re.search(r'static const Window i0windows\[\]=\{(.*?)\};',text)
 if not block:raise ValueError('EXE local contract manifest missing')
 items=re.findall(r'\{0x([0-9a-f]+),(\d+),i0w(\d+)b,i0w(\d+)r,(\d+)\}',block.group(1))
 ranges=[(int(r,16),int(n)) for r,n,_,_,_ in items]
 expected_contract=[(0x42d386,5),(0x42d404,6),(0x4358f0,70)]
 if ranges!=expected_contract or any(i!=ri or int(count)!=0 for _,_,i,ri,count in items):
  raise ValueError('current EXE local contract windows changed; review required')
 for index,(rva,count) in enumerate(ranges):
  declaration=re.search(r'static const unsigned char i0w%db\[\]=\{([^}]*)\}'%index,text)
  if not declaration:raise ValueError('EXE local contract bytes missing at window '+str(index))
  expected=bytes(int(v.strip(),0) for v in declaration.group(1).split(',') if v.strip())
  if len(expected)!=count or read(rva,count)!=expected:
   raise ValueError('EXE local contract bytes differ at RVA '+hex(rva))
 artifacts=Path(metadata).parent
 query_bytes=query_window_bytes(artifacts/'payload.exe',artifacts/'payload.map')
 if any(x['Group'] in ('hud-widescreen','hud-widescreen-reference') for x in m['conditional']):
  raise ValueError('composed image retained the retired HUD patch groups')
 for rva,encoded in STOCK_CANVAS_WINDOWS:
  expected=bytes.fromhex(encoded)
  if read(rva,len(expected))!=expected:
   raise ValueError('HUD stock canvas window differs at RVA '+hex(rva))
 ranges=[(query,query_bytes)]+ranges+[(rva,len(encoded)//2) for rva,encoded in STOCK_CANVAS_WINDOWS]
 rel=[]
 for block in getattr(p,'DIRECTORY_ENTRY_BASERELOC',[]):
  for e in block.entries:
   if e.type not in (0,3):raise ValueError('unsupported relocation')
   if e.type==3:rel.append(e.rva)
 if len(rel)!=len(set(rel)):raise ValueError('duplicate HIGHLOW operand')
 windows=[]
 for r,n in ranges:
  read(r,n);at=p.get_offset_from_rva(r);rs=sorted(x-r for x in rel if x<r+n and x+4>r)
  if any(x<0 or x+4>n for x in rs):raise ValueError('partial HIGHLOW critical window requires review')
  windows.append(dict(rva=r,hex=raw[at:at+n].hex(),relocations=rs))
 marker=b'BF2OEAIHOOKMETA1'
 marker_raw=raw.find(marker)
 if marker_raw<0 or raw.find(marker,marker_raw+1)>=0:raise ValueError('expected one BF2OE final build record')
 final_rva=p.get_rva_from_offset(marker_raw)
 if p.get_offset_from_rva(final_rva)!=marker_raw or not read(final_rva,96):raise ValueError('final build record is not fully PE-backed')
 return dict(schema='BF2OE_HUD_PRODUCT_BINDING_V2',version=2,imageBytes=size,preferredBase=base,timestamp=p.FILE_HEADER.TimeDateStamp,entryRva=p.OPTIONAL_HEADER.AddressOfEntryPoint,sectionCount=p.FILE_HEADER.NumberOfSections,headerBytes=p.OPTIONAL_HEADER.SizeOfHeaders,optionalHeaderBytes=p.FILE_HEADER.SizeOfOptionalHeader,finalBuildRva=final_rva,configRva=cfg,configBytes=len(fields)*4,configVersion=cv,modeOffset=660,queryRva=query,artifactRva=art,windows=windows,templateProvenanceSHA256=hashlib.sha256(raw).hexdigest())

def header(m):
 out=['#pragma once','namespace hud_product {']
 for i,w in enumerate(m['windows']):
  out+=['static const uint8_t b%d[]={%s};'%(i,','.join('0x'+w['hex'][j:j+2] for j in range(0,len(w['hex']),2))),
        'static const uint32_t r%d[]={%s};'%(i,','.join(map(str,w['relocations'])) or '0')]
 out+=['static const Window windows[]={']+['{%d,%d,b%d,r%d,%d},'%(w['rva'],len(w['hex'])//2,i,i,len(w['relocations'])) for i,w in enumerate(m['windows'])]+['};']
 identity=bytes.fromhex(m['templateProvenanceSHA256'])
 out+=['static const uint8_t PackagedRuntimeBuildIdentity[32]={%s};'%(','.join('0x%02x'%b for b in identity)), 'static const Binding PackagedBinding={'+','.join(str(m[k]) for k in ('version','imageBytes','preferredBase','configRva','configBytes','configVersion','modeOffset','queryRva'))+',windows,sizeof(windows)/sizeof(Window),'+','.join(str(m[k]) for k in ('timestamp','entryRva','sectionCount','headerBytes','optionalHeaderBytes','finalBuildRva'))+'};','}']
 return '\n'.join(out)+'\n'
