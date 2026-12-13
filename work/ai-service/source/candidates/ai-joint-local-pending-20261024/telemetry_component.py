"""Load the selected telemetry file without changing global module search paths."""
import importlib.util
from pathlib import Path
import sys

_path = Path(__file__).resolve().parent.parent/'ai-session-telemetry-20261024/session_telemetry.py'
_name = '_bf2_joint_session_telemetry_20261024'
_spec = importlib.util.spec_from_file_location(_name,_path)
_module = importlib.util.module_from_spec(_spec)
# dataclass resolves its defining module while the source is executed.
sys.modules[_name] = _module
try:
    _spec.loader.exec_module(_module)
except BaseException:
    del sys.modules[_name]
    raise

# Extend only this candidate's private module instance. Older sessions keep
# their frozen schema and the two failure causes remain separately observable.
_module.COUNTERS += ('cutTerminalAdopted', 'disabledGoalAdopted', 'localHeldReady',
    'localHeldSkips','localHeldFaults','localHeldRequests','localActiveHeld')
_module.CUMULATIVE = frozenset(_module.COUNTERS) - {'publishedAwaitingProof', 'workerPendingBatches','localActiveHeld'}

SessionTelemetry = _module.SessionTelemetry
LaneTelemetry = _module.LaneTelemetry
sample_workers = _module.sample_workers
