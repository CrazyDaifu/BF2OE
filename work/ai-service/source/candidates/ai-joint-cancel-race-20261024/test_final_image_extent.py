"""Synthetic mapped PE checks for the stamped final-image extent policy."""
import struct
import unittest
from product_live_adapter import ProductAdapter

BASE=0x400000
STAMP_RVA=0x2100
QUERY_RVA=0x1100
TIMESTAMP=0x12345678
ENTRY=0x1100

def put16(data,at,value): struct.pack_into('<H',data,at,value)
def put32(data,at,value): struct.pack_into('<I',data,at,value)

def image(size):
    data=bytearray(size); data[:2]=b'MZ'; put32(data,60,0x80)
    nt=0x80; data[nt:nt+4]=b'PE\0\0'; put16(data,nt+4,0x14c); put16(data,nt+6,2)
    put32(data,nt+8,TIMESTAMP); put16(data,nt+20,224)
    opt=nt+24; put16(data,opt,0x10b); put32(data,opt+16,ENTRY); put32(data,opt+28,BASE)
    put32(data,opt+32,0x1000); put32(data,opt+56,size); put32(data,opt+60,0x400)
    table=opt+224
    data[table:table+8]=b'.text\0\0\0'; put32(data,table+8,0x1000); put32(data,table+12,0x1000)
    put32(data,table+16,0x1000); put32(data,table+20,0x400); put32(data,table+36,0x60000020)
    s=table+40; data[s:s+8]=b'.wfcfg\0\0'; put32(data,s+8,size-0x2000); put32(data,s+12,0x2000)
    put32(data,s+16,size-0x2000); put32(data,s+20,0x1400); put32(data,s+36,0xE0000060)
    data[QUERY_RVA]=0xC3
    data[0x2200:0x2208]=struct.pack('<II',0x32434642,134)
    put32(data,0x2200+660,2)
    data[STAMP_RVA:STAMP_RVA+16]=b'BF2OEAIHOOKMETA1'
    fields=(0x31484941,1,80,BASE,size,TIMESTAMP,ENTRY,0,2,0x400,224,STAMP_RVA)
    struct.pack_into('<12I',data,STAMP_RVA+16,*fields); data[STAMP_RVA+64:STAMP_RVA+96]=bytes(range(1,33))
    return data

class Memory:
    def __init__(self,data): self.data=data
    def read(self,handle,base,module_size,rva,size):
        if base!=BASE or module_size!=len(self.data) or rva<0 or rva+size>module_size:
            raise RuntimeError('synthetic read outside mapped module')
        return bytes(self.data[rva:rva+size])

def adapter(data,**changes):
    instance=ProductAdapter.__new__(ProductAdapter)
    instance.api=Memory(data); instance.handle=None
    meta=dict(imageBytes=0x3000,preferredBase=BASE,timestamp=TIMESTAMP,entryRva=ENTRY,
        sectionCount=2,headerBytes=0x400,optionalHeaderBytes=224,finalBuildRva=STAMP_RVA,
        moduleName='BF2.exe',windows=[dict(rva=QUERY_RVA,hex='c3',relocations=[])])
    meta.update(changes); instance.metadata={'product':meta,'config':dict(rva=0x2200,bytes=680)}
    return instance,{'base':BASE,'size':len(data),'path':'C:/game/BF2.exe'}

class FinalImageExtentTests(unittest.TestCase):
    def test_route_disabled_and_enabled_final_sizes_are_read_from_pe(self):
        for size in (0x3000,0x4000):
            with self.subTest(size=size):
                instance,module=adapter(image(size)); instance._check_image(module,instance.metadata['product'])

    def test_corrupt_section_extent_is_rejected(self):
        data=image(0x4000); table=0x80+24+224; put32(data,table+40+8,0x3000)
        instance,module=adapter(data)
        with self.assertRaisesRegex(RuntimeError,'section extent'):
            instance._check_image(module,instance.metadata['product'])

    def test_wrong_supported_build_identity_is_rejected(self):
        instance,module=adapter(image(0x4000),timestamp=TIMESTAMP+1)
        with self.assertRaisesRegex(RuntimeError,'version/layout'):
            instance._check_image(module,instance.metadata['product'])

    def test_mapped_size_must_match_pe_size_of_image_and_seal(self):
        data=image(0x4000); put32(data,0x80+24+56,0x3000)
        instance,module=adapter(data)
        with self.assertRaisesRegex(RuntimeError,'Toolhelp module extent'):
            instance._check_image(module,instance.metadata['product'])

    def test_wrong_process_image_name_is_rejected(self):
        class Api:
            def image_path(self,handle): return 'C:/game/BF2-copy.exe'
            def canonical_path(self,path): return path
            def modules(self,pid): return [
                dict(base=BASE,size=0x3000,path='C:/game/BF2-copy.exe'),
                dict(base=0x10000000,size=0x3000,path='C:/game/BF2OE/bin/ai-async/AIDLL.dll')]
        instance=ProductAdapter.__new__(ProductAdapter); instance.api=Api();instance.handle=1;instance.pid=1
        instance.metadata={'product':dict(imageBytes=0x3000,preferredBase=BASE,moduleName='BF2.exe'),
            'bridge':dict(imageBytes=0x3000,relativePath='BF2OE/bin/ai-async/AIDLL.dll')}
        with self.assertRaisesRegex(RuntimeError,'expected fixed-base process image'):
            instance._modules()

if __name__=='__main__': unittest.main()
