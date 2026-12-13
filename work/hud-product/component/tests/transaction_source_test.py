from pathlib import Path
p = Path(__file__).resolve().parents[1] / 'src'
target = (p/'transaction.cpp').read_text()
loader = (p/'loader_transaction.cpp').read_text()
core = (p/'transaction_core.hpp').read_text()
frozen = target[target.index('struct Backend'):target.index('static DWORD WINAPI Worker')]
for forbidden in ('CreateThread', 'Toolhelp', 'malloc', 'new ', 'LoadLibrary', 'VirtualAlloc', 'std::', 'memcpy', 'memset'):
    assert forbidden not in frozen, forbidden
assert frozen.count('__except(ExpectedMemoryAccessFault(GetExceptionCode()) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH)') == 2
assert '__except(EXCEPTION_EXECUTE_HANDLER)' not in frozen
assert '__except(EXCEPTION_EXECUTE_HANDLER)' in target[target.index('DWORD Prepare('):] # outside freeze
assert 'touched=i+1' in core
assert 's.completedEpoch,s.epoch' in target
assert target.index('SetEvent(s.done)') < target.index('WaitForSingleObject(s.ack')
assert 'GET_MODULE_HANDLE_EX_FLAG_PIN' in target
assert 'WaitForSingleObject(handle_,0)' in loader
assert 'Global\\\\HudDiagnosticTransaction' in loader
assert 'SuspendThread' in loader and 'GetThreadContext' in loader
assert 'current.completedEpoch!=epoch_' in loader
assert 'return ERROR_IO_PENDING' in loader
assert 'if(poisoned_)' in loader
assert 'AdvanceCleanup(cleanup_,b)' in loader
assert 'while(pending())Poll(INFINITE)' in loader
assert 'if(cleaning_)return Cleanup(timeout)' in loader
assert 'CloseHandle(t.handle)' not in loader[loader.index('FrozenSession::~FrozenSession()'):]
assert 'FreeLibrary' not in loader and 'TerminateThread' not in loader
print('transaction source invariants passed (not compiled Windows/process proof)')

header=(p/'transaction.hpp').read_text()
assert 'kVersion=3, kMaxPatches=8, kMaxRanges=16' in header
assert 'old[kMaxPatches]' in target and 'open[kMaxPatches]' in target
assert 'snapshot_.plan.count>kMaxPatches' in loader
assert 'snapshot_.version!=kVersion' in loader and 's.version=kVersion' in target
assert 'snapshot_.plan.rangeCount>kMaxRanges' in loader
assert 'p.count>kMaxPatches' in target and 'p.rangeCount>kMaxRanges' in target
print('v3 eight-patch transaction layout guards passed')
