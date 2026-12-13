"""Experimental fixed smoke bounds from authored particle descriptions.

This is a calibrated heuristic, NOT a physical particle simulation or a
measurement of visible smoke. Half extents use local BF2 game length units.
"""
import math

BASE_SIZE = 8.0
BASE_RADIUS = (0.2, 0.2, 0.2)
BASE_HALF_EXTENTS = (6.5, 6.75, 6.5)
MAX_HALF_EXTENT = 100.0  # mesh writer format limit, not a gameplay guarantee


def _number(value):
    try:
        result = float(value)
    except (TypeError, ValueError):
        return None
    return result if math.isfinite(result) else None


def _vector(value, *, default=None):
    if value is None:
        return default
    if not isinstance(value, str):
        return None
    parts = value.split('/')
    if len(parts) != 3:
        return None
    values = tuple(_number(part.strip()) for part in parts)
    return None if any(v is None for v in values) else values


def _standard_emission_radius(radius, rotation):
    # B420 setRotation applies these row-vector transforms to the child.
    # Standard emitters scale local unit directions by their three radii.
    yaw, pitch, roll = (math.radians(angle) for angle in rotation)
    cy, sy = math.cos(yaw), math.sin(yaw)
    cp, sp = math.cos(pitch), math.sin(pitch)
    cr, sr = math.cos(roll), math.sin(roll)
    axes = ((cr*cy + sr*sp*sy, sr*cp, -cr*sy + sr*sp*cy),
            (-sr*cy + cr*sp*sy, cr*cp, sr*sy + cr*sp*cy),
            (cp*sy, -sp, cp*cy))
    # Project the authored ellipsoid; the empirical particle-size envelope stays put.
    return tuple(math.hypot(*(component * extent for component, extent in zip(axis, radius)))
                 for axis in zip(*axes))


def _properties(definition):
    result = {}
    duplicates = []
    for item in definition.get('parameters', []):
        key = str(item.get('name', '')).casefold()
        if key in result:
            duplicates.append(key)
        result[key] = item.get('value')
    return result, duplicates


