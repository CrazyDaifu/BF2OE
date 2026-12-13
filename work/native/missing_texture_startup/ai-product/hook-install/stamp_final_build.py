#!/usr/bin/env python3
"""Qualify stock OFFLINE, verify FINAL PE seams, stamp final build metadata.

Never loads a PE. Input source is not overwritten: --output must differ from it.
The returned SHA is the stamped FINAL product, never compared to the stock SHA.
Run after the producer has copied the exported BF2OEAiHookFinalBuild data block
and all native code into the main image, but before packaging/signing.
"""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct

STOCK_SHA = '2f08d8fced27d8512fc0d0681c33a0eb066947af08d156b191744cc89f4ac257'
MARKER = b'BF2OEAIHOOKMETA1'
RECORD_BYTES = 96
WINDOWS = {
    'menu': (0x00BDDB, 'ff522884c0'),
    'rotation': (0x0DC66E, 'c781e8020000003c1c46'),
    'load': (0x0CEA60, '558bec81ecac010000'),
    'safe_tick': (0x00CFF9, 'e812350300'),
    'cleanup': (0x40F4D0, '568bf18b4608'),
    'menu_return': (0x00C133, '8d4dece8d5c3ffff5e5b8be55dc21400'),
    'rotation_return': (0x0DC6B0, '5dc20400'),
    'load_success': (0x0CF048, 'c7870001000002000000'),
    'post_pump_callee': (0x040510, 'a081439a00c3'),
    'getproc_init': (0x14CEE1, 'ff154cf18700'),
    'init_return': (0x14CEF2, 'ffd083c40484c0'),
    'free_cleanup': (0x14CDCC, 'ff157cf18700'),
    'free_init_failure': (0x14CEFC, 'ff157cf18700'),
    'deinit_call': (0x14CDC9, 'ffd0'),
}

class PE:
    def __init__(self, blob):
        self.blob = blob
        if blob[:2] != b'MZ':
            raise ValueError('not MZ')
        self.pe = struct.unpack_from('<I', blob, 0x3c)[0]
        if blob[self.pe:self.pe+4] != b'PE\0\0':
            raise ValueError('not PE')
        machine, self.count, self.timestamp = struct.unpack_from('<HHI', blob, self.pe+4)
        self.optional_bytes = struct.unpack_from('<H', blob, self.pe+20)[0]
        self.opt = self.pe+24
        if machine != 0x14c or self.optional_bytes != 224 or struct.unpack_from('<H', blob, self.opt)[0] != 0x10b:
            raise ValueError('expected MSVC x86 PE32')
        self.entry, self.base = struct.unpack_from('<I', blob, self.opt+16)[0], struct.unpack_from('<I', blob, self.opt+28)[0]
        self.size, self.headers, self.checksum = struct.unpack_from('<III', blob, self.opt+56)
        if self.base != 0x400000 or not 1 <= self.count <= 96:
            raise ValueError('unsupported image layout')
        self.sections = []
        for i in range(self.count):
            at = self.opt+self.optional_bytes+40*i
            virtual, rva, raw_bytes, raw = struct.unpack_from('<IIII', blob, at+8)
            if raw+raw_bytes > len(blob):
                raise ValueError('truncated section')
            self.sections.append((rva, virtual, raw_bytes, raw))
    def raw(self, rva, n):
        for start, _, size, raw in self.sections:
            if start <= rva and rva+n <= start+size:
                return raw+rva-start
        raise ValueError(f'unbacked RVA {rva:#x}+{n}')
    def rva(self, raw, n):
        for start, _, size, at in self.sections:
            if at <= raw and raw+n <= at+size:
                return start+raw-at
        raise ValueError('metadata record is not backed by an image section')
    def verify_windows(self):
        for name, (rva, value) in WINDOWS.items():
            wanted = bytes.fromhex(value)
            at = self.raw(rva, len(wanted))
            if self.blob[at:at+len(wanted)] != wanted:
                raise ValueError(f'{name}: changed/unsupported critical window')

def pe_checksum(blob, checksum_at):
    total=0
    for at in range(0,len(blob),2):
        if checksum_at <= at < checksum_at+4: continue
        value=blob[at] | ((blob[at+1] if at+1<len(blob) else 0)<<8)
        total+=value
        total=(total&0xffff)+(total>>16)
    total=(total&0xffff)+(total>>16)
    return (total+len(blob))&0xffffffff

def stamp(stock_path, final_path, output):
    if final_path.resolve() == output.resolve():
        raise ValueError('refusing to overwrite final input; supply a distinct --output')
    stock = stock_path.read_bytes()
    if stock.startswith(b'\x1f\x8b'):
        stock = gzip.decompress(stock)
    if hashlib.sha256(stock).hexdigest() != STOCK_SHA:
        raise ValueError('offline stock input SHA256 mismatch')
    PE(stock).verify_windows()
    source = final_path.read_bytes()
    final = PE(source)
    final.verify_windows()
    signature=MARKER+struct.pack('<III',0x31484941,1,80)
    starts = [i for i in range(len(source)) if source.startswith(signature, i)]
    if len(starts) != 1:
        raise ValueError(f'expected one copied BF2OEAiHookFinalBuild record, found {len(starts)}')
    raw = starts[0]
    record_rva = final.rva(raw, RECORD_BYTES)
    if source[raw+16:raw+28] != struct.pack('<III', 0x31484941, 1, 80):
        raise ValueError('unexpected metadata ABI; producer omitted or corrupted exported record')
    sealed = bytearray(source)
    # Build-tag preimage excludes the mutable PE CheckSum and metadata block.
    # Host Apply may later recalculate CheckSum after changing saved options;
    # runtime identity therefore compares checksumPolicy=0, never this checksum.
    struct.pack_into('<I', sealed, final.opt+64, 0)
    sealed[raw+16:raw+RECORD_BYTES] = bytes(80)
    tag = hashlib.sha256(sealed).digest()
    fields = (0x31484941,1,80,final.base,final.size,final.timestamp,final.entry,
              0,final.count,final.headers,final.optional_bytes,record_rva)
    sealed[raw+16:raw+RECORD_BYTES] = struct.pack('<12I32s', *fields, tag)
    struct.pack_into('<I',sealed,final.opt+64,pe_checksum(sealed,final.opt+64))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(sealed)
    verify = PE(output.read_bytes())
    verify.verify_windows()
    actual = output.read_bytes()[raw+16:raw+RECORD_BYTES]
    if actual != struct.pack('<12I32s', *fields, tag):
        raise AssertionError('readback mismatch')
    return {'stock_input_sha256':STOCK_SHA,'final_input_sha256':hashlib.sha256(source).hexdigest(),
            'final_stamped_sha256':hashlib.sha256(sealed).hexdigest(),
            'final_build_tag':tag.hex(),'record_rva':hex(record_rva),
            'image_base':hex(final.base),'image_bytes':final.size,'entry_rva':hex(final.entry),
            'critical_windows':len(WINDOWS),'output':str(output),'executed_pe':False}

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--stock',required=True,type=Path)
    parser.add_argument('--final',required=True,type=Path)
    parser.add_argument('--output',required=True,type=Path)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args()
    report=stamp(args.stock,args.final,args.output)
    text=json.dumps(report,indent=2)+'\n'
    if args.report: args.report.write_text(text)
    print(text,end='')
if __name__=='__main__':main()
