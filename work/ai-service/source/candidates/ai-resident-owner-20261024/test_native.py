"""Private native owner lifetime checks; no BF2 discovery or game attachment."""
import ctypes as C
from ctypes import wintypes as W
import hashlib
import json
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import time
import qualification

HERE=Path(__file__).resolve().parent
FIXTURE=HERE.parent/'ai-joint-snapshot-20261024/fixture_joint.exe'
LOCAL=runpy.run_path(str(HERE.parent/'ai-owner-readset-20261024/payload.py'))
CLUSTER=runpy.run_path(str(HERE.parent/'ai-cluster-goal-terminal-20261024/payload.py'))
k=C.WinDLL('kernel32',use_last_error=True)
k.OpenProcess.argtypes=(W.DWORD,W.BOOL,W.DWORD);k.OpenProcess.restype=W.HANDLE
k.GetProcessTimes.argtypes=(W.HANDLE,)+(C.POINTER(W.FILETIME),)*4;k.GetProcessTimes.restype=W.BOOL
k.CloseHandle.argtypes=(W.HANDLE,)
k.ReadProcessMemory.argtypes=(W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t));k.ReadProcessMemory.restype=W.BOOL
k.QueryPerformanceCounter.argtypes=(C.POINTER(C.c_longlong),);k.QueryPerformanceFrequency.argtypes=(C.POINTER(C.c_longlong),)
FLAGS=subprocess.CREATE_NO_WINDOW

def ticks(pid):
    h=k.OpenProcess(0x1000,False,pid)
    if not h:raise C.WinError(C.get_last_error())
    try:
        times=[W.FILETIME() for _ in range(4)]
        if not k.GetProcessTimes(h,*(C.byref(t) for t in times)):raise C.WinError(C.get_last_error())
        return times[0].dwLowDateTime+(times[0].dwHighDateTime<<32)
    finally:k.CloseHandle(h)

def memory(pid,address,size):
    h=k.OpenProcess(0x10,False,pid)
    if not h:raise C.WinError(C.get_last_error())
    try:
        b=C.create_string_buffer(size);got=C.c_size_t()
        if not k.ReadProcessMemory(h,address,b,size,C.byref(got)) or got.value!=size:raise C.WinError(C.get_last_error())
        return b.raw
    finally:k.CloseHandle(h)

def qpc_target():
    now=C.c_longlong();freq=C.c_longlong();assert k.QueryPerformanceCounter(C.byref(now)) and k.QueryPerformanceFrequency(C.byref(freq))
    return now.value+freq.value//20

def wait(path,process,seconds=8):
    until=time.monotonic()+seconds
    while not path.exists():
        if process.poll() is not None:raise RuntimeError('owner exited before '+str(path)+': '+process.stderr.read())
        if time.monotonic()>until:raise TimeoutError(str(path))
        time.sleep(.01)

