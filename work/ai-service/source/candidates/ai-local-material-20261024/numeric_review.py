"""Post-stop review; old native math remains independent of the new worker."""
from pathlib import Path
import importlib.util

HERE=Path(__file__).resolve().parent
def _load(name,path):
    spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
_old=_load('_material_poststop_original_review',HERE.parent/'ai-worker-prepared-20261024/worker_prepared_review.py')
ReviewError=_old.ReviewError

def review(local_dir):
    _old.reference_module=lambda:_load('_material_poststop_old_native_oracle',HERE/'oracle_plan.py')
    result=_old.review(local_dir)
    result['material_validation']='ready-bound endpoint-only request view; old native numeric mathematics'
    return result
