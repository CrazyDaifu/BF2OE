"""Keep worker numeric preparation and attach owned cost identities only."""
import importlib.util
from pathlib import Path
import runpy

HERE=Path(__file__).resolve().parent
_base=runpy.run_path(str(HERE.parent/'ai-worker-prepared-20261024/plan.py'))
for _key,_value in _base.items():
    if not _key.startswith('__'):globals()[_key]=_value
_spec=importlib.util.spec_from_file_location('_owned_cost_plan_descriptor',HERE/'cost_descriptor.py')
_cost_descriptor=importlib.util.module_from_spec(_spec);_spec.loader.exec_module(_cost_descriptor)
_build_plan=_base['build_plan']


def build_plan(request,answer,geometry,nodes_base,graph_generation,*,compact=False):
    plan=_build_plan(request,answer,geometry,nodes_base,graph_generation,compact=compact)
    plan['owned_cost_descriptor']=_cost_descriptor.bind(plan,geometry,validate=not compact)
    return plan
