# coding: ascii
# Fixed loader for the five owned rule entries. CPython 2.3 zipimport does not
# accept the owned pack's ZIP comment, and this BF2 build has no nt/os module.
import sys, struct, zlib, imp, bf2oe_native, host

def _bf2oe_read_rules(path):
    wanted = ('BF2OECKXP/rules/progression_config.py',
              'BF2OECKXP/rules/progression_runner.py',
              'BF2OECKXP/rules/progression_custom.py',
              'BF2OECKXP/rules/progression_unlock.py',
              'BF2OECKXP/rules/progression_traveler.py')
    stream = open(path, 'rb')
    try:
        stream.seek(0, 2)
        length = stream.tell()
        if length < 86 or length > 33554432:
            raise ValueError('invalid owned ZIP size')
        stream.seek(length - 86)
        end = struct.unpack('<4s4H2IH', stream.read(22))
        if (end[0] != 'PK\005\006'.encode('ascii') or end[1] or end[2] or
                end[3] != end[4] or end[7] != 64 or
                end[6] + end[5] != length - 86):
            raise ValueError('invalid owned ZIP directory')
        stream.seek(end[6])
        entries = {}
        for index in range(end[4]):
            header = struct.unpack('<4s6H3I5H2I', stream.read(46))
            if header[0] != 'PK\001\002'.encode('ascii'):
                raise ValueError('invalid owned ZIP entry')
            name = stream.read(header[10]).decode('ascii')
            stream.seek(header[11] + header[12], 1)
            if name in wanted:
                if (name in entries or header[3] & 1 or header[4] not in (0, 8) or
                        header[8] > 131072 or header[9] > 131072 or header[13] or
                        (name != wanted[1] and header[9] > 65536)):
                    raise ValueError('invalid owned rule entry')
                entries[name] = header
        if stream.tell() != length - 86 or len(entries) != len(wanted):
            raise ValueError('incomplete owned rules')
        result = {}
        for name in wanted:
            entry = entries[name]
            stream.seek(entry[16])
            header = struct.unpack('<4s5H3I2H', stream.read(30))
            if (header[0] != 'PK\003\004'.encode('ascii') or
                    header[2] != entry[3] or header[3] != entry[4] or
                    stream.read(header[9]).decode('ascii') != name):
                raise ValueError('invalid rule local header')
            stream.seek(header[10], 1)
            if stream.tell() + entry[8] > end[6]:
                raise ValueError('rule data exceeds owned ZIP')
            data = stream.read(entry[8])
            if len(data) != entry[8]:
                raise ValueError('short owned rule data')
            if entry[4] == 8:
                data = zlib.decompress(data, -15)
            if len(data) != entry[9] or zlib.crc32(data) & 4294967295 != entry[7]:
                raise ValueError('owned rule CRC mismatch')
            result[name] = data
        return result
    finally:
        stream.close()

# History belongs to connected Players, independent of progression enablement.
# Soldier spawn/death/revive intentionally do not clear or consume a draw.
if 'bf2oe_selection_history_lifecycle' not in sys.modules:
    _bf2oe_history = imp.new_module('bf2oe_selection_history_lifecycle')
    def _bf2oe_history_reset(*args):
        bf2oe_native.selection_history_reset(3)
    def _bf2oe_history_disconnect(player):
        try:
            # BOT connect/disconnect history is handled by exact native Player*
            # at the original event packing calls, not a guessed Python index.
            if not player.isAIPlayer() and not player.isRemote():
                bf2oe_native.selection_history_reset(1)
        except Exception:
            # Unknown Python classification must not erase unrelated BOTs.
            bf2oe_native.selection_history_reset(1)
    _bf2oe_history.reset = _bf2oe_history_reset
    _bf2oe_history.disconnect = _bf2oe_history_disconnect
    host.registerHandler('PlayerDisconnect', _bf2oe_history.disconnect)
    host.registerHandler('Reset', _bf2oe_history.reset)
    sys.modules['bf2oe_selection_history_lifecycle'] = _bf2oe_history

