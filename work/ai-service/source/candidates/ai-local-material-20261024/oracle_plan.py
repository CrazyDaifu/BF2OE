"""Independent old native numeric mathematics with ready-bound input material."""
from pathlib import Path
import importlib.util
import runpy

_DIR=Path(__file__).resolve().parent
_BASE_NS=runpy.run_path(str(_DIR.parent/'ai-native-plan-20261024/plan.py'))
for _key,_value in _BASE_NS.items():
    if not _key.startswith('__'):globals()[_key]=_value
HERE=_DIR
_spec=importlib.util.spec_from_file_location('_local_material_oracle_helpers',HERE/'material.py')
_material=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(_material)
_BASE_BUILD=_BASE_NS['build_plan'];_BASE_CLOSE=_BASE_NS['close']

def build_plan(request,answer,geometry,nodes_base,graph_generation):
    view,patches=_material.geometry_view(request,geometry,answer,immutable=True)
    try:
        plan=_BASE_BUILD(request,answer,view,nodes_base,graph_generation)
        plan['material_overrides']=[dict(p) for p in patches]
        return plan
    finally:
        if view is not geometry:_BASE_CLOSE([view])
