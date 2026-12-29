# coding: ascii
"""BF2 Python 2.3 compatible event runner; native bridge supplied at bootstrap.

No import side effects, native offsets, console output layout, or file writes.
The bridge is an explicit integration boundary, not an offline runtime adapter.
"""

try:
    _text_type = unicode
    _integer_types = (int, long)
except NameError:
    _text_type = str
    _integer_types = (int,)
_byte_type = type(''.encode('utf-8'))


DEFAULT_SCRIPT = (
    u"# coding: utf-8\n"
    u"# \u6b66\u5668\u9010\u7ea7\u89e3\u9501\u793a\u4f8b\uff1a\u9ed8\u8ba4\u5173\u95ed\uff1b\u4fdd\u5b58\u7684\u5f00\u5173\u548c\u9608\u503c\u4fdd\u6301\u3002\n"
    u"# \u540c\u7c7b\u4ec5\u6700\u9ad8\u4f18\u5148\u7ea7\u7684\u542f\u7528\u9879\u751f\u6548\uff0c\u53ef\u4e0e\u65c5\u884c\u8005\u540c\u65f6\u8fd0\u884c\u3002\n"
    u"# \u672c\u5730\u73a9\u5bb6\u540c\u4e00\u9635\u8425\u8de8\u5175\u79cd\u5171\u4eab\u5404\u680f\u8fdb\u5ea6\uff1b\u6362\u9635\u8425\u6216\u65b0\u5bf9\u5c40\u6e05\u96f6\uff0c\u6b7b\u4ea1/\u540c\u961f\u6362\u5175\u79cd\u4fdd\u7559\u3002\n"
    u"# \u4ec5\u4f7f\u7528\u51fb\u6740\u4e8b\u4ef6\u643a\u5e26\u7684\u771f\u5b9e\u6b66\u5668\u6765\u6e90\uff1b\u7f3a\u5931\u3001\u65e0\u6cd5\u5339\u914d\u6216\u8de8\u680f\u6b67\u4e49\u4e0d\u8ba1\u3002\n"
    u"# \u4e0d\u8bfb\u53d6\u5f53\u524d\u624b\u6301\u6b66\u5668\u6765\u731c\u6d4b\u5ef6\u8fdf\u6295\u5c04\u7269\u6765\u6e90\uff1b\u81ea\u6740\u548c\u961f\u53cb\u51fb\u6740\u4e0d\u8ba1\u3002\n"
    u"# \u4f7f\u7528 Python 2.3 \u8bed\u6cd5\u548c UTF-8\uff1b\u811a\u672c\u6700\u591a 8192 \u5b57\u8282\u3002\n"
    u"\n"
    u"def accept_kill(event):\n"
    u"    # slot \u662f\u5df2\u552f\u4e00\u6838\u5b9e\u7684\u51fb\u6740\u6b66\u5668\u680f\u4f4d\uff1b1\u5200\u30012\u526f\u6b66\u5668\u30013\u4e3b\u6b66\u5668\u3002\n"
    u"    # 2 \u526f\u6b66\u5668\u30013 \u4e3b\u6b66\u5668\u4ecd\u5404\u81ea\u9010\u7ea7\uff1b\u5176\u5b83\u680f\u5728\u672c\u5c40\u9996\u6b21\u5b9e\u9645\u89e3\u9501\u540e\u7edf\u4e00\u5168\u5f00\u3002\n"
    u"    # is_primary \u517c\u5bb9\u65e7\u81ea\u5b9a\u4e49\u811a\u672c\uff0c\u4ec5 slot == 3 \u65f6\u4e3a True\u3002\n"
    u"    # team/victim_team\uff1a\u9635\u84251\u62162\uff1bclass_index\uff1a\u5f53\u524d\u5175\u79cd0..6\u3002\n"
    u"    # weapon/kit\uff1a\u5b9e\u9645\u6a21\u677f\u8c03\u7528\u4ee3\u7801\uff0c\u4e0d\u662f\u4e2d\u6587\u663e\u793a\u540d\u3002\n"
    u"    # attacker_index/victim_index\uff1a\u672c\u56de\u5408\u73a9\u5bb6\u7d22\u5f15\uff1bround_epoch\uff1a\u72b6\u6001\u4ee3\u53f7\u3002\n"
    u"    # \u53ef\u6309 slot\u3001team\u3001class_index \u6216 weapon \u7b5b\u9009\uff0c\u4f46\u4e0d\u80fd\u7ed5\u8fc7\u88c5\u5907\u51c6\u5165\u3002\n"
    u"    return event['is_enemy']\n"
    u"\n"
    u"def unlock_level(progress):\n"
    u"    # kills \u5c5e\u4e8e\u5f53\u524d\u73a9\u5bb6\u672c\u9635\u8425\u7684\u672c\u680f\u4f4d\uff0c\u8de8\u5175\u79cd\u5171\u4eab\uff1b\u666e\u901a\u6b7b\u4ea1\u6216\u51fa\u751f\u4e0d\u6e05\u96f6\u3002\n"
    u"    # slot \u4e0e event \u76f8\u540c\uff1bkills_per_level \u4e3a\u754c\u9762\u9608\u503c1..1000\uff0c\u9ed8\u8ba45\u3002\n"
    u"    # levels \u662f\u8be5\u680f\u4f4d\u5408\u6cd5\u88c5\u5907\u6c60\u5b9e\u9645\u7b49\u7ea7\uff0c\u5347\u5e8f\u4e14\u4e0d\u91cd\u590d\uff0c\u9996\u9879\u4e3a0\u3002\n"
    u"    # \u4f8b\u5982 (0, 2, 5)\uff0c\u8fd4\u56de\u771f\u5b9e\u7b49\u7ea7\uff0c\u4e0d\u8981\u8fd4\u56de\u6570\u7ec4\u4e0b\u6807\u6216 bool\u3002\n"
    u"    # current_level \u662f\u5171\u4eab\u89e3\u9501\u6b65\u6570\u6620\u5c04\u5230\u5f53\u524d\u5175\u79cd\u540e\u7684\u771f\u5b9e\u7b49\u7ea7\uff1b\u4e0d\u80fd\u5012\u9000\u3002\n"
    u"    # \u6362\u9635\u8425\uff08\u542b\u5207\u56de\u65e7\u9635\u8425\uff09\u3001\u65b0\u5bf9\u5c40\u3001\u91cd\u65b0\u8fde\u63a5\u6216\u672c\u5730\u8eab\u4efd\u53d8\u5316\u6e05\u9664\u5168\u90e8\u8ba1\u6570\u3002\n"
    u"    levels = progress['levels']\n"
    u"    step = progress['kills'] // progress['kills_per_level']\n"
    u"    if progress['slot'] not in (2, 3):\n"
    u"        if step:\n            return levels[-1]\n        return 0\n"
    u"    return levels[min(step, len(levels) - 1)]\n"
)

