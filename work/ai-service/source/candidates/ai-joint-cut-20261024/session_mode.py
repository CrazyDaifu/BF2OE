"""Formal resident mode; preparation still uses the qualified timed command."""
from pathlib import Path

HERE = Path(__file__).resolve().parent


def owner_path(lane):
    if lane not in ('local','cluster'):
        raise ValueError('unknown owner lane')
    return HERE.parent/'ai-resident-owner-20261024'/lane/'observer_timed.exe'


def capture_command(owner, common, seconds, config=None, publisher=None):
    if not config or not config.get('resident'):
        return [str(owner),'--capture',*map(str,common),str(seconds)]
    if publisher is None:
        raise ValueError('resident capture needs the exact publisher process')
    controller = config['controller']
    return [str(owner),'--capture-resident',*map(str,common),
        str(controller['pid']),str(controller['creation_ticks']),
        str(publisher['pid']),str(publisher['creation_ticks'])]
