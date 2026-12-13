"""JOB2/RES1-compatible local worker with a narrow negative-goal certificate."""
import importlib.util
import math
from pathlib import Path
import struct

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location('_local_terminal_legacy_transport', HERE.parent / 'ai-worker-transport-20261024/service.py')
legacy = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(legacy)
Clock = legacy.Clock


class Service(legacy.Service):
    def __init__(self, exe, graph, threads, graph_generation, clock):
        raw = Path(graph).read_bytes()
        if len(raw) < 40 or raw[:8] != b'PASTAR01':
            raise ValueError('local owned graph header')
        np, nv, ni, nn, nc, nj, generation = struct.unpack_from('<6IQ', raw, 8)
        cost_offset = 40 + np * 20 + nv * 12 + (ni + nn) * 4
        if not np or not nc or nj or generation != graph_generation or len(raw) != cost_offset + nc * 4:
            raise ValueError('local owned graph shape/identity')
        self.goal_materials = bytes(raw[41 + 20 * k] for k in range(np))
        self.goal_cost_bits = struct.unpack_from(f'<{nc}I', raw, cost_offset)
        if any(material >= nc for material in self.goal_materials):
            raise ValueError('local owned material bounds')
        if not Path(exe).name.lower().startswith('local'):
            raise ValueError('local terminal Service requires local worker')
        super().__init__(exe, graph, threads, graph_generation, clock)

    def drain(self):
        batches = super().drain()
        for batch in batches:
            for answer in batch['result']['results']:
                if answer['status'] != 'negative_goal':
                    continue
                goal = answer['goal']
                if (answer['terminal_reason'] != 'negative_goal' or answer['start'] == goal or
                    answer['config2c'] or answer['config30'] or answer['alternate_goals'] or
                    answer['allowed_regions'] or not 0 <= goal < len(self.goal_materials) or
                    answer['terminal_polygon'] != goal or answer['polygon_path'] or answer['portal_steps'] or
                    any(answer[name] for name in ('expansions', 'updates', 'reopens'))):
                    raise ValueError('local negative-goal certificate shape')
                material = self.goal_materials[goal]
                bits = self.goal_cost_bits[material]
                cost = struct.unpack('<f', struct.pack('<I', bits))[0]
                if not math.isfinite(cost) or not cost < 0 or answer['cost'] != cost:
                    raise ValueError('local negative-goal certificate cost')
                answer.update(goal_material=material, goal_cost_bits=bits)
        return batches