DEFAULT_TRAVELER_SCRIPT = (
    u"# coding: utf-8\n"
    u"# \u65c5\u884c\u8005\u793a\u4f8b\uff0c\u9ed8\u8ba4\u5173\u95ed\uff1b\u540c\u7c7b\u4ec5\u6700\u9ad8\u4f18\u5148\u7ea7\u7684\u542f\u7528\u9879\u751f\u6548\u3002\n"
    u"# \u53ef\u4e0e\u53e6\u4e00\u7c7b\u89c4\u5219\u540c\u65f6\u542f\u7528\uff1b\u5217\u8868\u4e2d\u8f83\u4f4e\u7684\u540c\u7c7b\u542f\u7528\u9879\u4f1a\u88ab\u8986\u76d6\u3002\n"
    u"# \u5e94\u7528\u672c\u6a21\u677f\u4f1a\u628a\u754c\u9762\u9608\u503c\u6062\u590d\u4e3a 2\uff0c\u4ecd\u987b\u624b\u52a8\u52fe\u9009\u542f\u7528\u3002\n"
    u"# \u4f7f\u7528 BF2 \u5185\u7f6e Python 2.3 \u8bed\u6cd5\uff0c\u4fdd\u5b58\u4e3a UTF-8\uff1b\u6574\u4e2a\u811a\u672c\u6700\u591a 8192 \u5b57\u8282\u3002\n"
    u"#\n"
    u"# \u8ba1\u6570\u8303\u56f4\uff1a\u5f53\u524d\u672c\u5730\u73a9\u5bb6\u672c\u56de\u5408\u7684\u654c\u65b9\u51fb\u6740\u603b\u6570\uff0c\u4e0d\u9650\u5b9a\u5175\u79cd\u4e3b\u6b66\u5668\u3002\n"
    u"# \u5168\u90e8\u9635\u8425\u548c\u5175\u79cd\u5171\u7528\u8fd9\u4efd\u8ba1\u6570\uff0c\u6362\u804c\u4e1a\u4e0d\u6e05\u96f6\uff1b\u666e\u901a\u6b7b\u4ea1\u3001\u51fa\u751f\u4e0d\u6e05\u96f6\u3002\n"
    u"# \u56de\u5408\u91cd\u7f6e\u3001\u91cd\u65b0\u8fde\u63a5\u6216\u672c\u5730\u73a9\u5bb6\u8eab\u4efd\u53d8\u5316\u4f1a\u91cd\u7f6e\uff1b\u4e0d\u5728\u8de8\u56de\u5408\u6863\u6848\u4e2d\u7d2f\u8ba1\u3002\n"
    u"# \u8fd4\u56de True \u540e\uff0c\u5ef6\u8fdf 0.51 \u79d2\uff08\u539f 0.01 \u79d2\u589e\u52a0 0.5 \u79d2\uff09\u518d\u4e3a\u4ecd\u5b58\u6d3b\u4e14\u8eab\u4efd\u672a\u53d8\u7684\u73a9\u5bb6\u6362\u88c5\uff0c\n"
    u"# \u51fa\u751f\u6216\u542f\u7528\u65f6\u4fdd\u6301\u666e\u901a\u914d\u88c5\uff0c\u9996\u6b21\u51fb\u6740\u8fbe\u6807\u540e\u624d\u6362\u88c5\uff1b\u4fdd\u7559\u5f53\u524d\u5175\u79cd\u548c 4..8 \u680f\u3002\n"
    u"# \u6bcf\u6b21\u8fbe\u6807\u7ee7\u7eed\u968f\u673a 1 \u680f\uff1b\u5408\u5e76\u5408\u6cd5\u4e3b/\u526f\u6b66\u5668\u6c60\u3001\u6309\u6b66\u5668\u6a21\u677f\u53bb\u91cd\u540e\u53ea\u62bd\u4e00\u628a\u3002\n"
    u"# \u6e05\u7a7a 2\u30013 \u680f\u540e\u628a\u62bd\u4e2d\u6b66\u5668\u653e\u56de\u5176\u5bf9\u5e94\u680f\u5e76\u81ea\u52a8\u5207\u6362\uff0c\u53e6\u4e00\u680f\u4e3a\u7a7a\uff1b\u4ecd\u9075\u5b88\u88c5\u5907\u6c60\u548c\u89e3\u9501\u6761\u4ef6\u3002\n"
    u"# \u6b64\u89c4\u5219\u53ea\u63d0\u51fa\u6362\u88c5\u8bf7\u6c42\uff0c\u4e0d\u53d1\u5e03\u6216\u63d0\u9ad8\u89e3\u9501\u7b49\u7ea7\uff1b\u5f00\u542f\u65c5\u884c\u8005\u4e0d\u4f1a\u8d4b\u4e88\u89e3\u9501\u6743\u9650\u3002\n"
    u"\n"
    u"def accept_kill(event):\n"
    u"    # is_enemy\uff1a\u8fd0\u884c\u5668\u5df2\u6838\u5b9e\u4e3a\u654c\u65b9\u51fb\u6740\uff1b\u81ea\u6740\u3001\u961f\u53cb\u51fb\u6740\u4e0d\u4f1a\u8ba1\u5165\u3002\n"
    u"    # team / victim_team\uff1a\u653b\u51fb\u8005 / \u53d7\u5bb3\u8005\u9635\u8425\uff0c1 \u6216 2\u3002\n"
    u"    # class_index\uff1a0\u7279\u79cd\u30011\u72d9\u51fb\u30012\u7a81\u51fb\u30013\u8865\u7ed9\u30014\u5de5\u7a0b\u30015\u533b\u7597\u30016\u53cd\u5766\u514b\uff1b\u672a\u77e5\u4e3a None\u3002\n"
    u"    # weapon / kit\uff1a\u6b66\u5668 / \u5175\u79cd\u8c03\u7528\u4ee3\u7801\uff1b\u7f3a\u5931\u65f6\u4e3a\u7a7a\u5b57\u7b26\u4e32\uff0c\u4e0d\u662f\u663e\u793a\u540d\u3002\n"
    u"    # attacker_index / victim_index\uff1a\u73a9\u5bb6\u7d22\u5f15\uff1bround_epoch\uff1a\u5f53\u524d\u56de\u5408\u72b6\u6001\u4ee3\u53f7\u3002\n"
    u"    # \u6b64\u6a21\u5f0f\u6ca1\u6709 is_primary \u5b57\u6bb5\uff0c\u4e0d\u4f1a\u628a\u88c5\u5907\u540d\u731c\u6210\u201c\u4e3b\u6b66\u5668\u201d\u3002\n"
    u"    # \u82e5\u53ea\u60f3\u8ba9\u67d0\u4e9b\u51fb\u6740\u8ba1\u6570\uff0c\u53ef\u53d6\u6d88\u5bf9\u5e94\u6761\u4ef6\u7684\u6ce8\u91ca\uff1b\u672a\u77e5\u5b57\u6bb5\u503c\u4f1a\u88ab\u8fd9\u4e9b\u6761\u4ef6\u62d2\u7edd\uff1a\n"
    u"    # if event['team'] != 1:\n"
    u"    #     return False\n"
    u"    # if event['class_index'] != 2:\n"
    u"    #     return False\n"
    u"    # if event['weapon'] != 'usrif_m16a2':\n"
    u"    #     return False\n"
    u"    # \u5fc5\u987b\u8fd4\u56de bool\uff1aTrue \u8ba1\u5165\u603b\u6570\uff0cFalse \u4e0d\u8ba1\uff1b\u4e0d\u8981\u8fd4\u56de 1\u3001None \u6216\u5b57\u7b26\u4e32\u3002\n"
    u"    return event['is_enemy']\n"
    u"\n"
    u"def traveler_trigger(progress):\n"
    u"    # kills\uff1a\u542b\u672c\u6b21\u5df2\u63a5\u53d7\u51fb\u6740\u7684\u672c\u5730\u73a9\u5bb6\u603b\u6570\uff0c\u8de8\u5175\u79cd\u3001\u9635\u8425\u5171\u7528\u3002\n"
    u"    # kills_per_level\uff1a\u754c\u9762\u89e6\u53d1\u9608\u503c\uff0c1..1000\uff1b\u5b57\u6bb5\u540d\u4e3a\u517c\u5bb9\u65e2\u6709\u53c2\u6570\u4fdd\u7559\uff0c\u9ed8\u8ba4 2\u3002\n"
    u"    # team / class_index\uff1a\u4e8b\u4ef6\u5f53\u524d\u9635\u8425\u548c\u5175\u79cd\uff1bclass_index \u53ef\u80fd\u4e3a None\u3002\n"
    u"    # round_epoch\uff1a\u5f53\u524d\u56de\u5408\u72b6\u6001\u4ee3\u53f7\u3002\u65c5\u884c\u8005\u7684 progress \u6ca1\u6709 levels/current_level\u3002\n"
    u"    # \u5fc5\u987b\u8fd4\u56de bool\u3002True \u8bf7\u6c42\u672c\u6b21\u6362\u88c5\uff0cFalse \u4ec5\u7d2f\u8ba1\u8ba1\u6570\u800c\u4e0d\u6362\u88c5\u3002\n"
    u"    return progress['kills'] % progress['kills_per_level'] == 0\n"
    u"\n"
    u"def unlock_level(progress):\n"
    u"    # \u4ec5\u4f9b\u5c06\u6b64\u811a\u672c\u5207\u56de\u201c\u9010\u7ea7\u89e3\u9501\u201d\u6a21\u5f0f\u65f6\u4f7f\u7528\uff1b\u65c5\u884c\u8005\u4e0d\u4f1a\u8c03\u7528\u6b64\u51fd\u6570\u3002\n"
    u"    # \u8be5\u6a21\u5f0f\u624d\u63d0\u4f9b levels/current_level\uff0c\u4e14\u6309\u9635\u8425\u3001\u5175\u79cd\u3001\u6b66\u5668\u680f\u4f4d\u5206\u522b\u8ba1\u6570\u3002\n"
    u"    index = progress['kills'] // progress['kills_per_level']\n"
    u"    levels = progress['levels']\n"
    u"    return levels[min(index, len(levels) - 1)]\n"
)


