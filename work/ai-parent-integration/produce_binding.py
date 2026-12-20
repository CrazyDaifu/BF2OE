"""Source-only packaging producer. Reads PE bytes; NEVER loads/executes an image.
Run only on the newly rebuilt FINAL composed template + matching metadata/header.
All append/integration stages must be complete and template_sha256 updated by the
trusted final packager; intermediate SizeOfImage is not a loaded image contract.
Generated header is compiled into owners; JSON digest is embedded in launcher.
The template hash is packaging provenance, NOT BF2.exe runtime admission.
"""
import argparse, hashlib, json, re, struct
from pathlib import Path

SCHEMA = 'BF2OE_AI_LIVE_BINDING_V4'
BASE_SHA = 'e8963ae258bf97ab9858949285d41e7985abf64c9a901a48f27884f4e162cb81'
SESSION_API = {
    'version': 2,
    'policy': 2,
    'snapshotBytes': 96,
    'bindExport': 'BF2OEAiSessionBindVerified',
    'snapshotExport': 'BF2OEAiSessionSnapshot',
}

class PE:
    def __init__(self, raw):
        self.raw = raw
        def u16(o): return struct.unpack_from('<H',raw,o)[0]
        def u32(o): return struct.unpack_from('<I',raw,o)[0]
        if raw[:2] != b'MZ': raise ValueError('not PE')
        p=u32(60)
        if raw[p:p+4]!=b'PE\0\0' or u16(p+4)!=0x14c: raise ValueError('not x86 PE')
        n=u16(p+6); opt=p+24; size=u16(p+20)
        if n<1 or n>96 or size<224 or u16(opt)!=0x10b: raise ValueError('invalid PE32')
        self.base=u32(opt+28); self.size=u32(opt+56); self.headers=u32(opt+60)
        self.timestamp=u32(p+8); self.entry=u32(opt+16); self.optional_bytes=size; self.section_count=n
        if not 4096 <= self.size <= 0x40000000: raise ValueError('image bounds')
        self.sections=[]
        for i in range(n):
            o=opt+size+40*i
            vs,va,rs,ro=struct.unpack_from('<IIII',raw,o+8)
            if va+max(vs,rs)>self.size or ro+rs>len(raw): raise ValueError('section bounds')
            self.sections.append((va,vs,ro,rs,u32(o+36)))
        self.relocs=[]
        rr,sz=struct.unpack_from('<II',raw,opt+96+5*8)
        if sz:
            b=self.read(rr,sz); off=0
            while off<len(b):
                page,nb=struct.unpack_from('<II',b,off)
                if nb<8 or nb%2 or off+nb>len(b): raise ValueError('relocation block')
                for j in range(off+8,off+nb,2):
                    v=struct.unpack_from('<H',b,j)[0]; typ=v>>12
                    if typ not in (0,3): raise ValueError('unsupported relocation')
                    if typ==3:self.relocs.append(page+(v&4095))
                off+=nb
    def read(self,rva,size):
        if rva<0 or size<1 or rva+size>self.size: raise ValueError('RVA bounds')
        if rva+size<=self.headers:return self.raw[rva:rva+size]
        for va,vs,ro,rs,_ in self.sections:
            if va<=rva and rva+size<=va+rs:return self.raw[ro+rva-va:ro+rva-va+size]
        raise ValueError('RVA not fully file backed')
    def window(self,rva,size):
        raw=self.read(rva,size)
        if not any(va<=rva and rva+size<=va+rs and flags&0x20000000 for va,vs,ro,rs,flags in self.sections):
            raise ValueError('identity window not executable')
        overlaps=[x for x in self.relocs if x<rva+size and x+4>rva]
        if any(x<rva or x+4>rva+size for x in overlaps):raise ValueError('partial relocation')
        return dict(rva=rva,hex=raw.hex(),relocations=[x-rva for x in overlaps])

