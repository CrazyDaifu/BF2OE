"""Preparation-only adapter for the small preparation variant21 observer.

No events is a normal preparation outcome, not corrupt native path data.
The caller decides whether enough request geometry was discovered to proceed.
"""
import importlib.util
from pathlib import Path
import struct
import sys

LEGACY=Path(__file__).resolve().parent
sys.path.insert(0,str(LEGACY))
spec=importlib.util.spec_from_file_location('preparation_native_observer',LEGACY/'observe.py')
observer=importlib.util.module_from_spec(spec);spec.loader.exec_module(observer)
original_decode=observer.decode_paths


def decode_paths(folder,events):
    if events:return original_decode(folder,events)
    header=(folder/'header.bin').read_bytes()
    if (len(header)!=256 or header[:8]!=b'BF2HSP01'
        or struct.unpack_from('<I',header,32)[0]!=observer.payload.VARIANT
        or struct.unpack_from('<I',header,16)[0]!=0
        or struct.unpack_from('<I',header,44)[0]!=0
        or (folder/'events.bin').read_bytes()
        or (folder/'paths.bin').stat().st_size!=observer.payload.PATH_CAPACITY*observer.payload.PATH_STRIDE):
        raise ValueError('inconsistent empty preparation buffers')
    observer.save(folder/'NATIVE_PATHS.json',[])
    return dict(total_observed=0,retained=0,overwritten=0,unassociated=0,complete=0,empty=0,truncated=0,cycles=0)


observer.decode_paths=decode_paths


if __name__=='__main__':
    result=observer.main()
    # Legacy return3 occurs only after clean restore/readback and successful
    # analysis with no complete advance. Preparation only needs request inputs.
    sys.exit(0 if result==3 else result or 0)