def _integer(value, low, high):
    return type(value) in _integer_types and low <= value <= high


def _safe_name(value):
    if type(value) not in (_text_type, _byte_type):
        return False
    if type(value) is _byte_type:
        try:
            value = value.decode('ascii')
        except UnicodeError:
            return False
    if not 1 <= len(value) <= 63:
        return False
    for ch in value:
        if not ('A' <= ch <= 'Z' or 'a' <= ch <= 'z' or
                '0' <= ch <= '9' or ch == '_' or ch == '-'):
            return False
    return True


def _starts_with_marker(source, marker):
    if type(source) is _byte_type:
        source = source.decode('utf-8')
    return source.lstrip(u'\ufeff \r\n\t').splitlines()[:1] == [marker]


def _compile_source(source, rule_mode='unlock'):
    if rule_mode not in ('unlock', 'traveler', 'access'):
        raise ValueError('unknown rule mode')
    if type(source) is _text_type:
        source = source.encode('utf-8')
    if type(source) is not _byte_type or len(source) > 8192:
        raise ValueError('rule source must be UTF-8, at most 8192 bytes')
    decoded = source.decode('utf-8')
    if '\0'.encode('ascii') in source:
        raise ValueError('rule source contains NUL')
    if decoded and ord(decoded[0]) == 0xfeff:
        source = source[3:]
    # compile() in the embedded 2.3 interpreter does not apply the file reader's
    # universal-newline translation. Imported Windows .py text needs it here.
    source = source.replace('\r\n'.encode('ascii'), '\n'.encode('ascii'))
    source = source.replace('\r'.encode('ascii'), '\n'.encode('ascii'))
    # A coding line makes UTF-8 comments work in the embedded Python 2.3.
    return compile('# coding: utf-8\n'.encode('ascii') + source, 'BF2OE/rule_' + rule_mode + '.py', 'exec')


def _callbacks(source, rule_mode='unlock', compiled=None):
    code = compiled
    if code is None:
        code = _compile_source(source, rule_mode)
    namespace = {}
    eval(code, namespace, namespace)
    accept = namespace.get('accept_kill')
    callback = 'unlock_level'
    if rule_mode == 'traveler':
        callback = 'traveler_trigger'
    level = namespace.get(callback)
    if not callable(accept) or not callable(level):
        raise ValueError('define accept_kill(event) and ' + callback + '(progress)')
    return accept, level


def _native_snapshot(snapshot):
    if (type(snapshot) is not dict or
            not _integer(snapshot.get('progression_api'), 2, 2) or
            type(snapshot.get('enabled')) is not bool or
            not _integer(snapshot.get('epoch'), 1, 0x7fffffff)):
        raise ValueError('invalid native API2 snapshot')
    return snapshot


def prepare(config, bridge):
    """Pure rule preparation: no callbacks, native writes, or event registration.

    Syntax failures belong to one rule, not the other selected rule. The owned
    loader may prepare before configure; its HUD policy is not rolled back here.
    """
    if type(config) is not dict or type(config.get('enabled', False)) is not bool:
        raise ValueError('invalid rule enable state')
    plan = {'enabled': config.get('enabled', False),
            'manager': 'effective_rules' in config, 'rules': []}
    if not plan['enabled']:
        return plan
    if plan['manager']:
        rules, sources = config.get('effective_rules'), config.get('rule_sources')
        if type(rules) not in (list, tuple) or type(sources) is not dict:
            raise ValueError('effective_rules and rule_sources are required')
    else:
        mode = config.get('rule_mode', 'unlock')
        if mode not in ('unlock', 'traveler'):
            raise ValueError('invalid effective rule kind')
        rules = [{'kind': mode, 'kills_per_level': config.get('kills_per_level', 5)}]
        sources = {mode: config.get('script')}
    selected, kinds = [], []
    for rule in rules:
        if type(rule) is not dict or rule.get('kind') not in ('unlock', 'traveler'):
            raise ValueError('invalid effective rule kind')
        mode = rule['kind']
        if mode in kinds:
            continue
        if not _integer(rule.get('kills_per_level'), 1, 1000) or mode not in sources:
            raise ValueError('invalid effective rule parameters/source')
        kinds.append(mode)
        source = sources[mode]
        if source is None:
            source = DEFAULT_SCRIPT
            if mode == 'traveler':
                source = DEFAULT_TRAVELER_SCRIPT
        selected.append((mode, rule['kills_per_level'], source))
    if not selected:
        raise ValueError('enabled manager has no effective rules')
    required = ['snapshot', 'reset', 'fail']
    if 'unlock' in kinds:
        required.extend(['match', 'publish'])
    if 'traveler' in kinds:
        required.extend(['traveler_context', 'traveler_event',
                         'traveler_commit', 'traveler_cancel'])
    for name in required:
        if not callable(getattr(bridge, name, None)):
            raise ValueError('native bridge is missing ' + name)
    snapshot = _native_snapshot(bridge.snapshot())
    if plan['manager'] and not _integer(snapshot.get('rule_kind'), 0, 2):
        raise ValueError('invalid native rule-manager snapshot')
    for mode, threshold, source in selected:
        code, error = None, None
        try:
            code = _compile_source(source, mode)
        except Exception:
            import sys
            error = sys.exc_info()[1]
        plan['rules'].append((mode, threshold, source, code, error))
    return plan


def _capture_kill(victim, attacker, weapon, want_unlock, want_traveler):
    """Capture entry facts once; no user callback receives this private mapping.

    Missing/invalid weapon sources may reject unlock without rejecting Traveler.
    Only the existing deferred-ticket path retains the attacker object.
    """
    if (attacker is None or not attacker.isValid() or attacker.isAIPlayer() or
            attacker.isRemote() or victim is None or not victim.isValid()):
        return None
    attacker_index, victim_index = attacker.index, victim.index
    if (not _integer(attacker_index, 0, 255) or
            not _integer(victim_index, 0, 255) or attacker_index == victim_index):
        return None
    team, victim_team = attacker.getTeam(), victim.getTeam()
    if not _integer(team, 1, 2) or not _integer(victim_team, 1, 2) or team == victim_team:
        return None
    kit, kit_name, kit_error = None, '', None
    weapon_name, weapon_error, source_skip = '', None, ''
    if want_traveler or weapon is not None:
        try:
            kit = attacker.getKit()
            if kit is not None:
                kit_name = kit.templateName
        except Exception:
            import sys
            kit_error = sys.exc_info()[1]
    # Each consumer decides whether a captured read error applies to its mode.
    # In particular, missing event weapon rejects unlock before Kit is needed.
    read_unlock = want_unlock and kit_error is None and kit is not None
    read_traveler = (want_traveler and kit_error is None and
                     (kit is None or _safe_name(kit_name)))
    if weapon is None:
        source_skip = 'missing_event_weapon'
    else:
        if read_unlock:
            try:
                if not weapon.isValid():
                    source_skip = 'invalid_event_weapon'
            except Exception:
                source_skip = 'unreadable_event_weapon'
        if read_traveler or (read_unlock and not source_skip):
            try:
                weapon_name = weapon.templateName
            except Exception:
                import sys
                weapon_error = sys.exc_info()[1]
                if not source_skip:
                    source_skip = 'unreadable_event_weapon'
    return {'attacker': attacker, 'attacker_index': attacker_index,
            'victim_index': victim_index, 'team': team, 'victim_team': victim_team,
            'kit_present': kit is not None, 'kit': kit_name, 'kit_error': kit_error,
            'weapon': weapon_name,
            'weapon_present': weapon is not None, 'weapon_error': weapon_error,
            'source_skip': source_skip}


