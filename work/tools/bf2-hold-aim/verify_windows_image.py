"""Ask the actual Windows image loader to validate PE layout without execution."""
import ctypes as c
from pathlib import Path

def verify_image(path):
    k = c.WinDLL('kernel32', use_last_error=True)
    k.CreateFileW.argtypes = [c.c_wchar_p,c.c_uint,c.c_uint,c.c_void_p,c.c_uint,c.c_uint,c.c_void_p]
    k.CreateFileW.restype = c.c_void_p
    k.CreateFileMappingW.argtypes = [c.c_void_p,c.c_void_p,c.c_uint,c.c_uint,c.c_uint,c.c_wchar_p]
    k.CreateFileMappingW.restype = c.c_void_p
    k.CloseHandle.argtypes = [c.c_void_p]
    handle = k.CreateFileW(str(Path(path).resolve()),0x80000000,7,None,3,0,None)
    if handle == c.c_void_p(-1).value: raise c.WinError(c.get_last_error())
    try:
        section = k.CreateFileMappingW(handle,None,0x1000002,0,0,None) # SEC_IMAGE | PAGE_READONLY
        if not section: raise c.WinError(c.get_last_error())
        k.CloseHandle(section)
    finally:
        k.CloseHandle(handle)

if __name__ == '__main__':
    import sys
    for path in sys.argv[1:]:
        verify_image(path)
        print('Windows SEC_IMAGE PASS:',path)
