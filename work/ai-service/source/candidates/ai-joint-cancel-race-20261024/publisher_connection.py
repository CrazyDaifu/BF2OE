"""Bind the qualified PWB2 component without changing its resource paths."""
import importlib.util
from pathlib import Path
import runtime_components

_path = runtime_components.SHARED/'publisher_connection.py'
_spec = importlib.util.spec_from_file_location('pwb2_component', _path)
_component = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_component)
Connection = _component.Connection
BatchTransportError = _component.BatchTransportError
BatchOperationError = _component.BatchOperationError