def _feedback(bridge, mode, line, elapsed=0, duration=0, kills=0, target=0, flags=0):
    # Reporting is optional and cannot reverse a successful publication.
    try:
        send = getattr(bridge, 'rule_feedback', None)
        if send is not None:
            send({'access': 0, 'unlock': 1, 'traveler': 2}[mode], line, elapsed, duration, kills, target, flags)
    except Exception:
        pass


class Runner:
    def __init__(self, host_api, bf2_api, bridge, enabled=False,
                 kills_per_level=5, script=None, rule_mode='unlock', prepared=None):
        self.host = host_api
        self.bf2 = bf2_api
        self.bridge = bridge
        self.enabled = enabled is True
        self.kills_per_level = kills_per_level
        self.bonus_timer, self.bonus_serial, self.death_reset = None, 0, False
        self.round_scope = False
        self.round_unlocked = False
        self.bonus_due, self.bonus_remaining = 0, 0
        self.rule_mode = rule_mode
        self.playing = False
        self.paused = False
        self.failed = False
        self.busy = False
        self.serial = 0
        self.epoch = 0
        self.seq = 0
        self.owner = None
        self.unlock_team = None
        self.connection = {}
        self.victims = {}
        self.progress = {}
        self.traveler_kills = 0
        self.traveler_timers = {}
        self.traveler_life = 0
        self.source_skips = {}
        self.diagnostic_failures = 0
        self.last_diagnostic_error = ''
        self.accept = None
        self.level = None
        if not self.enabled:
            return
        try:
            if rule_mode not in ('unlock', 'traveler'):
                raise ValueError('rule_mode must be unlock or traveler')
            if not _integer(kills_per_level, 1, 1000):
                raise ValueError('kills_per_level must be in 1..1000')
            self._reset('install')
            if not self.enabled:
                return
            if script is None:
                script = DEFAULT_SCRIPT
                if rule_mode == 'traveler':
                    script = DEFAULT_TRAVELER_SCRIPT
            code = None
            if prepared is not None:
                code, error = prepared
                if error is not None:
                    raise error
            marker = '# bf2oe:scope=round'
            self.round_scope = rule_mode == 'unlock' and _starts_with_marker(script, marker)
            self.accept, self.level = _callbacks(script, rule_mode, code)
            self.failed = False
            self._diagnostic('installed threshold=%d epoch=%d' %
                             (self.kills_per_level, self.epoch))
        except Exception:
            self._error('configuration')

    def _diagnostic_failure(self, stage):
        self.diagnostic_failures += 1
        self.last_diagnostic_error = stage

    def _write_diagnostic(self, text):
        try:
            self.host.log(text)
        except Exception:
            self._diagnostic_failure('log')

    def _diagnostic(self, detail):
        self._write_diagnostic('BF2OE rules mode=' + self.rule_mode + ': ' + detail)

    def _source_skip(self, reason):
        # Bounded reasons and rate-limited logs; no player/object pointers retained.
        count = self.source_skips.get(reason, 0) + 1
        self.source_skips[reason] = count
        if count == 1 or count % 100 == 0:
            self._diagnostic('skip_source reason=%s count=%d' % (reason, count))

    def _traveler_diagnostic(self, detail):
        try:
            status = self.bridge.traveler_status()
            if type(status) is not dict:
                raise ValueError('traveler status must return a dictionary')
            text = detail + ' native=' + repr(status)
        except Exception:
            self._diagnostic_failure('traveler_status')
            text = detail + ' native=diagnostic_unavailable'
        self._diagnostic(text)

    def _log_error(self, code):
        try:
            import sys
            info = sys.exc_info()
            error, tb = info[1], info[2]
            detail = repr(error)
            line, column = 0, 0
            if error is not None:
                detail = error.__class__.__name__ + ' ' + repr(error.args)
                if isinstance(error, SyntaxError):
                    detail = error.__class__.__name__ + ' ' + repr(error.msg)
                    line = max(1, (error.lineno or 1) - 1)
                    column = error.offset or 0
                else:
                    while tb is not None:
                        if tb.tb_frame.f_code.co_filename == 'BF2OE/rule_' + self.rule_mode + '.py':
                            line = max(1, tb.tb_lineno - 1)
                        tb = tb.tb_next
            # compile() prepends one UTF-8 coding line; report editor source lines.
            if self.failed:
                _feedback(self.bridge, self.rule_mode, line)
            where = ''
            if line:
                where = ' source_line=%d column=%d' % (line, column)
            self._write_diagnostic('BF2OE progression error [' + code + '; mode=' +
                          self.rule_mode + where + ']: ' + detail)
        except Exception:
            self._diagnostic_failure('error_detail')
            self._write_diagnostic('BF2OE rule error; diagnostic detail unavailable')

    def _grant_time(self, seconds):
        # HUD metadata cannot decide whether a valid grant takes effect.
        try:
            send = getattr(self.bridge, 'grant_time', None)
            if send is not None:
                whole = int(seconds)
                if seconds > whole:
                    whole += 1
                send(self.epoch, whole)
        except Exception:
            self._diagnostic_failure('grant_time')

    def _stop_bonus_timer(self):
        timer = self.bonus_timer
        self.bonus_timer = None
        self.bonus_serial += 1
        if timer is not None:
            try:
                timer.destroy()
            except Exception:
                # An already retired engine timer cannot spend the new serial.
                self._diagnostic_failure('bonus_timer_cleanup')

    def _clear_bonus(self):
        self._stop_bonus_timer()
        self.round_unlocked = self.death_reset = False
        self.bonus_due, self.bonus_remaining = 0, 0

    def _arm_bonus(self, seconds):
        self.bonus_due = self.host.timer_getWallTime() + seconds
        self.bonus_timer = self.bf2.Timer(self._expire_bonus, seconds, False, self.bonus_serial)

    def _expire_bonus(self, serial):
        if self.bonus_serial != serial or not self.enabled or not self.playing:
            return
        try:
            self._replace_bonus({}, None)
        except Exception:
            self._error('expire_grant')

    def _replace_bonus(self, result, cls):
        for key in result:
            if key not in ('all', 'slots', 'equipment', 'class_all', 'seconds', 'reset_on_death'):
                raise ValueError('unknown grant option')
        for key in ('all', 'class_all', 'reset_on_death'):
            if type(result.get(key, False)) is not bool:
                raise ValueError('grant flag must be bool')
        seconds = result.get('seconds', 0)
        if not _integer(seconds, 0, 86400):
            raise ValueError('grant duration must be 0..86400')
        slots, names = result.get('slots', ()), result.get('equipment', ())
        if type(slots) not in (tuple, list) or type(names) not in (tuple, list) or len(names) > 32:
            raise ValueError('invalid grant lists')
        mask, classes = 0, 0
        for slot in slots:
            if not _integer(slot, 1, 8):
                raise ValueError('invalid grant slot')
            mask |= 1 << (slot-1)
        for name in names:
            if not _safe_name(name):
                raise ValueError('invalid grant equipment')
        if result.get('all'):
            mask = 255
        if result.get('class_all'):
            if cls is None:
                raise ValueError('class_all requires a matched kit')
            classes = 1 << cls
        death_reset = result.get('reset_on_death', False)
        keep_round = self.round_scope and result.get('all', False) and not seconds and not death_reset
        if keep_round and self.round_unlocked:
            return
        self._clear_bonus()
        if not (mask or classes or names):
            seconds, death_reset = 0, False
        self._grant_time(seconds)
        if not self.bridge.loadout_grant(self.epoch, self.unlock_team, mask, classes, ','.join(names)):
            raise ValueError('native grant rejected')
        self.round_unlocked = keep_round
        self.death_reset = death_reset
        if seconds:
            self._arm_bonus(seconds)

    def _error(self, code):
        self.failed = True
        self.serial += 1
        self.progress = {}
        self.traveler_kills = 0
        try:
            self._cancel_traveler_timers()
        except Exception:
            self._log_error('timer_cleanup')
        # Errors do not disable the native gate. Enabled+Error locks level > 0.
        try:
            self.bridge.fail(self.epoch, code)
        except Exception:
            self._diagnostic_failure('report_failure')
        self._log_error(code)

    def _reset(self, reason):
        self.serial += 1
        self._cancel_traveler_timers()
        self.total_kills, self.team_kills, self.streak = 0, {}, 0
        self.by_weapon, self.by_class = {}, {}
        self.seq = 0
        self.source_skips = {}
        self.failed = not (self.accept is not None and self.level is not None)
        self.owner = None
        self.unlock_team = None
        self.victims = {}
        self.progress = {}
        self.traveler_kills = 0
        if not self.failed:
            _feedback(self.bridge, self.rule_mode, -1)
        serial = self.serial
        snapshot = self.bridge.reset(reason)
        if serial != self.serial:
            return
        _native_snapshot(snapshot)
        self.epoch = snapshot['epoch']
        if snapshot['enabled'] is False:
            self.deactivate()

    def deactivate(self):
        self.enabled = False
        self.playing = False
        self.serial += 1
        self.progress = {}
        self.traveler_kills = 0
        try:
            self._cancel_traveler_timers()
        except Exception:
            self._error('timer_cleanup')

    def _cancel_traveler_timers(self):
        self._clear_bonus()
        timers = self.traveler_timers
        self.traveler_timers = {}
        error = None
        for ticket, entry in timers.items():
            timer, data = entry
            try:
                try:
                    timer.destroy()
                finally:
                    self._cancel_traveler_ticket(data[1], ticket)
            except Exception:
                if error is None:
                    import sys
                    error = sys.exc_info()[1]
        if error is not None:
            raise error

    def _cancel_traveler_ticket(self, epoch, ticket):
        result = self.bridge.traveler_cancel(epoch, ticket)
        if type(result) is not bool:
            raise ValueError('traveler cancellation must return bool')

    def _cancel_traveler_life(self, player):
        if (self.rule_mode == 'traveler' and player is not None and
                self.owner is not None and player.index == self.owner[0]):
            self.traveler_life += 1
            self._cancel_traveler_timers()

    def onGameStatusChanged(self, status):
        if not self.enabled:
            return
        states = self.bf2.GameStatus
        if status == states.Paused:
            if not self.playing:
                return
            self.paused, self.playing = True, False
            if self.bonus_timer is not None:
                try:
                    remaining = self.bonus_due - self.host.timer_getWallTime()
                    if remaining <= 0:
                        self._replace_bonus({}, None)
                    else:
                        self._stop_bonus_timer()
                        self.bonus_remaining = remaining
                        self._grant_time(remaining)
                except Exception:
                    self._error('pause_grant')
            return
        if status == states.Playing:
            self.playing, self.paused = True, False
            if self.bonus_remaining:
                remaining, self.bonus_remaining = self.bonus_remaining, 0
                try:
                    self._grant_time(remaining)
                    self._arm_bonus(remaining)
                except Exception:
                    self._error('resume_grant')
            return
        self.playing = False
        self.paused = False
        try:
            self._reset('status_' + str(status))
        except Exception:
            self._error('round_status')

    def onReset(self, data):
        if self.enabled:
            try:
                self._reset('reset')
            except Exception:
                self._error('round_reset')

    def _local_human(self, player):
        return (player is not None and player.isValid() and
                not player.isAIPlayer() and not player.isRemote())

    def onPlayerConnect(self, player):
        if not self.enabled or player is None:
            return
        try:
            index = player.index
            if not _integer(index, 0, 255):
                return
            self.connection[index] = self.connection.get(index, 0) + 1
            if index in self.victims:
                del self.victims[index]
            if self._local_human(player):
                self._reset('local_connect')
        except Exception:
            self._error('player_connect')

    def onPlayerDisconnect(self, player):
        if not self.enabled or player is None:
            return
        try:
            index = player.index
            self.connection[index] = self.connection.get(index, 0) + 1
            if index in self.victims:
                del self.victims[index]
            if self.owner is not None and self.owner[0] == index:
                self._reset('local_disconnect')
        except Exception:
            self._error('player_disconnect')

    def _new_life(self, player):
        if not self.enabled or player is None:
            return
        index = player.index
        if _integer(index, 0, 255):
            # At most one count per observed victim life; a revive rearms it.
            self.victims[index] = False
            try:
                self._cancel_traveler_life(player)
            except Exception:
                self._error('traveler_life')

    def onPlayerSpawn(self, player, soldier):
        self._new_life(player)
        self._observe_unlock_player(player)

    def onPlayerRevived(self, player, medic):
        self._new_life(player)
        self._observe_unlock_player(player)

    def _observe_unlock_team(self, team):
        if self.rule_mode != 'unlock' or not _integer(team, 1, 2):
            return
        if self.unlock_team == team:
            return
        # Empty-source match is an explicit scope observation, never a kill.
        # It retires only native unlock state; combined Traveler stays intact.
        self.bridge.match(self.epoch, team, '', '')
        keep_round = self.round_unlocked
        if self.unlock_team is not None:
            self.serial += 1
            self._clear_bonus()
            self.streak = 0
            self.progress = {}
            self.seq = 0
            self.victims = {}
            if self.failed and self.accept is not None and self.level is not None:
                self.failed = False
                _feedback(self.bridge, self.rule_mode, -1)
        self.unlock_team = team
        if keep_round:
            # Team observation clears the native mask. Restore only a permanent
            # round-wide unlock, without inventing a kill or repeating the HUD.
            self._grant_time(-1)
            if not self.bridge.loadout_grant(self.epoch, team, 255, 0, ''):
                raise ValueError('round grant restore rejected')
            self.round_unlocked = True

    def _observe_unlock_player(self, player):
        if not self.enabled or self.rule_mode != 'unlock' or player is None:
            return
        try:
            if not self._local_human(player) or not _integer(player.index, 0, 255):
                return
            owner = (player.index, self.connection.get(player.index, 0))
            if self.owner is None or self.owner != owner:
                return
            self._observe_unlock_team(player.getTeam())
        except Exception:
            self._error('team_scope')

    def onPlayerChangeTeams(self, player, human_has_spawned):
        self._observe_unlock_player(player)

    def _killed_life(self, victim):
        if self.enabled:
            try:
                if self.rule_mode == 'unlock' and self.owner and victim is not None and victim.index == self.owner[0]:
                    self.streak = 0
                    if self.death_reset:
                        self._replace_bonus({}, None)
                self._cancel_traveler_life(victim)
            except Exception:
                self._error('traveler_life')
                return False
        return True

    def onPlayerKilled(self, victim, attacker, weapon, assists, object):
        if not self._killed_life(victim):
            return
        if not self.enabled or not self.playing or self.busy:
            return
        self.busy = True
        serial, epoch = self.serial, self.epoch
        try:
            try:
                context = _capture_kill(victim, attacker, weapon,
                                        self.rule_mode == 'unlock', self.rule_mode == 'traveler')
                if serial == self.serial and epoch == self.epoch:
                    self._count_snapshot(context)
            except Exception:
                if serial == self.serial and epoch == self.epoch:
                    self._error('kill_capture')
                else:
                    self._log_error('stale_kill_capture')
        finally:
            self.busy = False

    def _on_kill_snapshot(self, context):
        if not self.enabled or not self.playing or self.busy:
            return
        self.busy = True
        try:
            self._count_snapshot(context)
        finally:
            self.busy = False

    def _count_snapshot(self, context):
        if context is None:
            return
        if self.rule_mode == 'traveler':
            self._count_traveler_kill(context)
        else:
            self._count_kill(context)

    def _count_kill(self, context):
        serial = self.serial
        epoch = self.epoch
        try:
            attacker_index, victim_index = context['attacker_index'], context['victim_index']
            team, victim_team = context['team'], context['victim_team']
            kit_name, weapon_name = context['kit'], context['weapon']
            if not self.round_scope:
                if not context['weapon_present']:
                    self._source_skip('missing_event_weapon')
                    return
                if context['kit_error'] is not None:
                    raise context['kit_error']
                if not context['kit_present']:
                    return
                if context['source_skip']:
                    self._source_skip(context['source_skip'])
                    return
                if not _safe_name(kit_name) or not _safe_name(weapon_name):
                    self._source_skip('invalid_source_name')
                    return
            snapshot = self.bridge.snapshot()
            if serial != self.serial or epoch != self.epoch:
                return
            _native_snapshot(snapshot)
            if snapshot['enabled'] is False:
                self.deactivate()
                return
            if snapshot['epoch'] != self.epoch:
                self._reset('reset')
                serial, epoch = self.serial, self.epoch
            if self.failed or not self.enabled:
                return
            owner = (attacker_index, self.connection.get(attacker_index, 0))
            if self.owner is not None and self.owner != owner:
                return
            self._observe_unlock_team(team)
            serial = self.serial
            if self.victims.get(victim_index, False):
                return
            if self.round_scope:
                metadata = dict(epoch=epoch, class_index=None, slot=0, levels=[0], is_primary=False)
            else:
                metadata = self.bridge.match(epoch, team, kit_name, weapon_name)
            if serial != self.serial or epoch != self.epoch:
                return
            if metadata is None:
                self._source_skip('unmatched_or_ambiguous_slot')
                return
            if type(metadata) is not dict or metadata.get('epoch') != epoch:
                raise ValueError('stale or invalid native match')
            class_index, levels = metadata.get('class_index'), metadata.get('levels')
            if (not self.round_scope and not _integer(class_index, 0, 6)) or type(levels) not in (list, tuple) or not 1 <= len(levels) <= 65:
                raise ValueError('invalid native class or levels')
            levels = tuple(levels)
            last = -1
            for item in levels:
                if not _integer(item, 0, 64) or item <= last:
                    raise ValueError('native levels must be sorted and unique')
                last = item
            if levels[0] != 0:
                raise ValueError('native levels must begin at zero')
            slot = metadata.get('slot')
            if (not self.round_scope and not _integer(slot, 1, 8)) or metadata.get('is_primary') is not (slot == 3):
                raise ValueError('invalid native source slot')
            self.owner = owner
            self.victims[victim_index] = True
            key = (team, slot)
            prior = self.progress.get(key, (0, 0))
            # Store an ordinal shared step, and project it into this Kit's
            # actual (possibly sparse) level values before invoking a rule.
            old = (prior[0], levels[min(prior[1], len(levels) - 1)])
            event = {'is_enemy': True, 'is_primary': slot == 3, 'slot': slot, 'team': team,
                     'class_index': class_index, 'victim_team': victim_team,
                     'attacker_index': attacker_index, 'victim_index': victim_index,
                     'kit': kit_name, 'weapon': weapon_name, 'round_epoch': epoch}
            accepted = self.accept(event)
            if serial != self.serial or epoch != self.epoch:
                return
            if type(accepted) is not bool:
                raise ValueError('accept_kill must return bool')
            if not accepted:
                return
            kills = old[0] + 1
            progress = {'kills': kills, 'kills_per_level': self.kills_per_level,
                        'team': team, 'class_index': class_index, 'slot': slot, 'levels': levels,
                        'current_level': old[1], 'round_epoch': epoch}
            weapon = ''
            if _safe_name(weapon_name):
                weapon = weapon_name.lower()
            self.total_kills += 1
            self.streak += 1
            self.team_kills[team] = self.team_kills.get(team, 0) + 1
            if class_index is not None:
                self.by_class[(team, class_index)] = self.by_class.get((team, class_index), 0) + 1
            if weapon:
                self.by_weapon[weapon] = self.by_weapon.get(weapon, 0) + 1
            progress.update({'total_kills': self.total_kills, 'team_kills': self.team_kills[team],
                             'streak': self.streak, 'weapon': weapon_name, 'weapon_kills': self.by_weapon.get(weapon, 0),
                             'class_kills': self.by_class.get((team, class_index), 0)})
            level = self.level(progress)
            if serial != self.serial or epoch != self.epoch:
                return
            if type(level) is dict:
                self._replace_bonus(level, class_index)
                level = old[1]
            if self.round_scope:
                if not _integer(level, 0, 0):
                    raise ValueError('round rules must return a grant or zero')
                self.progress[key] = (kills, 0)
                return
            if not _integer(level, 0, 64) or level not in levels or level < old[1]:
                raise ValueError('unlock_level must return an existing nondecreasing native level')
            # Retail 2.3 has list.index but no tuple.index. Keep the callback's
            # tuple immutable and finish the sparse-level mapping before publish.
            step = max(prior[1], list(levels).index(level))
            seq = self.seq + 1
            if not self.bridge.publish(epoch, seq, team, class_index, slot, kills, level):
                raise ValueError('native publish was not acknowledged')
            if serial != self.serial or epoch != self.epoch:
                return
            self.seq = seq
            self.progress[key] = (kills, step)
        except Exception:
            if serial == self.serial and epoch == self.epoch:
                self._error('kill_callback')
            else:
                self._log_error('stale_kill_callback')

    def _count_traveler_kill(self, context):
        serial, epoch = self.serial, self.epoch
        try:
            attacker = context['attacker']
            attacker_index, victim_index = context['attacker_index'], context['victim_index']
            team, victim_team = context['team'], context['victim_team']
            kit_name, weapon_name = context['kit'], context['weapon']
            if context['kit_error'] is not None:
                raise context['kit_error']
            if context['kit_present'] and not _safe_name(kit_name):
                return
            if context['weapon_error'] is not None:
                raise context['weapon_error']
            if context['weapon_present'] and not _safe_name(weapon_name):
                return
            snapshot = self.bridge.snapshot()
            if serial != self.serial or epoch != self.epoch:
                return
            _native_snapshot(snapshot)
            if snapshot['enabled'] is False:
                self.deactivate()
                return
            if snapshot['epoch'] != self.epoch:
                self._reset('reset')
                serial, epoch = self.serial, self.epoch
            if self.failed or not self.enabled:
                return
            owner = (attacker_index, self.connection.get(attacker_index, 0))
            if self.owner is not None and self.owner != owner:
                return
            if self.victims.get(victim_index, False):
                return
            metadata = self.bridge.traveler_context(epoch, team, kit_name)
            if serial != self.serial or epoch != self.epoch:
                return
            class_index = None
            if metadata is not None:
                if (type(metadata) is not dict or metadata.get('epoch') != epoch or
                        not _integer(metadata.get('class_index'), 0, 6)):
                    raise ValueError('invalid native traveler context')
                class_index = metadata['class_index']
            self.owner = owner
            self.victims[victim_index] = True
            event = {'is_enemy': True, 'team': team, 'victim_team': victim_team,
                     'class_index': class_index, 'attacker_index': attacker_index,
                     'victim_index': victim_index, 'kit': kit_name,
                     'weapon': weapon_name, 'round_epoch': epoch}
            accepted = self.accept(event)
            if serial != self.serial or epoch != self.epoch:
                return
            if type(accepted) is not bool:
                raise ValueError('accept_kill must return bool')
            if not accepted:
                return
            kills = self.traveler_kills + 1
            progress = {'kills': kills, 'kills_per_level': self.kills_per_level,
                        'team': team, 'class_index': class_index, 'round_epoch': epoch}
            trigger = self.level(progress)
            if serial != self.serial or epoch != self.epoch:
                return
            if type(trigger) is not bool:
                raise ValueError('traveler_trigger must return bool')
            seq = self.seq + 1
            result = self.bridge.traveler_event(epoch, seq, team, kills, trigger)
            if serial != self.serial or epoch != self.epoch:
                return
            if (type(result) is not dict or type(result.get('accepted')) is not bool or
                    not _integer(result.get('ticket'), 0, 0x7fffffff)):
                raise ValueError('invalid native traveler acknowledgement')
            ticket = result['ticket']
            if ticket and (not result['accepted'] or not trigger):
                raise ValueError('native traveler ticket without accepted trigger')
            if not result['accepted']:
                self._traveler_diagnostic('trigger epoch=%d seq=%d kills=%d accepted=False ticket=%d' %
                                          (epoch, seq, kills, ticket))
                return
            self.seq = seq
            self.traveler_kills = kills
            if ticket:
                if ticket in self.traveler_timers:
                    raise ValueError('duplicate pending traveler ticket')
                data = (serial, epoch, owner, ticket, attacker, self.traveler_life)
                timer = self.bf2.Timer(self._commit_traveler, 0.51, False, data)
                if (serial != self.serial or epoch != self.epoch or
                        data[5] != self.traveler_life):
                    try:
                        timer.destroy()
                    finally:
                        self._cancel_traveler_ticket(epoch, ticket)
                    return
                self.traveler_timers[ticket] = (timer, data)
            if trigger:
                self._traveler_diagnostic('trigger epoch=%d seq=%d kills=%d accepted=True ticket=%d' %
                                          (epoch, seq, kills, ticket))
        except Exception:
            if serial == self.serial and epoch == self.epoch:
                self._error('traveler_kill')
            else:
                self._log_error('stale_traveler_kill')

    def _commit_traveler(self, data):
        serial, epoch, owner, ticket, player, life = data
        pending = self.traveler_timers.get(ticket)
        if pending is None or pending[1] is not data:
            return False
        del self.traveler_timers[ticket]
        try:
            pending[0].destroy()
            if (serial != self.serial or epoch != self.epoch or not self.enabled or
                    self.failed or not self.playing or self.owner != owner or
                    life != self.traveler_life or
                    not self._local_human(player) or
                    (player.index, self.connection.get(player.index, 0)) != owner):
                self._cancel_traveler_ticket(epoch, ticket)
                self._traveler_diagnostic('cancel stale_callback epoch=%d ticket=%d playing=%s' %
                                          (epoch, ticket, self.playing))
                return False
            acknowledged = self.bridge.traveler_commit(epoch, ticket)
            if type(acknowledged) is not bool:
                raise ValueError('traveler commit must return bool')
            if serial != self.serial or epoch != self.epoch:
                return False
            self._traveler_diagnostic('commit epoch=%d ticket=%d applied=%s' %
                                      (epoch, ticket, acknowledged))
            return acknowledged
        except Exception:
            try:
                self._cancel_traveler_ticket(epoch, ticket)
            except Exception:
                self._log_error('ticket_cleanup')
            if serial == self.serial and epoch == self.epoch:
                self._error('traveler_commit')
            else:
                self._log_error('stale_traveler_commit')
            return False


