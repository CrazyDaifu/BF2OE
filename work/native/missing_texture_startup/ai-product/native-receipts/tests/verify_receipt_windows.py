#!/usr/bin/env python3
"""Offline-only verification of the newly consumed native receipt seams."""
from pathlib import Path
import gzip, hashlib, json, struct
root=Path(__file__).resolve().parents[4]
source=root/'ai-integration-branch/work/inputs/stock-bf2-150.gz'
b=gzip.decompress(source.read_bytes())
expected='2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257'
assert hashlib.sha256(b).hexdigest()==expected
pe=struct.unpack_from('<I',b,0x3c)[0]
count=struct.unpack_from('<H',b,pe+6)[0]
opts=struct.unpack_from('<H',b,pe+20)[0]
base=struct.unpack_from('<I',b,pe+24+28)[0]
sections=[]
for i in range(count):
    at=pe+24+opts+i*40
    vs,va,rawsize,raw=struct.unpack_from('<IIII',b,at+8)
    sections.append((va,rawsize,raw))
def read(va,n):
    rva=va-base
    for start,size,raw in sections:
        if start<=rva and rva+n<=start+size:return b[raw+rva-start:raw+rva-start+n]
    raise AssertionError(hex(va))
windows={
    'real_cleanup_entry':(0x80f4d0,'56 8B F1 8B 46 08'),
    'init_resolution':(0x54cee1,'FF 15 4C F1 87 00'),
    'init_call_cdecl_al':(0x54cef2,'FF D0 83 C4 04 84 C0'),
    'init_failure_native_free':(0x54cefc,'FF 15 7C F1 87 00'),
    'deinit_resolution':(0x54cdbc,'FF 15 4C F1 87 00'),
    'deinit_call_zero_arguments':(0x54cdc9,'FF D0'),
    'native_free':(0x54cdcc,'FF 15 7C F1 87 00'),
    'owner_destruction_precedes_deinit':(0x80f4e3,'FF 52 08'),
}
result={'offline_input_sha256':expected,'windows':{}}
for name,(va,text) in windows.items():
    wanted=bytes.fromhex(text)
    assert read(va,len(wanted))==wanted,(name,read(va,len(wanted)).hex())
    result['windows'][name]={'va':hex(va),'bytes':text,'matched':True}
print(json.dumps(result,indent=2))
