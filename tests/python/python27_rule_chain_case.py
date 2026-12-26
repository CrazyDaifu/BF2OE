# ASCII source executed only by the private fork in the isolated test runner.
import sys
import os
import io
import types
import json
import ctypes

HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, 'source-root.txt'), 'rb') as stream:
    ROOT = stream.read().decode('utf-8')
sys.path.insert(0, HERE)
import bf2oe_rule_chain_probe as probe
import bf2oe_native as bridge
checks = []
def check(value, name):
    if not value:
        raise AssertionError(name)
    checks.append(name)
    print('PASS ' + name)

# Validate visible error propagation from the production bridge, not just import.
for mode, message in [('version', 'unsupported'), ('null_version', 'interpreter version'),
                      ('decref', 'Py_DecRef'), ('export', 'required CPython export')]:
    try:
        probe.reject(mode)
    except RuntimeError as error:
        check(message in str(error), 'production-bridge-rejection-' + mode)
    else:
        raise AssertionError('bridge rejection did not expose RuntimeError: ' + mode)
check(bridge.snapshot()['progression_api'] == 2, 'real-fork-registered-production-API2-bridge')

# Install the unchanged actual source-encoding import hook against only authored
# directories. No G:\BF2 game/admin/mod source directory is in this process path.
route = os.path.join(ROOT, 'work', 'bf2-native', 'Host', 'Application', 'PythonRuntimeRouting.cs')
text = io.open(route, 'r', encoding='utf-8-sig').read()
start = text.index('return @"', text.index('static string BuildLegacySourceCompatibilityPrelude()')) + len('return @"')
end = text.index('";', start)
prelude = text[start:end].replace('""', '"')
_bf2oe_root = os.path.join(HERE, 'game', 'BF2OE.CPython27')
eval(compile(prelude, 'authored-route-source-prelude', 'exec'), globals(), globals())
sys.path.insert(0, os.path.join(HERE, 'game', 'python'))

host = types.ModuleType('host')
host.handlers, host.status, host.messages = {}, [], []
def register(event, callback, *args):
    host.handlers.setdefault(event, []).append(callback)
host.registerHandler = register
host.registerGameStatusHandler = host.status.append
host.log = host.messages.append
sys.modules['host'] = host
bf2 = types.ModuleType('bf2')
class States:
    Playing, Paused, EndGame = 1, 4, 2
bf2.GameStatus = States
sys.modules['bf2'] = bf2
observer = types.ModuleType('authored_rule_observer')
observer.events, observer.levels = [], []
sys.modules['authored_rule_observer'] = observer
class Named:
    def __init__(self, name): self.templateName = name
    def isValid(self): return True
class Player:
    def __init__(self, index, team): self.index, self.team = index, team
    def isValid(self): return True
    def isAIPlayer(self): return False
    def isRemote(self): return False
    def getTeam(self): return self.team
    def getKit(self): return Named('US_Assault')
actor, victim, weapon = Player(1, 1), Player(2, 2), Named('pistol')
with open(os.path.join(ROOT, 'work', 'custom-kit', 'bf2oe_progression_loader.py'), 'rb') as stream:
    loader = compile(stream.read(), 'authored-owned-loader', 'exec')

def install(case):
    namespace = {'_bf2oe_path': os.path.join(HERE, case + '.zip')}
    eval(loader, namespace, namespace)
    return sys.modules['bf2oe_progression_runtime']._runner
def kill():
    for callback in host.status: callback(States.Playing)
    for callback in host.handlers['PlayerSpawn']: callback(victim, None)
    for callback in host.handlers['PlayerKilled']: callback(victim, actor, weapon, None, None)

manager = install('accept')
check(manager.enabled and not manager.runners[0].failed, 'owned-loader-installs-selected-rule-under-real-2.7')
check(probe.gate(5) is False, 'actual-native-gate-closed-before-callback')
kill()
state = probe.state()
check(len(observer.events) == 1 and observer.events[0]['slot'] == 2, 'registered-host-event-invokes-authored-accept-callback')
check(observer.levels == [5], 'UTF8-rule-and-hook-imported-helper-drive-level-callback')
check(state['level'] == 5 and state['kills'] == 1 and state['sequence'] == 1, 'actual-production-bridge-publishes-callback-result-to-native-state')
check(probe.gate(5) is True, 'actual-native-admission-gate-opens-at-the-rule-result')
check(manager.runners[0].progress[(1, 2)] == (1, 2), 'Python-and-native-progress-agree')
check(sum(len(v) for v in host.handlers.values()) == 9 and len(host.status) == 1, 'loader-lifecycle-plus-manager-handler-count-is-correct')

manager = install('reject')
kill()
check(probe.state()['kills'] == 0 and probe.gate(5) is False and not manager.runners[0].failed, 'false-accept-callback-does-not-publish-or-open-gate')
manager = install('raise')
kill()
check(manager.runners[0].failed and probe.state()['rule_errors'] & 1 and not probe.gate(5), 'callback-exception-propagates-to-native-error-and-keeps-gate-closed')
check(any('authored callback fault' in x for x in host.messages), 'callback-exception-detail-is-not-swallowed')
manager = install('syntax')
check(manager.runners[0].failed and not probe.gate(5), 'invalid-rule-compile-fails-closed')
check(any('SyntaxError' in x for x in host.messages), 'compile-error-detail-is-not-swallowed')
manager = install('accept')
kill()
check(probe.state()['level'] == 5 and probe.gate(5), 'valid-reinstall-clears-error-and-rebinds-working-callbacks')
check(sum(len(v) for v in host.handlers.values()) == 9 and len(host.status) == 1, 'rule-reinstall-does-not-duplicate-event-bindings')

kernel = ctypes.windll.kernel32
kernel.GetModuleHandleW.argtypes = [ctypes.c_wchar_p]
kernel.GetModuleHandleW.restype = ctypes.c_void_p
check(not kernel.GetModuleHandleW(u'python27.dll') and not kernel.GetModuleHandleW(u'python23.dll'), 'rule-chain-does-not-load-an-upstream-or-second-Python-DLL')
result = dict(status='PASS', assertions=len(checks), checks=checks, native=probe.state(),
              scope='Real private fork -> actual production bridge -> authored ZIP -> actual loader/Runner -> registered host double -> authored callbacks -> actual catalog/progression/admission. Engine/Traveler boundaries are doubles. No game/mod scripts.')
with open(os.path.join(HERE, 'rule_chain27_result.json'), 'wb') as stream:
    stream.write(json.dumps(result, indent=2).encode('utf-8'))
print('RESULT_RULE_CHAIN27=PASS assertions=' + str(len(checks)))