class _RuleBridge:
    def __init__(self, manager, rule_mode):
        self.manager, self.rule_mode = manager, rule_mode
        self.kind = 0
        if rule_mode == 'traveler':
            self.kind = 1

    def snapshot(self):
        result = self.manager.bridge.snapshot()
        if (type(result) is not dict or type(result.get('enabled')) is not bool or
                not _integer(result.get('rule_kind'), 0, 2)):
            raise ValueError('invalid native rule-manager snapshot')
        snapshot = result.copy()
        snapshot['enabled'] = result['enabled'] and result['rule_kind'] in (self.kind, 2)
        return snapshot

    def reset(self, reason):
        # The manager alone resets the shared native epoch. Runner resets only
        # retire their own Python counters/timers and borrow its current state.
        return self.snapshot()

    def fail(self, epoch, code):
        return self.manager.bridge.fail(epoch, code, self.kind)

    def __getattr__(self, name):
        return getattr(self.manager.bridge, name)


class LoadoutAccess(Runner):
    """One round, independent of weapon progression and Traveler tickets."""

    def __init__(self, host, bf2, bridge, config):
        self.host, self.bf2, self.bridge = host, bf2, bridge
        self.display = config.get('access_display', 0)
        self.duration = config.get('access_duration_ms', 4000) / 1000.0
        self.minutes, self.target = config['access_minutes'], config['access_kills']
        self.timer, self.serial, self.playing = None, 0, False
        self.diagnostic_failures = 0
        self.reset()
        namespace = {}
        marker = '# bf2oe:notice=off'
        self.silent = _starts_with_marker(config['script'], marker)
        eval(_compile_source(config['script'], 'access'), namespace, namespace)
        self.allow = namespace['allow_loadout']

    def stop(self):
        self.serial += 1
        timer, self.timer = self.timer, None
        if timer is not None:
            try:
                timer.destroy()
            except Exception:
                self._diagnostic_failure('access_timer_cleanup')

    def reset(self):
        self.stop()
        self.elapsed, self.started, self.opened = 0.0, None, None
        self.kills, self.victims, self.failed = 0, {}, False
        self.finished = False
        _feedback(self.bridge, 'access', -1, 0, self.minutes * 60, 0, self.target, self.display)
        self.bridge.loadout_access(0)

    def seconds(self):
        return self.elapsed + max(0.0, self.host.timer_getWallTime() - self.started)

    def update(self, serial):
        if serial != self.serial or self.started is None or self.failed:
            return
        try:
            seconds = self.seconds()
            if self.opened is not None:
                if seconds - self.opened >= self.duration:
                    self.finish()
                return
            allowed = self.allow({'seconds': int(seconds), 'minutes': self.minutes,
                                  'kills': self.kills, 'kills_per_level': self.target})
            if serial != self.serial:
                return
            if type(allowed) is not bool:
                raise ValueError('allow_loadout must return bool')
            if not allowed and self.display:
                _feedback(self.bridge, 'access', -1, int(seconds), self.minutes * 60, self.kills, self.target, self.display)
            if allowed:
                self.opened = seconds
                if self.silent:
                    self.finish()
                else:
                    self.bridge.loadout_access(2)
        except Exception:
            self.failed = True
            self.stop()
            self._log_error('allow_loadout')

    def finish(self):
        self.bridge.loadout_access(1)
        self.finished = True
        self.stop()

    rule_mode = 'access'

    def event(self, method, args):
        if method == 'onGameStatusChanged':
            status, states = args[0], self.bf2.GameStatus
            self.playing = status == states.Playing
            if status == states.Playing:
                if self.started is None and not self.failed and not self.finished:
                    self.started = self.host.timer_getWallTime()
                    self.timer = self.bf2.Timer(self.update, 1.0, False, self.serial)
                    self.timer.setRecurring(1.0)
                    self.update(self.serial)
            elif status == states.Paused:
                if self.started is not None:
                    self.elapsed = self.seconds()
                    self.started = None
                    self.stop()
                    # A pause can race the last 1 Hz tick. Hide an elapsed
                    # banner now rather than leave state 2 latched forever.
                    if not self.finished and self.opened is not None and self.elapsed - self.opened >= self.duration:
                        self.finish()
            else:
                self.reset()
        elif method == 'onReset':
            self.playing = False
            self.reset()
        elif method in ('onPlayerSpawn', 'onPlayerRevived', 'onPlayerConnect', 'onPlayerDisconnect'):
            player = args[0]
            if player is not None:
                self.victims.pop(player.index, None)
                if method in ('onPlayerDisconnect', 'onPlayerConnect') and not player.isRemote() and not player.isAIPlayer():
                    self.reset()
                    if method == 'onPlayerConnect' and self.playing:
                        self.event('onGameStatusChanged', (self.bf2.GameStatus.Playing,))
        elif method == 'kill' and self.started is not None and self.opened is None:
            context = args[0]
            if context and context['victim_index'] not in self.victims:
                self.victims[context['victim_index']] = True
                self.kills += 1
                self.update(self.serial)


