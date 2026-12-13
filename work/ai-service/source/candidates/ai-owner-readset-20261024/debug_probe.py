"""Private-process diagnostic for the guarded reader, never attaches to BF2."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import time
HERE=Path(__file__).resolve().parent
run=sorted((HERE/'fixture-results').iterdir())[-1]
out=run/'debug';out.mkdir()
child=subprocess.Popen([str(HERE/'fixture_owner.exe'),str(run/'payload.bin'),str(run/'data.bin'),str(HERE.parents[2]/'releases/published/V022/AIDLL.dll')],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
meta=json.loads(child.stdout.readline());k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);k.OpenProcess.restype=W.HANDLE
k.GetProcessTimes.argtypes=(W.HANDLE,)+(C.POINTER(W.FILETIME),)*4;k.CloseHandle.argtypes=(W.HANDLE,)
h=k.OpenProcess(0x400,False,meta['pid']);times=[W.FILETIME() for _ in range(4)]
assert k.GetProcessTimes(h,*(C.byref(x) for x in times));k.CloseHandle(h)
birth=times[0].dwLowDateTime+(times[0].dwHighDateTime<<32)
collector=subprocess.Popen([str(HERE.parent/'ai-crash-diagnostic-20261023/crash_capture.exe'),'--pid',str(meta['pid']),'--ticks',str(birth),'--seconds','8','--out',str(out)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
print(collector.stdout.readline().strip(),flush=True)
def command(c):
    child.stdin.write(c+'\n');child.stdin.flush();return child.stdout.readline().strip()
try:
    print(command('READY 3'),flush=True)
    packet=bytearray((run/'noaccess.bin').read_bytes());struct.pack_into('<2I',packet,12,meta['tid'],3)
    p=out/'packet.bin';p.write_bytes(packet)
    print(command('PACKET '+str(p)),flush=True);print(command('PROTECT 536891392 1'),flush=True)
    print(command('ADOPT'),flush=True)
    if child.poll() is None:
        child.stdin.write('QUIT\n');child.stdin.flush()
    child.wait(10);collector.wait(10);print('target',child.returncode,'collector',collector.returncode,flush=True)
finally:
    if child.poll() is None:child.kill();child.wait()
    collector.wait(10)