def validate_bridge(braw, a, base_raw=None):
    """Authenticate one generated bridge/ABI pair by real PE and code bytes."""
    digest=hashlib.sha256(braw).hexdigest();bp=PE(braw)
    if (a.get('schema')!='BF2_AIDLL_STATIC_BRIDGE_V2' or a.get('abi_version')!=2
            or a.get('base_sha256','').lower()!=BASE_SHA
            or (base_raw is not None and hashlib.sha256(base_raw).hexdigest()!=BASE_SHA)
            or a.get('image_sha256','').lower()!=digest
            or a.get('mapping_offset')!=0x1000 or a.get('mapping_size')!=0xA71000
            or a.get('formal_sizes')!={'26':0x490000,'30':0xA70000}
            or a['mapping_offset']+a['formal_sizes']['30']!=a['mapping_size']
            or a['mapping_offset']+a['formal_sizes']['26']>a['mapping_size']
            or len(a.get('dispatch_entries',[]))!=17):
        raise ValueError('unsupported private bridge ABI v2 identity/layout')
    if len(braw)!=a.get('file_size') or bp.size!=a.get('image_size') or bp.base!=a.get('preferred_base'):
        raise ValueError('bridge bounds')
    for key in ('control_rva','data_rva','bridge_data_size'):
        if type(a.get(key)) is not int or a[key]<=0:raise ValueError('bridge block bounds')
    for key in ('control_rva','data_rva'):
        if a[key]+a['bridge_data_size']>bp.size:raise ValueError('bridge block bounds')
    original=PE(base_raw) if base_raw is not None else None
    ranges={}
    for entry in a['dispatch_entries']:
        if original is not None:
            expected=bytes.fromhex(entry['original_hex'])
            if original.read(entry['rva'],len(expected))!=expected:raise ValueError('bridge V022 original bytes mismatch')
        for r,h in [(entry['rva'],entry['patched_hex']),(entry['thunk_rva'],entry['thunk_hex']),(entry['trampoline_rva'],entry['trampoline_hex'])]:
            expected=bytes.fromhex(h)
            if not expected or bp.read(r,len(expected))!=expected:raise ValueError('bridge ABI bytes mismatch')
            if r in ranges and ranges[r]!=len(expected):raise ValueError('bridge duplicate identity window')
            ranges[r]=len(expected)
    for r in (a['control_rva'],0x241d0,0x24630):ranges[r]=64
    windows=[bp.window(r,n) for r,n in sorted(ranges.items())]
    for left,right in zip(windows,windows[1:]):
        if left['rva']+len(bytes.fromhex(left['hex']))>right['rva']:raise ValueError('bridge identity window overlap')
    anchors=[x['rva'] for x in a.get('original_exports',[]) if x.get('name')=='initDll']
    if len(anchors)!=1 or type(anchors[0]) is not int or not 0<=anchors[0]<bp.size:
        raise ValueError('private bridge ABI must identify exactly one in-image initDll anchor')
    return bp,windows,anchors[0]

