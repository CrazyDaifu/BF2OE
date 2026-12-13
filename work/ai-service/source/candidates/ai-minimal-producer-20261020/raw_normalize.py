"""Current hash-bound raw spatial records to unclassified diagnostic geometry.

team=1 in worker rows is a constant query group, NOT a faction decoding.
JSON identity/gate declarations must come from the trusted upper-level reader.
"""
import math

EXE = '2907AED2358F3BA03C05F584927F1D80C7CC191F1B7D8BE74211D935F49FE334'
PROFILES = {
    'BF2-2907+STOCK-4F56': '4F56FA54A540E91844FA654CF25B09E261463B66DB58BB1498F540DF197DB00B',
    'BF2-2907+V022-E896': 'E8963AE258BF97AB9858949285D41E7985ABF64C9A901A48F27884F4E162CB81',
}
QUERY = 'unclassified_xz_proximity_no_team_semantics'


def integer(v, name, low=0, high=0xFFFFFFFF):
    if type(v) is not int or not low <= v <= high:
        raise ValueError('invalid '+name)
    return v


def normalize(record, *, allow_fixture=False):
    scope = record.get('scope')
    identity = record.get('identity')
    if scope == 'fixture_raw':
        if not allow_fixture:
            raise ValueError('raw fixture requires explicit opt-in')
        worker_scope = 'fixture'
    elif scope == 'runtime_raw_spatial_observation':
        if not isinstance(identity, dict):
            raise ValueError('missing raw profile identity')
        expected = PROFILES.get(identity.get('profile_id'))
        if (not expected or identity.get('exe_sha256') != EXE or
                identity.get('aidll_sha256') != expected):
            raise ValueError('unsupported raw profile pair')
        for key in ('pid', 'exe_base', 'aidll_base'):
            integer(identity.get(key), key, 1)
        for key in ('process_started_utc', 'exe_path', 'aidll_path'):
            if not isinstance(identity.get(key), str) or not identity[key]:
                raise ValueError('missing '+key)
        if record.get('profile_gates_passed') is not True:
            raise ValueError('raw producer profile gates not confirmed')
        worker_scope = 'runtime_external_observation'
    else:
        raise ValueError('unsupported raw scope')
    if record.get('engine_apply_allowed') is not False or record.get('native_lifetime_confirmed') is not False:
        raise ValueError('unsupported native/apply claim')
    epoch = integer(record.get('capture_epoch'), 'epoch', 1)
    sequence = integer(record.get('sequence'), 'sequence', 1)
    start = integer(record.get('capture_start_ns'), 'capture start', high=2**63-1)
    end = integer(record.get('capture_end_ns'), 'capture end', start, 2**63-1)
    if record.get('roster_stable') is not True:
        raise ValueError('unstable raw roster')
    rows = record.get('entities')
    if not isinstance(rows, list) or len(rows) > 256:
        raise ValueError('raw entity count outside capacity')
    entities, source_map, raw_fields, rejected, seen = [], {}, {}, {}, set()
    for row in rows:
        try:
            if not isinstance(row, dict) or row.get('sample_valid') is not True:
                raise ValueError('invalid raw sample')
            if any(k in row for k in ('team', 'alive', 'native_generation')):
                raise ValueError('raw row contains interpreted native fields')
            key = row.get('source_key')
            if not isinstance(key, str) or not key or key in seen:
                raise ValueError('missing or duplicate raw identity')
            index = integer(row.get('player_index_raw'), 'player index raw')
            team = integer(row.get('team_raw'), 'team raw')
            chain = row.get('host_chain')
            if not isinstance(chain, dict):
                raise ValueError('missing host chain')
            chain_copy = {'roster_ordinal': integer(chain.get('roster_ordinal'), 'ordinal', high=255)}
            for name in ('roster_holder', 'botmain', 'adapter', 'player', 'controlled_holder', 'controlled_owner'):
                chain_copy[name] = integer(chain.get(name), name, 0x10000)
            xyz = row.get('position_xyz')
            if (not isinstance(xyz, list) or len(xyz) != 3 or
                    any(type(v) not in (int, float) or not math.isfinite(v) or abs(v) > 1e6 for v in xyz)):
                raise ValueError('invalid raw position')
            seen.add(key)
            sample = len(entities)+1
            entities.append({'sample_id': sample, 'team': 1, 'x': xyz[0], 'z': xyz[2], 'sample_valid': True})
            source_map[str(sample)] = key
            raw_fields[str(sample)] = {'player_index_raw': index, 'team_raw': team, 'host_chain': chain_copy}
        except ValueError as error:
            reason = str(error)
            rejected[reason] = rejected.get(reason, 0)+1
    producer_rejected = record.get('producer_rejected', {})
    if not isinstance(producer_rejected, dict):
        raise ValueError('invalid producer reject counts')
    for reason, count in producer_rejected.items():
        if not isinstance(reason, str):
            raise ValueError('invalid producer reject reason')
        integer(count, 'producer reject count')
    return {'schema_version': 1,
            'worker_input': {'scope': worker_scope, 'capture_epoch': epoch, 'sequence': sequence,
                             'capture_start_ns': start, 'capture_end_ns': end,
                             'identity_semantics': 'batch_local_sample_ids_not_native_generation',
                             'query_semantics': QUERY, 'entities': entities},
            'host_metadata': {'identity': identity, 'source_scope': scope, 'source_key_map': source_map,
                              'raw_fields': raw_fields, 'rejected': rejected,
                              'producer_rejected': dict(producer_rejected),
                              'query_group_semantics': 'constant_1_not_native_faction',
                              'engine_lifetime_confirmed': False, 'allowed_consumer': 'diagnostic_shadow_only'}}
