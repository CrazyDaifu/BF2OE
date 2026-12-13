"""Pre-hold context admission under existing native hold/packet capacities."""

LOCAL_MAX_ASYNC_MAPS = 4
CLUSTER_MAX_ASYNC_MAPS = 8


def select_mapping_prefix(maps, limit=LOCAL_MAX_ASYNC_MAPS):
    """Keep the first supported mappings and label the rest for native fallback."""
    if type(limit) is not int or limit < 0:
        raise ValueError('map support limit')
    items = list(maps.items())
    selected = dict(items[:limit])
    excluded = {key: 'worker_map_limit' for key, _ in items[limit:]}
    return selected, excluded


def cluster_required_word_upper_bound(counts):
    """Bound every cluster mailbox check, including fixed request identities.

    The per-request read set can cover each map row and each enabled-overlay
    entry. The fixed fields contribute at most nineteen distinct typed checks.
    """
    clusters = counts['clusters']
    portals = counts['portals']
    weights = counts['weights']
    if any(type(value) is not int or value < 0 for value in (clusters, portals, weights)):
        raise ValueError('cluster support counts')
    return 19 + 3 * clusters + 5 * portals + weights


def cluster_map_fallback_reason(entry, payload):
    counts = entry['counts']
    clusters = counts['clusters']
    if type(clusters) is not int or not 1 <= clusters <= payload.OVERLAY_MAX:
        return 'cluster_overlay_capacity'
    words = cluster_required_word_upper_bound(counts)
    if words > payload.MAX_CHECKS:
        return 'validation_word_upper_bound'
    # Each typed check can require its own 8-byte span header plus one word.
    # This intentionally overestimates contiguous streams so every admitted
    # request is guaranteed to fit the existing fixed validation region.
    if words * 12 > payload.CHECK_BYTES:
        return 'validation_byte_upper_bound'
    return None


def select_cluster_snapshot_maps(entries, payload, limit=CLUSTER_MAX_ASYNC_MAPS):
    """Select maps that are safe for the fixed native payload and worker cap."""
    if type(limit) is not int or limit < 0:
        raise ValueError('map support limit')
    selected = []
    fallbacks = {}
    seen = set()
    for index, entry in enumerate(entries):
        key = (entry['graph'], entry['selector'] & 0xFFFF)
        if key in seen:
            raise ValueError('duplicate cluster map support identity')
        seen.add(key)
        reason = cluster_map_fallback_reason(entry, payload)
        if reason is None and len(selected) >= limit:
            reason = 'worker_map_limit'
        if reason is None:
            selected.append(entry)
        else:
            fallbacks[key] = dict(reason=reason, snapshot_index=index)
    return selected, fallbacks


def local_allowlist_entry(entry):
    """Return the exact local native hold identity for one prepared map."""
    return (entry['tree'], entry['cost_object'], entry['counts']['polygons'],
            entry['polygon_array'], entry['neighbor_array'])