class Manager:
    def access_event(self, method, args):
        if self.access is not None:
            try:
                self.access.event(method, args)
            except Exception:
                self.access.failed = True
                self.access.stop()
                self.access._log_error('access_event')

    def __init__(self, host_api, bf2_api, bridge, config, prepared=None):
        if prepared is None:
            prepared = prepare(config, bridge)
        self.host, self.bf2, self.bridge = host_api, bf2_api, bridge
        self.enabled = prepared['enabled']
        self.runners = []
        self.serial, self.epoch, self.resetting = 0, 0, False
        self.capturing = False
        self.access = None
        if 'access_minutes' in config:
            try:
                self.access = LoadoutAccess(host_api, bf2_api, bridge, config)
            except Exception:
                import sys
                error = sys.exc_info()[1]
                _feedback(bridge, 'access', max(0, (getattr(error, 'lineno', 1) or 1) - 1))
                try:
                    host_api.log('BF2OE loadout access error: ' + repr(sys.exc_info()[1]))
                except Exception:
                    pass
        if not self.enabled:
            return
        self._native_reset('install')
        for mode, threshold, source, code, error in prepared['rules']:
            self.runners.append(Runner(host_api, bf2_api, _RuleBridge(self, mode),
                                       True, threshold, source, mode, (code, error)))

    def _native_reset(self, reason):
        if self.resetting:
            return False
        self.resetting = True
        self.serial += 1
        try:
            snapshot = self.bridge.reset(reason)
            _native_snapshot(snapshot)
            self.epoch = snapshot['epoch']
            return True
        finally:
            self.resetting = False

    def _sync_epoch(self):
        snapshot = self.bridge.snapshot()
        _native_snapshot(snapshot)
        if snapshot['enabled'] is False:
            self.deactivate()
            return
        if snapshot['epoch'] != self.epoch:
            self.serial += 1
            self.epoch = snapshot['epoch']
            for runner in self.runners:
                runner._reset('reset')

    def _forward(self, method, args):
        serial = self.serial
        for runner in self.runners:
            getattr(runner, method)(*args)
            if self.serial != serial:
                break
            if method == '_on_kill_snapshot':
                self._sync_epoch()
                if self.serial != serial:
                    break

    def _reset_event(self, reason, method, args):
        if self._native_reset(reason):
            self._forward(method, args)
            for runner in self.runners:
                if runner.enabled and runner.epoch != self.epoch:
                    runner._reset(reason)

    def deactivate(self):
        self.enabled = False
        self.serial += 1
        if self.access is not None:
            self.access.stop()
            self.access = None
        for runner in self.runners:
            runner.deactivate()

    def onGameStatusChanged(self, status):
        if not self.enabled:
            return
        if status not in (self.bf2.GameStatus.Playing, self.bf2.GameStatus.Paused):
            self._reset_event('status_' + str(status), 'onGameStatusChanged', (status,))
        else:
            self._forward('onGameStatusChanged', (status,))

    def onReset(self, data):
        if self.enabled:
            self._reset_event('reset', 'onReset', (data,))

    def onPlayerConnect(self, player):
        if not self.enabled:
            return
        if player is not None and player.isValid() and not player.isAIPlayer() and not player.isRemote():
            self._reset_event('local_connect', 'onPlayerConnect', (player,))
        else:
            self._forward('onPlayerConnect', (player,))

    def onPlayerDisconnect(self, player):
        if not self.enabled:
            return
        local = False
        for runner in self.runners:
            if player is not None and runner.owner is not None and runner.owner[0] == player.index:
                local = True
        if local:
            self._reset_event('local_disconnect', 'onPlayerDisconnect', (player,))
        else:
            self._forward('onPlayerDisconnect', (player,))

    def onPlayerSpawn(self, player, soldier):
        if self.enabled:
            self._forward('onPlayerSpawn', (player, soldier))

    def onPlayerRevived(self, player, medic):
        if self.enabled:
            self._forward('onPlayerRevived', (player, medic))

    def onPlayerChangeTeams(self, player, human_has_spawned):
        if self.enabled:
            self._forward('onPlayerChangeTeams', (player, human_has_spawned))

    def onPlayerKilled(self, victim, attacker, weapon, assists, object):
        if not self.enabled:
            if self.access is not None:
                try:
                    self.access_event('kill', (_capture_kill(victim, attacker, None, False, False),))
                except Exception:
                    self.access._log_error('access_kill')
            return
        try:
            self._sync_epoch()
            if not self.enabled:
                return
            serial, epoch = self.serial, self.epoch
            # Death cancellation must not depend on valid attacker/source data.
            for runner in self.runners:
                runner._killed_life(victim)
            if self.capturing:
                return
            modes = [r.rule_mode for r in self.runners
                     if r.enabled and r.playing and not r.busy]
            if not modes and self.access is None:
                return
            self.capturing = True
            try:
                context = _capture_kill(victim, attacker, weapon,
                                        'unlock' in modes, 'traveler' in modes)
            finally:
                self.capturing = False
            self._sync_epoch()
            if serial == self.serial and epoch == self.epoch and self.enabled:
                self.access_event('kill', (context,))
                self._forward('_on_kill_snapshot', (context,))
        except Exception:
            for runner in self.runners:
                runner._error('manager_event')


