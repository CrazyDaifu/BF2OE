"""Exact session identity/receiver component; no global import-path changes."""
from pathlib import Path
import bridge_support

_module = bridge_support.load('_bf2_snapshot_session_identity',
    Path(__file__).resolve().parent.parent/'ai-session-identity-20261024/session_identity.py')
create_session_identity = _module.create_session_identity
session_nonce = _module.session_nonce
new_run_id = _module.new_run_id
RateConsumer = _module.RateConsumer
