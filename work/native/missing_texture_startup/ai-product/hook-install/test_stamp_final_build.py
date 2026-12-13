#!/usr/bin/env python3
import gzip
import hashlib
from pathlib import Path
import struct
import tempfile
from stamp_final_build import MARKER, PE, STOCK_SHA, pe_checksum, stamp

ROOT=Path(__file__).resolve().parents[3]
STOCK=ROOT/'ai-integration-branch/work/inputs/stock-bf2-150.gz'

def align(n,a):return (n+a-1)//a*a

def synthetic_final(stock):
    # Test fixture only: a distinct final-build PE with copied metadata export,
    # enlarged section table and changed entrypoint. Never executable-tested.
    pe=PE(stock);blob=bytearray(stock)
    last_rva,last_virtual,last_raw,last_at=pe.sections[-1]
    rva=align(last_rva+max(last_virtual,last_raw),4096)
    raw=align(len(blob),512)
    blob.extend(bytes(raw+512-len(blob)))
    header=pe.opt+pe.optional_bytes+pe.count*40
    struct.pack_into('<8sIIIIIIHHI',blob,header,b'.aifix\0\0',96,rva,512,raw,0,0,0,0,0x40000040)
    struct.pack_into('<H',blob,pe.pe+6,pe.count+1)
    struct.pack_into('<I',blob,pe.opt+16,pe.entry+1)
    struct.pack_into('<I',blob,pe.opt+56,rva+4096)
    struct.pack_into('<I',blob,pe.opt+64,0x12345678)
    blob[raw:raw+96]=MARKER+struct.pack('<III',0x31484941,1,80)+bytes(68)
    return blob,raw,rva

def main():
    original=gzip.decompress(STOCK.read_bytes())
    assert hashlib.sha256(original).hexdigest()==STOCK_SHA
    PE(original).verify_windows()
    blob,raw,rva=synthetic_final(original)
    assert hashlib.sha256(blob).hexdigest()!=STOCK_SHA
    tests=1
    with tempfile.TemporaryDirectory(prefix='bf2oe-stamp-test-') as directory:
        root=Path(directory);source=root/'synthetic-final.bin';output=root/'synthetic-sealed.bin'
        source.write_bytes(blob)
        report=stamp(STOCK,source,output)
        assert report['critical_windows']==14 and report['record_rva']==hex(rva)
        sealed=output.read_bytes();pe=PE(sealed)
        fields=struct.unpack_from('<12I32s',sealed,raw+16)
        assert fields[3:12]==(pe.base,pe.size,pe.timestamp,pe.entry,0,pe.count,pe.headers,224,rva)
        expected=bytearray(sealed);expected[raw+16:raw+96]=bytes(80)
        struct.pack_into('<I',expected,pe.opt+64,0)
        assert pe.checksum==pe_checksum(sealed,pe.opt+64)
        assert hashlib.sha256(expected).digest()==fields[12]
        assert source.read_bytes()==blob
        tests+=1
        for kind in ('window','duplicate','abi','bad_stock','same_output'):
            modified=bytearray(blob)
            if kind=='window':modified[PE(modified).raw(0x40f4d0,1)]^=1
            if kind=='duplicate':modified.extend(blob[raw:raw+96])
            if kind=='abi':modified[raw+16]^=1
            source.write_bytes(modified)
            bad_stock=root/'bad-stock.bin';bad_stock.write_bytes(b'not stock')
            try:
                stamp(bad_stock if kind=='bad_stock' else STOCK,source,
                      source if kind=='same_output' else output)
            except ValueError:pass
            else:raise AssertionError(f'{kind} accepted')
            tests+=1
    print(f'PASS {tests} offline final-build stamp cases; stock SHA input-only, 14 windows; no PE executed')
if __name__=='__main__':main()
