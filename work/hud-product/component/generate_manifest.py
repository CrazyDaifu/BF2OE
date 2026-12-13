"""Generate the small runtime manifest of actual corrective hook byte windows.
These local interface windows are byte contracts for touched code sites, not full
PE identity hashes, timestamps, or fixed image-size profiles.
"""
from pathlib import Path
OUT=Path(__file__).parent/'src'/'manifest.hpp'
WINDOWS = [ [
  (0x42d386, '8b16538bce', ()),
  (0x42d404, '837e04007416', ()),
  (0x4358f0, '558bec538b5d14568bf1837e0800578b7d1874168b55108b4e088b015753528b550c528b550852ff50548b45108b4d0c8b550857535051528bcee83163ffff5f5e5b5dc21400', ()),
 ],
 [
  (0x57f9, '8b55108b460c', ()),
  (0x8c1af, '8be55dc21800', ()),
  (0x8cf9b, '017a6083ee01', ()),
  (0x8d0f5, '3bc774258b5360', ()),
 ]
]
def render():
 out=['#pragma once','#include <stdint.h>','namespace hud_manifest {',
      'struct Window { uint32_t rva,size; const unsigned char* bytes; const uint32_t* relocs; uint32_t reloc_count; };',
      'struct Image { const Window* windows; uint32_t count; };']
 for idx,windows in enumerate(WINDOWS):
  entries=[]
  for j,(rva,hex_bytes,relocs) in enumerate(windows):
   data=bytes.fromhex(hex_bytes)
   if not data:raise ValueError('empty hook window')
   if any(offset<0 or offset+4>len(data) for offset in relocs):raise ValueError('bad local relocation')
   name=f'i{idx}w{j}'
   out.append(f'static const unsigned char {name}b[]={{'+','.join(hex(v) for v in data)+'};')
   out.append(f'static const uint32_t {name}r[]={{'+(','.join(hex(v) for v in relocs) or '0')+'};')
   entries.append('{'+f'0x{rva:x},{len(data)},{name}b,{name}r,{len(relocs)}'+'}')
  out.append(f'static const Window i{idx}windows[]={{'+','.join(entries)+'};')
  out.append(f'static const Image image{idx}={{i{idx}windows,{len(entries)}}};')
 out+=['}']
 return '\n'.join(out)+'\n'
if __name__=='__main__':
 OUT.write_text(render(),encoding='utf-8')
 print('Generated',OUT,OUT.stat().st_size)