def produce(template, metadata, config_header, bridge, abi, link_map=None):
    raw=Path(template).read_bytes(); m=json.loads(Path(metadata).read_text(encoding='utf-8-sig'))
    if hashlib.sha256(raw).hexdigest()!=m['template_sha256'].lower():raise ValueError('assembler provenance mismatch')
    pe=PE(raw); q=m['aiSettingsQuery']
    if q['version']!=1 or q['bytes']!=36:raise ValueError('query ABI')
    source=Path(config_header).read_text(); fields=re.search(r'struct Config \{ u32 (.*?); \};',source).group(1).split(',')
    fields=[f.strip() for f in fields]
    cv=int(re.search(r'RuntimeConfigVersion=(\d+)',source).group(1))
    config_bytes=len(fields)*4
    if (not 0<cv<=0xffffffff or not 20<=config_bytes<=65536 or
            (q['configVersion'],q['configBytes'])!=(cv,config_bytes) or q['configRva']%4):
        raise ValueError('unsupported config ABI')
    flags=('AiEnhancementEnabled','AiAsyncEnabled','AiAsyncDebugEnabled')
    if fields[:2]!=['magic','version'] or any(fields.count(name)!=1 for name in flags):
        raise ValueError('unsupported config field ABI')
    config=dict(rva=q['configRva'],bytes=config_bytes,version=cv,magic=0x32434642,
                parentOffset=fields.index(flags[0])*4,childOffset=fields.index(flags[1])*4,debugOffset=fields.index(flags[2])*4)
    if struct.unpack('<II',pe.read(config['rva'],8))!=(config['magic'],cv):raise ValueError('config bytes')
    pe.read(config['rva'],config['bytes'])
    session_meta=m['aiSessionApi']
    if session_meta != {k:v for k,v in SESSION_API.items() if k not in ('bindExport','snapshotExport')}:
        raise ValueError('unsupported AIL2 session API projection')
    symbols=m['exports']; qr=q['queryRva']; address=pe.base+qr
    if symbols['BF2OEQueryAiSettings']!=address or symbols['RuntimeConfig']!=pe.base+config['rva']:raise ValueError('symbol mismatch')
    if 'BF2OEAiModuleLifetime' in symbols:raise ValueError('legacy AIL1 export must be removed')
    for name in (SESSION_API['bindExport'],SESSION_API['snapshotExport']):
        if name not in symbols:raise ValueError('missing AIL2 host export: '+name)
    def mapped_code_symbols(path, required):
        """Read the same-link MSVC map for real function boundaries.

        The PE export table omits internal function symbols and may be followed
        by distant data exports.  In that case an export-only bound either
        over-captures unrelated functions or rejects a valid short API.  The
        linker map supplies adjacent public code symbols without weakening the
        existing 4 KiB window cap.
        """
        if path is None:
            return None
        path=Path(path)
        if not path.is_file():
            raise ValueError('same-build payload linker map is missing: '+str(path))
        text=path.read_text(encoding='utf-8-sig',errors='strict')
        rows=[]
        for line in text.splitlines():
            fields=line.split()
            if len(fields)<4 or not re.fullmatch(r'[0-9A-Fa-f]{4}:[0-9A-Fa-f]{8}',fields[0]):
                continue
            if not re.fullmatch(r'[0-9A-Fa-f]{8}',fields[2]):
                continue
            if 'f' not in fields[3:-1]:
                continue
            rows.append(dict(segment=int(fields[0][:4],16),name=fields[1],address=int(fields[2],16)))
        result={}
        deltas=[]
        for name in required:
            matches=[row for row in rows if row['name'] in (name,'_'+name)]
            if len(matches)!=1:
                raise ValueError('same-build linker map must identify exactly one function '+name)
            row=matches[0]
            deltas.append(symbols[name]-row['address'])
            result[name]=row
        if not deltas or any(delta!=deltas[0] for delta in deltas[1:]):
            raise ValueError('same-build linker map/export relocation mismatch')
        delta=deltas[0]
        for row in rows:
            row['runtime_address']=row['address']+delta
        return result,rows
    link_rows=mapped_code_symbols(link_map,(
        'BF2OEQueryAiSettings',SESSION_API['bindExport'],SESSION_API['snapshotExport'])) if link_map is not None else None
    def code_window(name, minimum):
        start=symbols[name]
        if type(start) is not int or not pe.base<=start<pe.base+pe.size:raise ValueError(name+' export bounds')
        if link_rows is None:
            later=sorted(set(v for v in symbols.values() if type(v) is int and v>start))
            if not later or not minimum<=later[0]-start<=4096:raise ValueError('need bounded next '+name+' symbol')
            end=later[0]
        else:
            starts,rows=link_rows
            first=starts[name]
            if first['runtime_address']!=start:
                raise ValueError('same-build linker map/export start mismatch '+name)
            later=sorted(set(row['runtime_address'] for row in rows
                if row['segment']==first['segment'] and row['runtime_address']>start))
            if not later:raise ValueError('need bounded next linker code symbol '+name)
            end=later[0]
        if not minimum<=end-start<=4096:raise ValueError('need bounded next '+name+' code symbol')
        return pe.window(start-pe.base,end-start)
    qw=code_window('BF2OEQueryAiSettings',16)
    bindw=code_window(SESSION_API['bindExport'],8)
    snapw=code_window(SESSION_API['snapshotExport'],8)
    product_windows=sorted((qw,bindw,snapw),key=lambda w:w['rva'])
    for left,right in zip(product_windows,product_windows[1:]):
        if left['rva']+len(bytes.fromhex(left['hex']))>right['rva']:raise ValueError('overlapping product identity windows')
    for w in product_windows:
        if w['rva']<config['rva']+config['bytes'] and config['rva']<w['rva']+len(bytes.fromhex(w['hex'])):
            raise ValueError('identity window overlaps mutable config')
    # Product is the fixed-base appended raw payload, not a separately exported DLL.
    query_targets={pe.base+config['rva']+off for off in (0,4,config['parentOffset'],config['childOffset'],config['debugOffset'])}
    previous=-4
    for offset in qw['relocations']:
        if offset<previous+4:raise ValueError('overlapping query relocations')
        target=struct.unpack_from('<I',bytes.fromhex(qw['hex']),offset)[0]
        if target not in query_targets:raise ValueError('unexpected query relocation target')
        previous=offset
    braw=Path(bridge).read_bytes();a=json.loads(Path(abi).read_text(encoding='utf-8-sig'))
    bp,windows,anchor=validate_bridge(braw,a)
    marker=b'BF2OEAIHOOKMETA1'
    records=[i for i in range(len(raw)) if raw.startswith(marker,i)]
    if len(records)!=1: raise ValueError('expected one final build identity marker')
    record_raw=records[0]
    record_rvas=[va+record_raw-ro for va,vs,ro,rs,flags in pe.sections if ro<=record_raw and record_raw+96<=ro+rs]
    if len(record_rvas)!=1: raise ValueError('final build identity is not backed by one PE section')
    def identity(image,final_rva):
        return dict(imageBytes=image.size,preferredBase=image.base,timestamp=image.timestamp,entryRva=image.entry,
            sectionCount=image.section_count,headerBytes=image.headers,optionalHeaderBytes=image.optional_bytes,finalBuildRva=final_rva)
    return dict(schema=SCHEMA,config=config,
        sessionApi=dict(version=SESSION_API['version'],policy=SESSION_API['policy'],snapshotBytes=SESSION_API['snapshotBytes'],
                        queryRva=qr,anchorRva=anchor,
                        bindRva=symbols[SESSION_API['bindExport']]-pe.base,
                        snapshotRva=symbols[SESSION_API['snapshotExport']]-pe.base),
        product=dict(identity(pe,record_rvas[0]),moduleName='BF2.exe',windows=product_windows),
        bridge=dict(identity(bp,0),abiVersion=a['abi_version'],mappingOffset=a['mapping_offset'],mappingSize=a['mapping_size'],formalSizes=a['formal_sizes'],relativePath='BF2OE/bin/ai-async/AIDLL.dll',sha256=hashlib.sha256(braw).hexdigest(),fileBytes=len(braw),windows=windows))

