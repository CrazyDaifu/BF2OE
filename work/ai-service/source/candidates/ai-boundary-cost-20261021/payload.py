"""Bounded synchronous timing/input snapshots; native targets remain untouched."""
import struct

SITES={
    1:{'name':'grid_begin','rva':0x420D32,'original':bytes.fromhex('ff908c000000'),'prefix':'','slot':0x8C,'return_rva':0x420D38,'target_rva':0x2E2580},
    2:{'name':'grid_end','rva':0x420D38,'original':bytes.fromhex('5dc21400cc')},
    3:{'name':'scan68_begin','rva':0x418B18,'original':bytes.fromhex('8d551452ff5068'),'prefix':'8d551452','slot':0x68,'return_rva':0x418B1F,'target_rva':0x326F40},
    4:{'name':'scan70_begin','rva':0x418B70,'original':bytes.fromhex('8b0152ff5070'),'prefix':'8b0152','slot':0x70,'return_rva':0x418B76,'target_rva':0x327560},
    5:{'name':'scan_end','rva':0x418B76,'original':bytes.fromhex('d9068ac8d94604')},
}
ENTRY_RVA,ENTRY_ORIGINAL=SITES[1]['rva'],SITES[1]['original']
EXIT_RVA_ARGUMENT=','.join(str(SITES[k]['rva']) for k in (2,3,4,5))
EXIT_HEX_ARGUMENT=','.join(SITES[k]['original'].hex() for k in (2,3,4,5))
EVENTS,CAPACITY,EVENT_SIZE=0x10000,4096,64
SIZE=EVENTS+CAPACITY*EVENT_SIZE


class Code:
    def __init__(self,offset): self.offset,self.data,self.labels,self.fixups=offset,bytearray(),{},[]
    def emit(self,value): self.data.extend(bytes.fromhex(value))
    def u32(self,value): self.data.extend(struct.pack('<I',value&0xFFFFFFFF))
    def label(self,name): self.labels[name]=self.offset+len(self.data)
    def branch(self,opcode,target):
        self.emit(opcode);self.fixups.append((len(self.data),target));self.u32(0)
    def finish(self,base):
        for position,target in self.fixups:
            destination=base+self.labels[target] if isinstance(target,str) else target
            struct.pack_into('<I',self.data,position,(destination-base-self.offset-position-4)&0xFFFFFFFF)
        return self.data


def logger(offset,kind,allocation,module,expected_targets):
    site=SITES[kind];pre=kind in (1,3,4);c=Code(offset)
    prefix=bytes.fromhex(site.get('prefix',''));c.data.extend(prefix)
    if pre:
        c.emit('68');c.u32(module+site['return_rva']);c.emit('6a00')
    c.emit('9c6089e6e8000000005d81ed');c.u32(offset+len(prefix)+(7 if pre else 0)+9)
    if pre:
        c.emit('8b461c8b80');c.u32(site['slot']);c.emit('894624')
    c.emit('837d0c01');c.branch('0f85','restore')
    if pre:
        c.emit('3d');c.u32(expected_targets[kind]);c.branch('0f84','target_ok')
        c.emit('f0ff4524');c.branch('e9','restore') # header+36 mismatched target
        c.label('target_ok')
    c.emit('b801000000f00fc145103d');c.u32(CAPACITY);c.branch('0f83','full')
    c.emit('89c7c1e0068d9c05');c.u32(EVENTS)
    c.emit('c74304');c.u32(kind)
    c.emit('64a1240000008943108b4608894314') # TID and native frame EBP
    c.emit('8b46');c.data.append(24 if pre else 28);c.emit('894318') # this / EAX
    for destination in range(32,56,4):
        c.emit('c743');c.data.append(destination);c.u32(0)
    c.emit('c74338');c.u32(site['rva']);c.emit('c7433c00000000')
    c.emit('8b560c83c2');c.data.append(12 if pre else 4) # native ESP
    for arg in (8,12):
        c.emit('8b46088b40');c.data.append(arg)  # pointer in live native EBP frame
        c.emit('89c129d181f9f4ff0000');c.branch('0f87','timestamp')
        c.emit('648b0d0400000083e90c39c8');c.branch('0f87','timestamp')
    for arg,base in ((8,32),(12,44)):
        c.emit('8b46088b40');c.data.append(arg)
        for word in range(3):
            c.emit('8b48');c.data.append(word*4);c.emit('894b');c.data.append(base+word*4)
    c.emit('c7433c01000000')                   # vector snapshot valid
    c.label('timestamp')
    c.emit('0f01f90faee889430889530c894b1c')    # RDTSCP; LFENCE; TSC + AUX
    c.emit('8d47018903');c.branch('e9','restore')
    c.label('full');c.emit('c7450c00000000')
    c.label('restore');c.emit('619d')
    if pre: c.emit('c3')                      # target + native return PC already stacked
    elif kind==2: c.emit('5dc21400')           # original pop EBP;ret14; no padding
    else:
        c.data.extend(site['original']);c.branch('e9',module+site['rva']+len(site['original']))
    result=c.finish(allocation)
    if len(result)>0x200: raise ValueError(f'stub {kind} exceeds code window: {len(result)}')
    return result


def build(allocation,module,*,expected_targets=None):
    if not 0x10000<=allocation<=0xFFFFFFFF-SIZE or not 0x10000<=module<=0xFFFFFFFF-0x420D3D:
        raise ValueError('invalid x86 address')
    targets=expected_targets or {kind:module+site['target_rva'] for kind,site in SITES.items() if 'target_rva' in site}
    out=bytearray(SIZE);out[:8]=b'BF2HSP01'
    struct.pack_into('<5I',out,8,1,0,0,CAPACITY,EVENT_SIZE);struct.pack_into('<I',out,32,7)
    for kind in SITES:
        offset=0x100+(kind-1)*0x200
        data=logger(offset,kind,allocation,module,targets);out[offset:offset+len(data)]=data
    return bytes(out)
