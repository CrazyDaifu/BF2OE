"""Existing capture commands for timed fixtures and resident product lanes."""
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


def payload_debug(config):
    """Same capture command contract: resident product uses compact receipts."""
    debug = config.get('debug', True)
    if type(debug) is not bool:
        raise ValueError('validated Config debug mode required')
    if config.get('service_mode') and not config.get('resident'):
        raise ValueError('product service requires resident capture mode')
    return False if config.get('resident') else debug
