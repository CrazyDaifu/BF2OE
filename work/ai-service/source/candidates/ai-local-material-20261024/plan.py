"""Worker numeric nodes over a validated temporary endpoint material view."""
from pathlib import Path
import importlib.util
import runpy

_DIR=Path(__file__).resolve().parent
_BASE_NS=runpy.run_path(str(_DIR.parent/'ai-owned-cost-host-20261024/plan.py'))
for _key,_value in _BASE_NS.items():
    if not _key.startswith('__'):globals()[_key]=_value
HERE=_DIR
_spec=importlib.util.spec_from_file_location('_local_material_plan_helpers',HERE/'material.py')
_material=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(_material)
_BASE_BUILD=_BASE_NS['build_plan'];_BASE_METRICS=_BASE_NS['metrics']
_MATERIAL_METRICS=dict(material_plan_calls=0,material_patched_requests=0,material_patched_polygons=0,material_polygon_copy_bytes=0)

def build_plan(request,answer,geometry,nodes_base,graph_generation,*,compact=False):
    view,patches=_material.geometry_view(request,geometry,answer)
    _MATERIAL_METRICS['material_plan_calls']+=1
    if patches:
        _MATERIAL_METRICS['material_patched_requests']+=1;_MATERIAL_METRICS['material_patched_polygons']+=len(patches)
        _MATERIAL_METRICS['material_polygon_copy_bytes']+=len(view['raw']['polygons'])
    plan=_BASE_BUILD(request,answer,view,nodes_base,graph_generation,compact=compact)
    plan['material_overrides']=[dict(p) for p in patches]
    plan['request_echo']['material_overrides']=[dict(p) for p in patches]
    return plan

def metrics():return dict(_BASE_METRICS(),**_MATERIAL_METRICS)