def estimate_effect(effect, *, center_on_layers=True):
    """Return a JSON-safe *candidate* and all known limitations.

    Input is one effect from effect_ranges.report(). Output has status,
    half_extents, center, selected_layers, ignored_layers, warnings, method. An
    unknown result is never silently replaced with the R2 dimensions.
    """
    result = {
        'effect': effect.get('effect'), 'path': effect.get('path'),
        'status': 'unknown', 'half_extents': None, 'center': None, 'selected_layers': [],
        'ignored_layers': [], 'warnings': [],
        'method': 'R2 particle-size ratio with emission padding; selected layer bounds in effect-local coordinates',
        'calibration': 'BF2 hand smoke R2 blocks the tested bot; not an optical-bound measurement',
    }
    warnings = set()
    candidates = []
    for child in effect.get('children', []):
        name = str(child.get('name', ''))
        if child.get('definition_types') == ['sound']:
            continue
        defs = child.get('definitions', [])
        if not defs:
            center_on_layers = False
            if not name.casefold().startswith('s_'):
                warnings.add('unresolved_child_may_be_nested_or_external:' + name)
            continue
        if len(defs) != 1:
            center_on_layers = False
            warnings.add('ambiguous_child_definition:' + name)
            continue
        definition = defs[0]
        if definition.get('type', '').casefold() != 'spriteparticlesystem':
            center_on_layers = False
            warnings.add('unsupported_child_type:' + name)
            continue
        props, duplicates = _properties(definition)
        if duplicates:
            warnings.add('duplicate_parameter:' + name + ':' + ','.join(sorted(set(duplicates))))
            center_on_layers = False
        size = _number(props.get('particlemaxsize'))
        ttl = _number(props.get('timetolive'))
        radius = _vector(props.get('emitradius'))
        pos = _vector(child.get('position'), default=(0.0, 0.0, 0.0))
        if size is None or size <= 0 or ttl is None or ttl <= 0 or radius is None or pos is None or any(x < 0 for x in radius):
            center_on_layers = False
            warnings.add('missing_or_invalid_size_lifetime_radius_or_position:' + name)
            continue
        rotation = _vector(child.get('rotation'), default=(0.0, 0.0, 0.0))
        if rotation is None:
            center_on_layers = False
            warnings.add('child_rotation_not_modeled:' + name)
        if str(props.get('emittertype', 'standard')).strip().casefold() != 'standard':
            center_on_layers = False
            warnings.add('emitter_shape_not_modeled:' + name)
        for key, warning in [('islooping', 'looping_lifetime_not_modeled'),
                             ('windaffectionfactor', 'wind_not_modeled'),
                             ('randomsize', 'random_size_not_modeled'),
                             ('randomspeed', 'random_speed_not_modeled'),
                             ('randomtimetolive', 'random_lifetime_not_modeled')]:
            value = _number(props.get(key))
            if value is None:
                warnings.add('unknown_' + key + ':' + name)
            elif value != 0:
                warnings.add(warning + ':' + name)
        if _number(props.get('emitspeed')) not in (None, 0):
            warnings.add('particle_motion_not_modeled:' + name)
        if props.get('islocalsystem') == '0':
            warnings.add('world_particle_drift_not_modeled:' + name)
        if 'sizegraph' not in props:
            warnings.add('missing_size_graph:' + name)
        candidates.append({'name': name, 'source': definition.get('path'), 'size': size,
                           'lifetime': ttl, 'emit_radius': radius, 'offset': pos, 'rotation': rotation})

    if not candidates:
        warnings.add('no_usable_sprite_layers')
        result['warnings'] = sorted(warnings)
        return result

    # Prefer explicit smoke layers over short-lived flash, dust and sound.
    named = [x for x in candidates if 'smoke' in x['name'].casefold()]
    if named:
        for x in candidates:
            if x not in named:
                result['ignored_layers'].append({'name': x['name'], 'reason': 'not smoke-named; may still contribute'})
        candidates = named
    else:
        warnings.add('smoke_layer_inferred_from_effect_name')

    longest = max(x['lifetime'] for x in candidates)
    # The R2 hand smoke has a 0.15-second side burst with size 10, versus
    # the primary 10-second smoke layer with size 8. Avoid treating the burst
    # as a persistent cloud, but leave it visible in the report.
    threshold = max(0.5, longest * 0.25)
    selected = [x for x in candidates if x['lifetime'] >= threshold]
    for layer in candidates:
        if layer not in selected:
            result['ignored_layers'].append({'name': layer['name'], 'reason': 'short-lived layer; threshold ' + str(threshold)})
    if not selected:
        warnings.add('no_long_lived_smoke_layer')
        result['warnings'] = sorted(warnings)
        return result

    # The template writes a signed position in the containing effect's local
    # matrix. Use each layer's endpoints before taking their union. If a
    # relevant child could not be resolved, retain the origin-centered estimate.
    minimum = [math.inf] * 3
    maximum = [-math.inf] * 3
    for layer in selected:
        factor = layer['size'] / BASE_SIZE
        if factor < 0.25 or factor > 4.0:
            warnings.add('large_extrapolation:' + layer['name'])
        emission = layer['emit_radius']
        if layer['rotation'] and any(layer['rotation']):
            if center_on_layers:
                emission = _standard_emission_radius(emission, layer['rotation'])
            else:
                warnings.add('child_rotation_not_modeled:' + layer['name'])
        layer['emit_radius_in_effect'] = [round(x, 4) for x in emission]
        layer_extents = [BASE_HALF_EXTENTS[i] * factor +
                         max(0.0, emission[i] - BASE_RADIUS[i]) for i in range(3)]
        if any(not math.isfinite(x) or x + abs(offset) > MAX_HALF_EXTENT
               for x, offset in zip(layer_extents, layer['offset'])):
            warnings.add('candidate_exceeds_mesh_format_limit:' + layer['name'])
            result['warnings'] = sorted(warnings)
            return result
        layer['half_extents'] = [round(x, 4) for x in layer_extents]
        result['selected_layers'].append(layer)
        for i in range(3):
            minimum[i] = min(minimum[i], layer['offset'][i] - layer_extents[i])
            maximum[i] = max(maximum[i], layer['offset'][i] + layer_extents[i])

    result['status'] = 'estimated'
    if center_on_layers:
        center = [(lo + hi) / 2 for lo, hi in zip(minimum, maximum)]
        extents = [(hi - lo) / 2 for lo, hi in zip(minimum, maximum)]
    else:
        center = [0.0] * 3
        extents = [max(abs(lo), abs(hi)) for lo, hi in zip(minimum, maximum)]
        result['method'] += '; origin-centered envelope retained'
    result['center'] = [round(x, 4) for x in center]
    result['half_extents'] = [round(x, 4) for x in extents]
    warnings.add('estimated_not_measured')
    result['warnings'] = sorted(warnings)
    return result
