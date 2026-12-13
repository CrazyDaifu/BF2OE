"""One bounded native call over owned graph data; no game-memory access."""
import ctypes as C
from pathlib import Path
import struct

_LIB=None
CAPACITY=814728

def build(request,answer,snapshot,extra_words):
    global _LIB
    if _LIB is None:
        _LIB=C.CDLL(str(Path(__file__).with_name('cluster_checks.dll')))
        fn=_LIB.cluster_checks_v1
        fn.argtypes=(C.c_char_p,C.c_size_t,C.c_char_p,C.c_size_t,C.c_char_p,C.c_size_t,
                     C.c_char_p,C.c_size_t,C.c_void_p,C.c_size_t,C.c_void_p,C.c_void_p,C.c_size_t)
        fn.restype=C.c_int
    readset=answer.get('read_indices')
    if readset is None:raise ValueError('worker read set missing')
    if 'enabled' not in readset:raise ValueError('worker enabled read set missing')
    entry=snapshot['entry'];keys=('clusters','portals','weights');enabled=request['enabled_overlay']
    indices=[]
    for key in (*keys,'enabled'):
        values=readset[key]
        if any(type(index) is not int or not 0<=index<entry['counts']['clusters' if key=='enabled' else key] for index in values):
            raise ValueError('worker enabled read index outside owned overlay' if key=='enabled' else 'worker read index outside owned array')
        indices.append(struct.pack('<'+str(len(values))+'I',*values))
    terminal=request['goal'] if answer['status']=='disabled_goal' else 0xffffffff
    seed=(b'CLCHECK1'+struct.pack('<13I',*[entry['counts'][k] for k in keys],
          *[entry['pointers'][k] for k in keys],len(enabled),terminal,
          *[len(readset[k]) for k in (*keys,'enabled')],len(extra_words))+
          b''.join(indices)+bytes(enabled)+b''.join(struct.pack('<II',address,value) for address,value in extra_words))
    raw=[snapshot['raw'][key] for key in keys]
    output=C.create_string_buffer(CAPACITY);result=(C.c_uint32*2)();error=C.create_string_buffer(256)
    if not _LIB.cluster_checks_v1(seed,len(seed),raw[0],len(raw[0]),raw[1],len(raw[1]),raw[2],len(raw[2]),
                                 output,CAPACITY,result,error,len(error)):
        raise ValueError(error.value.decode('utf-8','replace'))
    return result[0],output.raw[:result[1]]