def one(out,case,lane='local'):
    out.mkdir(parents=True);host=supervisor=publisher=owner=None;allocation=None
    exe=HERE/lane/'observer_timed.exe';p=LOCAL if lane=='local' else CLUSTER
    try:
        host=subprocess.Popen([str(FIXTURE),str(out/'host.json'),'25','normal'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=FLAGS)
        metadata=json.loads(host.stdout.readline());m=metadata[lane];pid=m['pid'];birth=m['creation_ticks'];module=m['module_base']
        def invoke(*args,check=True):
            result=subprocess.run([str(exe),*map(str,args)],capture_output=True,text=True,timeout=15,creationflags=FLAGS)
            if check and result.returncode:raise RuntimeError(str(args)+': '+result.stderr+' '+result.stdout)
            return result
        result=invoke('--allocate',pid,birth,p['SIZE'],module);allocation=json.loads(result.stdout);base=allocation['allocation_base']
        image=bytearray(p['build'](base,module));struct.pack_into('<I',image,0x58,1);binary=out/'payload.bin';binary.write_bytes(image)
        command=[str(exe),'--capture' if case=='timed' else '--capture-resident',*map(str,(pid,birth,module,base,p['ENTRY_RVA'],p['EXIT_RVA_ARGUMENT'],p['ENTRY_ORIGINAL'].hex(),p['EXIT_HEX_ARGUMENT'],binary,out))]
        if case=='timed':command+=['0.4']
        else:
            supervisor=subprocess.Popen([sys.executable,'-c','import time;time.sleep(60)'],creationflags=FLAGS)
            publisher=subprocess.Popen([sys.executable,'-c','import time;time.sleep(60)'],creationflags=FLAGS)
            st,pt=ticks(supervisor.pid),ticks(publisher.pid)
            command+=list(map(str,(supervisor.pid,st+(case=='bad_supervisor_creation'),publisher.pid,pt+(case=='bad_publisher_creation'))))
        before=memory(pid,base,256)
        owner=subprocess.Popen(command,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=FLAGS)
        if case.startswith('bad_'):
            stdout,stderr=owner.communicate(timeout=5)
            assert owner.returncode==1 and 'creation identity mismatch' in stderr
            assert not (out/'JOINT_ARMED.json').exists() and not (out/'CAPTURE.json').exists()
            assert memory(pid,base,256)==before
            freed=json.loads(invoke('--free',pid,birth,base).stdout);assert freed['freed']
            return dict(case=case,lane=lane,passed=True,exit=owner.returncode,error=stderr.strip(),no_capture_write=True,uninstalled_reservation_freed=True)
        wait(out/'JOINT_ARMED.json',owner);invoke('--start',pid,birth,base,qpc_target());wait(out/'JOINT_START.json',owner)
        time.sleep(.25);assert owner.poll() is None
        if case=='supervisor_death':supervisor.terminate();supervisor.wait(5)
        elif case=='publisher_death':publisher.terminate();publisher.wait(5)
        elif case=='target_exit':host.terminate();host.wait(5)
        elif case!='timed':invoke('--request-stop',pid,birth,base)
        if case!='target_exit':
            wait(out/'STOP_REQUESTED.json',owner)
            # Only these cases model a cooperating publisher's final DONE.
            if case in ('explicit_stop','supervisor_death','timed'):invoke('--publisher-done',pid,birth,base)
        stdout,stderr=owner.communicate(timeout=15);cap=json.loads((out/'CAPTURE.json').read_text())
        (out/'stdout.txt').write_text(stdout);(out/'stderr.txt').write_text(stderr)
        wanted={'explicit_stop':'explicit_stop','alive_without_done':'explicit_stop','supervisor_death':'supervisor_exited','publisher_death':'publisher_exited','timed':'duration_elapsed','target_exit':'target_exited'}[case]
        assert cap['stop_reason']==wanted and cap['resident']==(case!='timed'),cap
        if case=='target_exit':
            assert owner.returncode==0 and cap['cleanup_status']=='process_exited' and not cap['freed'],cap
        elif case in ('publisher_death','alive_without_done'):
            assert owner.returncode==2 and not cap['restored'] and not cap['freed'] and 'publisher acknowledgement missing' in cap['cleanup_error'],cap
            header=memory(pid,base,256);assert struct.unpack_from('<I',header,0x48)[0]==1
            # Explicit independent recovery is tested only after the original
            # owner has returned. This is not automatic DONE on process death.
            descriptor=(out/'recovery.json').read_bytes();original_capture=(out/'CAPTURE.json').read_bytes()
            assert not (out/'RECOVERY_RESULT.json').exists()
            invoke('--publisher-done',pid,birth,base)
            recovery=invoke('--recover',pid,birth,module,base,p['ENTRY_RVA'],p['EXIT_RVA_ARGUMENT'],p['ENTRY_ORIGINAL'].hex(),p['EXIT_HEX_ARGUMENT'],out)
            final=json.loads((out/'RECOVERY_RESULT.json').read_text());assert recovery.returncode==0 and final['restored'] and final['freed'],final
            assert (out/'recovery.json').read_bytes()==descriptor
            assert (out/'CAPTURE.json').read_bytes()==original_capture
            cap['explicit_test_recovery_passed']=True
        else:
            assert owner.returncode==(2 if case=='supervisor_death' else 0) and cap['restored'] and cap['freed'],cap
        return dict(case=case,lane=lane,passed=True,exit=owner.returncode,capture=cap)
    finally:
        for proc in (owner,supervisor,publisher,host):
            if proc is not None and proc.poll() is None:proc.terminate();proc.wait(5)

def main():
    out=HERE/'fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    cases=[]
    for case,lane in (('explicit_stop','local'),('supervisor_death','local'),('publisher_death','local'),
          ('alive_without_done','local'),('bad_supervisor_creation','local'),('bad_publisher_creation','local'),
          ('timed','local'),('timed','cluster'),('target_exit','local')):
        cases.append(one(out/(case+'-'+lane),case,lane));print(case,lane,'passed',flush=True)
    result=dict(passed=True,identity=qualification.identity(),cases=cases,case_count=len(cases),
        scope='ACTUAL_X86_NATIVE_OWNER_LIFETIME_PRIVATE_TARGET_NO_AI_ADOPTION_OR_GAME',
        limitations=['No heartbeat or alive-but-hung process detection','No automatic publisher PIN acknowledgement, including confirmed publisher death',
            'No seamless map reload or unbounded resource retention acceptance','Native STOP/guard/retire only; AI search/adoption integration has a separate joint gate'])
    (out/'RESULT.json').write_text(json.dumps(result,indent=2));print('Results:',out)
if __name__=='__main__':main()
