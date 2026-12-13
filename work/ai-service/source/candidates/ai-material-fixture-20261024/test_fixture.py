"""Exercise material phase controls in our own x86 fixture, no AI installation.

The formal header/READY marker in this selfcheck is an artificial stimulus.
It cannot prove external computation/adoption; the joint tests provide that.
"""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import struct
import subprocess
import time
import qualification

HERE=Path(__file__).resolve().parent
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);k.OpenProcess.restype=W.HANDLE
k.ReadProcessMemory.argtypes=(W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t));k.ReadProcessMemory.restype=W.BOOL
k.WriteProcessMemory.argtypes=k.ReadProcessMemory.argtypes;k.WriteProcessMemory.restype=W.BOOL
k.VirtualAllocEx.argtypes=(W.HANDLE,C.c_void_p,C.c_size_t,W.DWORD,W.DWORD);k.VirtualAllocEx.restype=C.c_void_p
k.VirtualFreeEx.argtypes=(W.HANDLE,C.c_void_p,C.c_size_t,W.DWORD);k.VirtualFreeEx.restype=W.BOOL
k.GetProcessTimes.argtypes=(W.HANDLE,C.POINTER(W.FILETIME),C.POINTER(W.FILETIME),C.POINTER(W.FILETIME),C.POINTER(W.FILETIME));k.GetProcessTimes.restype=W.BOOL
k.CloseHandle.argtypes=(W.HANDLE,)


def run_case(out,mode):
    out.mkdir(parents=True)
    child=subprocess.Popen([str(HERE/'fixture_joint.exe'),str(out/'host.json'),'2.4',mode],
        stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
    handle=None;base=None
    try:
        line=child.stdout.readline();assert line,line
        meta=json.loads(line);assert meta['local']['pid']==meta['cluster']['pid']==child.pid
        (out/'HOST.json').write_text(json.dumps(meta,indent=2),encoding='utf-8')
        handle=k.OpenProcess(0x101038,False,child.pid)
        if not handle:raise C.WinError(C.get_last_error())
        ft=[W.FILETIME() for _ in range(4)]
        if not k.GetProcessTimes(handle,*[C.byref(t) for t in ft]):raise C.WinError(C.get_last_error())
        assert (ft[0].dwHighDateTime<<32)|ft[0].dwLowDateTime==meta['local']['creation_ticks']
        def read(address,size):
            data=C.create_string_buffer(size);done=C.c_size_t()
            if not k.ReadProcessMemory(handle,address,data,size,C.byref(done)) or done.value!=size:raise C.WinError(C.get_last_error())
            return data.raw
        def write(address,data):
            blob=C.create_string_buffer(data);done=C.c_size_t()
            if not k.WriteProcessMemory(handle,address,blob,len(data),C.byref(done)) or done.value!=len(data):raise C.WinError(C.get_last_error())
        rows=meta['local']['rows'];control=meta['local']['module_base']+0x191000
        original=read(rows,60);prepared=1 if mode in ('endpoint_material_block','nonendpoint_material') else 0
        assert original[41]==prepared and original[21]==1
        # No dispatcher is installed. Only our fixture's phase detector sees
        # this controlled local header; all real callbacks remain native.
        base=k.VirtualAllocEx(handle,None,0x490000,0x3000,0x04)
        if not base or base>0xffffffff:raise RuntimeError('private artificial formal allocation')
        header=bytearray(0x60);header[:8]=b'BF2HSP01'
        for off,value in ((8,1),(12,1),(32,26),(0x44,2)):struct.pack_into('<I',header,off,value)
        write(base,bytes(header))
        marker=0x12345
        if mode=='endpoint_material_after_ready':
            write(base+0x410000,struct.pack('<8I',2,marker,meta['local']['resource2'],0,1,0,0,0))
        write(control+28,struct.pack('<I',base));write(control+20,struct.pack('<I',1))
        time.sleep(1.15)
        changed=read(rows,60)
        target=0 if mode in ('endpoint_material_block','endpoint_material_after_ready') else 1
        assert changed[41]==target,(mode,changed.hex())
        assert changed[21]==(2 if mode=='nonendpoint_material' else 1)
        assert all(a==b for i,(a,b) in enumerate(zip(original,changed)) if i not in (21,41))
        write(control+20,struct.pack('<I',0));write(control+28,struct.pack('<I',0))
        end=time.monotonic()+.6
        while read(rows,60)!=original and time.monotonic()<end:time.sleep(.005)
        assert read(rows,60)==original,'prepared row bytes not restored after inactive signal'
        if not k.VirtualFreeEx(handle,base,0,0x8000):raise C.WinError(C.get_last_error())
        base=None
        stdout,stderr=child.communicate(timeout=5);assert child.returncode==0,(mode,child.returncode,stdout,stderr)
        local=json.loads((out/'host.json.local.json').read_text(encoding='utf-8'))
        cluster=json.loads((out/'host.json.cluster.json').read_text(encoding='utf-8'))
        material=json.loads((out/'host.json.local.json.material.json').read_text(encoding='utf-8'))
        assert all(local[key]==0 for key in ('wrong_gp','wrong_fp','wrong_pc','wrong_args','wrong_state')),local
        assert cluster['wrong_gp']==cluster['wrong_fp']==0 and material['shape_preserved']
        assert local['fp_config_mask']==63 and material['formal_activations']==material['inactive_resets']==1
        assert material['prepared_goal_material']==prepared
        assert material['after_ready_flips']==int(mode=='endpoint_material_after_ready')
        if mode=='endpoint_material_after_ready':assert material['matching_ready_cookie']==marker
        assert local['adopted_cycles']==local['terminal_adopted']==0,'artificial signal unexpectedly adopted an external result'
        assert local['consumes']>0 and cluster['consumes']>0
        return dict(mode=mode,local=local,cluster=cluster,material=material,
            phase_input='synthetic header, no bridge dispatch installed',expected_external_adoptions=0)
    finally:
        if handle:
            if base:k.VirtualFreeEx(handle,base,0,0x8000)
            k.CloseHandle(handle)
        if child.poll() is None:child.kill();child.wait()


def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    cases=[run_case(out/mode,mode) for mode in ('endpoint_material','endpoint_material_block','endpoint_material_after_ready','nonendpoint_material')]
    result=dict(passed=True,identity=qualification.identity(),cases=cases,
        scope='ACTUAL_DUAL_LANE_X86_NATIVE_CALLBACKS_WITH_SYNTHETIC_FORMAL_PHASE_SIGNAL_NOT_EXTERNAL_ADOPTION_OR_GAME',
        limitations=['External worker/owner adoption, proof and host overlay require separate material joint gates',
            'Existing bounded first-request/container/output helpers remain explicit; no game scheduler or native allocator acceptance'])
    (out/'RESULT.json').write_text(json.dumps(result,indent=2),encoding='utf-8')
    print(json.dumps(dict(passed=True,cases=len(cases),receipt=str(out/'RESULT.json'))))


if __name__=='__main__':main()