def header(m):
    # Types are defined in live_binding_core.hpp. No runtime JSON/parser trust gap.
    out=['#pragma once','// Generated by produce_binding.py from matching rebuilt sources.','namespace bf2oe_live {']
    for key in ('product','bridge'):
        for i,w in enumerate(m[key]['windows']):
            out+=['static const unsigned char %s_bytes_%d[]={%s};'%(key,i,','.join('0x'+w['hex'][j:j+2] for j in range(0,len(w['hex']),2))),
                  'static const uint32_t %s_reloc_%d[]={%s};'%(key,i,','.join(map(str,w['relocations'])) or '0')]
        out+=['static const Window %s_windows[]={'%key]
        for i,w in enumerate(m[key]['windows']):out+=['{%d,%s_bytes_%d,sizeof(%s_bytes_%d),%s_reloc_%d,%d},'%(w['rva'],key,i,key,i,key,i,len(w['relocations']))]
        out+=['};']
    c=m['config']; s=m['sessionApi']; p=m['product']; b=m['bridge']
    out+=['static constexpr Binding PackagedBinding={3,{%s},{%d,%d,%d,%d,%d,%d,%d},{%d,%d,product_windows,sizeof(product_windows)/sizeof(Window),%d,%d,%d,%d,%d,%d},{%d,%d,bridge_windows,sizeof(bridge_windows)/sizeof(Window),%d,%d,%d,%d,%d,%d}};' % (','.join(str(c[k]) for k in ('rva','bytes','version','magic','parentOffset','childOffset','debugOffset')),s['version'],s['policy'],s['snapshotBytes'],s['queryRva'],s['anchorRva'],s['bindRva'],s['snapshotRva'],p['imageBytes'],p['preferredBase'],p['timestamp'],p['entryRva'],p['sectionCount'],p['headerBytes'],p['optionalHeaderBytes'],p['finalBuildRva'],b['imageBytes'],b['preferredBase'],b['timestamp'],b['entryRva'],b['sectionCount'],b['headerBytes'],b['optionalHeaderBytes'],b['finalBuildRva']),
          'static_assert(supported_config_abi(PackagedBinding.config), "AI owner config ABI mismatch");',
          'static_assert(supported_ai_offsets(PackagedBinding.config), "AI owner field offsets mismatch");',
          'static const char BridgeSha256[]="%s";'%b['sha256'],'static const uint64_t BridgeFileBytes=%d;'%b['fileBytes'],'}']
    return '\n'.join(out)+'\n'

if __name__=='__main__':
    p=argparse.ArgumentParser();
    for name in ('template','metadata','config-header','bridge','abi','out'):p.add_argument('--'+name,required=True)
    args=p.parse_args(); m=produce(args.template,args.metadata,args.config_header,args.bridge,args.abi)
    dest=Path(args.out);dest.mkdir(parents=True,exist_ok=True)
    encoded=(json.dumps(m,sort_keys=True,separators=(',',':'))+'\n').encode()
    (dest/'live_binding.json').write_bytes(encoded);(dest/'live_binding.generated.hpp').write_text(header(m))
    (dest/'live_binding.sha256').write_text(hashlib.sha256(encoded).hexdigest()+'\n')
