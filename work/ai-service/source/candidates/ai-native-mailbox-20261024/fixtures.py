"""Controlled saved-packet readers for offline equality; never live sampling."""
import importlib.util
from pathlib import Path
import struct

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]

def load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module);return module

def components():
    old=load('mailbox_reference',HERE.parent/'ai-path-expanded-20261023/mailbox.py')
    old_plan=load('plan_reference',HERE.parent/'ai-path-expanded-20261023/plan.py')
    new=load('native_mailbox',HERE/'mailbox.py')
    native_plan=load('qualified_native_plan',HERE.parent/'ai-native-plan-20261024/plan.py')
    old._PLAN_HELPER=old_plan;new._PLAN_HELPER=native_plan
    return old,old_plan,new

class SparseReader:
    def __init__(self):self.pages={};self.trace=[];self.record=True
    def write(self,address,data):
        offset=0
        while offset<len(data):
            at=address+offset;page=at>>12;n=min(4096-(at&4095),len(data)-offset)
            if page not in self.pages:self.pages[page]=bytearray(4096)
            self.pages[page][at&4095:(at&4095)+n]=data[offset:offset+n];offset+=n
    def read(self,address,size):
        if self.record:self.trace.append((address,size))
        out=[];offset=0
        while offset<size:
            at=address+offset;n=min(4096-(at&4095),size-offset)
            if at>>12 not in self.pages:raise RuntimeError('controlled saved-packet reader has no mapped page')
            out.append(self.pages[at>>12][at&4095:(at&4095)+n]);offset+=n
        return b''.join(out)

def saved_reader(packet,old,allocation):
    d=old.decode(packet);reader=SparseReader()
    for address,value in old.decode_checks(packet):reader.write(address,struct.pack('<I',value))
    generation=bytearray(old.GEN_COUNT*old.GEN_STRIDE)
    struct.pack_into('<8I',generation,0,*(d[k] for k in ('resource','tid','ready_sequence','owner','start_pointer','goal_pointer','manager')),0)
    reader.write(allocation+old.GENERATION,generation)
    count=d['cost_count'];pairs=[struct.unpack_from('<2I',packet,old.COSTS+i*8) for i in range(count)]
    reader.write(d['cost_object'],struct.pack('<4I',0,d['cost_begin'],d['cost_end'],d['cost_end']+64))
    reader.write(d['cost_begin'],struct.pack('<'+'I'*count,*(p for p,v in pairs)))
    for pointer,value in pairs:reader.write(pointer,struct.pack('<I',value))
    return reader

def records(path):
    with path.open('rb') as file:
        while True:
            header=file.read(16)
            if not header:return
            raw=file.read(0x10000)
            if len(header)!=16 or len(raw)!=0x10000:raise ValueError('saved packet journal truncated')
            yield (*struct.unpack('<IIQ',header),raw)