_runner = None
_registered_host = None


def _dispatch(method, args):
    if _runner is not None:
        if isinstance(_runner, Manager) and method != 'onPlayerKilled':
            _runner.access_event(method, args)
        return getattr(_runner, method)(*args)


def _status(status):
    return _dispatch('onGameStatusChanged', (status,))


def _reset(data):
    return _dispatch('onReset', (data,))


def _connect(player):
    return _dispatch('onPlayerConnect', (player,))


def _disconnect(player):
    return _dispatch('onPlayerDisconnect', (player,))


def _spawn(player, soldier):
    return _dispatch('onPlayerSpawn', (player, soldier))


def _revive(player, medic):
    return _dispatch('onPlayerRevived', (player, medic))


def _killed(victim, attacker, weapon, assists, object):
    return _dispatch('onPlayerKilled', (victim, attacker, weapon, assists, object))

def _team_changed(player, human_has_spawned):
    return _dispatch('onPlayerChangeTeams', (player, human_has_spawned))


def install(config, bridge, host_api=None, bf2_api=None, prepared=None):
    """Called by the verified native bootstrap, never by import alone.

    Traveler additionally uses traveler_context/event/commit and bf2.Timer.
    No dynamic Console.run response fields are assumed by this module.
    """
    global _runner, _registered_host
    if host_api is None:
        import host
        host_api = host
    if bf2_api is None:
        import bf2
        bf2_api = bf2
    if _registered_host is not None and _registered_host is not host_api:
        raise ValueError('cannot replace the registered BF2 host')
    if prepared is None:
        prepared = prepare(config, bridge)
    if _runner is not None:
        _runner.deactivate()
    for mode in ('unlock', 'traveler', 'access'):
        _feedback(bridge, mode, -1)
    if prepared['manager']:
        _runner = Manager(host_api, bf2_api, bridge, config, prepared)
    elif prepared['enabled']:
        mode, threshold, source, code, error = prepared['rules'][0]
        _runner = Runner(host_api, bf2_api, bridge, True, threshold, source,
                         mode, (code, error))
    else:
        _runner = Runner(host_api, bf2_api, bridge, False)
    if (_runner.enabled or getattr(_runner, 'access', None) is not None) and _registered_host is None:
        # Register once. always_call=1 is for life/reset events outside Playing;
        # it is not a persistence or ownership flag.
        host_api.registerGameStatusHandler(_status)
        for event, handler in [('Reset', _reset), ('PlayerConnect', _connect),
                               ('PlayerDisconnect', _disconnect), ('PlayerSpawn', _spawn),
                               ('PlayerRevived', _revive), ('PlayerChangeTeams', _team_changed)]:
            host_api.registerHandler(event, handler, 1)
        host_api.registerHandler('PlayerKilled', _killed)
        _registered_host = host_api
    return _runner