_bf2oe_files = _bf2oe_read_rules(_bf2oe_path)
_bf2oe_cfg = {}
eval(compile(_bf2oe_files['BF2OECKXP/rules/progression_config.py'],
             'BF2OE/progression_config.py', 'exec'), _bf2oe_cfg, _bf2oe_cfg)
# Validate current pack configuration before invoking any selected rule source.
_bf2oe_rules = _bf2oe_cfg['effective_rules']
if (type(_bf2oe_cfg['enabled']) is not bool or type(_bf2oe_rules) is not list or
        _bf2oe_cfg['enabled'] != bool(_bf2oe_rules)):
    raise ValueError('inconsistent owned rule enable state')
_bf2oe_kinds = [r['kind'] for r in _bf2oe_rules]
if (len(_bf2oe_kinds) > 2 or (len(_bf2oe_kinds) == 2 and _bf2oe_kinds[0] == _bf2oe_kinds[1]) or
        [k for k in _bf2oe_kinds if k not in ('unlock', 'traveler')]):
    raise ValueError('invalid owned effective rules')
_bf2oe_expected = 'unlock'
if 'traveler' in _bf2oe_kinds:
    _bf2oe_expected = 'traveler'
    if 'unlock' in _bf2oe_kinds:
        _bf2oe_expected = 'combined'
if _bf2oe_cfg['rule_mode'] != _bf2oe_expected:
    raise ValueError('owned rule mode does not match selected rules')
_bf2oe_kind = {'unlock': 0, 'traveler': 1, 'combined': 2}[_bf2oe_cfg['rule_mode']]
_bf2oe_cfg['rule_sources'] = {
    'unlock': _bf2oe_files['BF2OECKXP/rules/progression_unlock.py'],
    'traveler': _bf2oe_files['BF2OECKXP/rules/progression_traveler.py']}
_bf2oe_mod = sys.modules.get('bf2oe_progression_runtime')
if (_bf2oe_mod is not None and getattr(_bf2oe_mod, '_bf2oe_source', None) !=
        _bf2oe_files['BF2OECKXP/rules/progression_runner.py']):
    raise ValueError('owned rule runner changed; restart the game before applying rules')
if _bf2oe_cfg['enabled'] or 'access_minutes' in _bf2oe_cfg:
    _bf2oe_cfg['script'] = _bf2oe_files['BF2OECKXP/rules/progression_custom.py']
    if _bf2oe_mod is None:
        _bf2oe_mod = imp.new_module('bf2oe_progression_runtime')
        _bf2oe_runner = _bf2oe_files['BF2OECKXP/rules/progression_runner.py']
        _bf2oe_runner = _bf2oe_runner.replace('\r\n'.encode('ascii'), '\n'.encode('ascii')).replace('\r'.encode('ascii'), '\n'.encode('ascii'))
        eval(compile(_bf2oe_runner,
                     'BF2OE/progression_runner.py', 'exec'),
             _bf2oe_mod.__dict__, _bf2oe_mod.__dict__)
        _bf2oe_mod._bf2oe_source = _bf2oe_files['BF2OECKXP/rules/progression_runner.py']
        sys.modules['bf2oe_progression_runtime'] = _bf2oe_mod
if _bf2oe_mod is not None:
    _bf2oe_plan = _bf2oe_mod.prepare(_bf2oe_cfg, bf2oe_native)
if bf2oe_native.configure(_bf2oe_cfg['enabled'], _bf2oe_cfg['kills_per_level'], _bf2oe_kind,
                          _bf2oe_cfg['traveler_kills_per_level']) is not True:
    raise ValueError('native rule configuration was not acknowledged')
if _bf2oe_mod is not None:
    _bf2oe_mod.install(_bf2oe_cfg, bf2oe_native, prepared=_bf2oe_plan)
