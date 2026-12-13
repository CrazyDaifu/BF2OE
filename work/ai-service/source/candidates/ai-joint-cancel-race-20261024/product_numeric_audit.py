"""Optional worker-node numerical self-audit. Never claims native freshness."""
from pathlib import Path
import importlib.util

def check(plan):
    path=Path(__file__).resolve().parent.parent/'ai-worker-prepared-20261024/debug_oracle.py'
    spec=importlib.util.spec_from_file_location('_product_debug_numeric',path)
    oracle=importlib.util.module_from_spec(spec);spec.loader.exec_module(oracle)
    contexts={row['polygon']:row for row in plan['path_contexts']}
    nodes,images=oracle._nodes(plan['request_echo'],plan['polygon_path'],plan['portal_steps'],
        contexts,[oracle.number(bits) for bits in plan['full_cost_bits']],plan['nodes_base'])
    if nodes!=plan['nodes'] or images.hex()!=plan['node_bytes_hex'] or nodes[-1]['address']!=plan['result_node']:
        raise ValueError('Debug worker numeric node self-audit failed')
    return True
