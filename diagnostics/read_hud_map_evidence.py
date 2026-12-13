"""Compare recorded HUD Map and companion submissions without inferring ownership."""
import argparse
from collections import Counter, defaultdict
from dataclasses import asdict, dataclass
import json
from pathlib import Path
import struct


TAG = "hud_map_draw_evidence/v1 "
REQUIRED_STAMP = {"rectBits", "viewport", "mapCall", "producerScope", "producerInside"}
OUTCOMES = ("unproven", "native_pending", "corrected_submitted", "correction_failed")
ROLES = {1: "frame", 2: "header", 4: "footer"}
BATCH_CAPACITY = 0x6000


@dataclass(frozen=True)
class Packet:
    generation: int
    quad: int
    first: int
    count: int

    @property
    def end(self):
        return self.first + self.count


@dataclass(frozen=True)
class Sample:
    identity: tuple
    role: str
    ancestors: tuple
    path_end: int
    packet: Packet
    batch_count: int
    map_packet: Packet
    map_call: int
    node: int
    frame: int
    producer: tuple
    producer_inside: bool
    layout_uses_map: bool
    applied_x: str
    outcome: str
    xyz_checked: bool
    final_ticket: bool
    truncated: bool


def uint(value, base=10, bits=32):
    result = int(value, base)
    if not 0 <= result < 1 << bits:
        raise ValueError("integer outside field range")
    return result


def bits_tuple(field, size):
    words = tuple(uint(word, 16) for word in field.split(","))
    if len(words) != size:
        raise ValueError("incorrect coordinate word count")
    return words


def boolean(fields, key):
    if fields[key] not in {"0", "1"}:
        raise ValueError("invalid flag")
    return fields[key] == "1"


def scope_key(field):
    node, frame, serial = field.split(":")
    return uint(node, 16), uint(frame, 16), uint(serial, bits=64)


def read_path(fields):
    path = []
    if fields["ancestors"] != "-":
        for item in fields["ancestors"].split(","):
            scope, branch = item.rsplit(":", 1)
            key, branch = scope_key(scope), uint(branch, 16)
            if not all(key) or not branch or (path and key[2] >= path[-1][0][2]):
                raise ValueError("invalid ancestry order or identity")
            path.append((key, branch))
    end = uint(fields["pathEnd"])
    if uint(fields["pathCount"]) != len(path) or len(path) > 8 or (end == 3 and len(path) != 8):
        raise ValueError("incorrect ancestry extent")
    if end > 3 or (path and not end):
        raise ValueError("incorrect ancestry stop condition")
    return tuple(path), end


def parse_sample(fields):
    ordinary = boolean(fields, "ordinary")
    side = int(fields["side"])
    roles = uint(fields["roles"])
    if fields["role"] == "map" and not roles:
        role = "map"
    elif fields["role"] == "companion":
        if ordinary and (not roles or roles & ~7):
            raise ValueError("incorrect ordinary companion roles")
        role = ROLES.get(roles, "mixed") if ordinary else "wide_companion"
    else:
        raise ValueError("incorrect role")
    if (ordinary and side not in {-1, 1}) or (not ordinary and (side or roles)):
        raise ValueError("incorrect layout side or role")
    pid, created = fields["session"].split("_")
    viewport = tuple(uint(value) for value in fields["viewport"].split("x"))
    manager, map_node = uint(fields["manager"], 16), uint(fields["map"], 16)
    node, frame = uint(fields["node"], 16), uint(fields["nodeFrame"], 16)
    tid = uint(fields["tid"])
    if not all((uint(pid), uint(created, bits=64), tid, manager, map_node, node, frame)) or len(viewport) != 2:
        raise ValueError("missing active layout identity")
    if not all(0 < dim <= 32768 for dim in viewport) or ((node == map_node) != (role == "map")):
        raise ValueError("invalid viewport or active map node")
    rect = bits_tuple(fields["rectBits"], 4)
    if any(word & 0x7f800000 == 0x7f800000 for word in rect):
        raise ValueError("non-finite Map rectangle")
    _, _, w, h = struct.unpack("<4f", struct.pack("<4I", *rect))
    if not (0 < w <= 400 and 0 < h <= 400):
        raise ValueError("invalid Map dimensions")
    ancestry, path_end = read_path(fields)
    domain = (uint(fields["domain"], 16), uint(fields["frame"], 16), uint(fields["serial"], bits=64))
    branch = uint(fields["branch"], 16)
    if not all(domain) or not branch or (ordinary and ancestry and ancestry[0] != (domain, branch)):
        raise ValueError("origin disagrees with its ancestry")
    packet = Packet(uint(fields["generation"], bits=64), uint(fields["quad"], 16),
                    uint(fields["first"]), uint(fields["count"]))
    batch_count = uint(fields["batchCount"])
    if not packet.generation or not packet.quad or packet.count not in {3, 6} or packet.first % 3 or batch_count % 3:
        raise ValueError("invalid packet")
    if packet.end > batch_count or batch_count >= BATCH_CAPACITY:
        raise ValueError("packet outside draw range")
    map_packet = Packet(uint(fields["mapGeneration"], bits=64), uint(fields["mapQuad"], 16),
                        uint(fields["mapFirst"]), uint(fields["mapCount"]))
    if role == "map" and map_packet != packet:
        raise ValueError("Map packet must reference itself")
    if role != "map" and ordinary and map_packet != Packet(0, 0, 0, 0):
        raise ValueError("ordinary candidate carries an invented Map packet reference")
    if not ordinary and role != "map" and (
        not map_packet.generation or not map_packet.quad or map_packet.count not in {3, 6} or map_packet.first % 3
        or map_packet.generation > packet.generation
        or (map_packet.generation == packet.generation and (map_packet.quad != packet.quad or map_packet.end > packet.first))
    ):
        raise ValueError("invalid wide Map packet reference")
    call = uint(fields["mapCall"], bits=64)
    if ordinary and role != "map" and call:
        raise ValueError("ordinary candidate carries an invented Map call")
    producer = scope_key(fields["producerScope"])
    inside = boolean(fields, "producerInside")
    if (any(producer) and not all(producer)) or (inside and not all(producer)):
        raise ValueError("invalid paired producer scope")
    if ordinary and role == "map" and call and (not inside or producer != (node, frame, call)):
        raise ValueError("ordinary Map call disagrees with its paired producer")
    outcome = OUTCOMES[uint(fields["batchOutcome"])]
    identity = (fields["session"], tid, manager, map_node, ordinary, side, viewport, rect, bits_tuple(fields["parentBits"], 5))
    return Sample(identity, role, ancestry, path_end, packet, batch_count, map_packet, call, node, frame,
                  producer, inside, boolean(fields, "layoutUsesMap"), fields["appliedX"], outcome,
                  boolean(fields, "xyzChecked"), boolean(fields, "finalTicket"), boolean(fields, "truncated"))


def common_scope(map_sample, companion):
    candidate_index = {key: index for index, (key, _) in enumerate(companion.ancestors)}
    for i, (key, map_branch) in enumerate(map_sample.ancestors):
        if key not in candidate_index:
            continue
        j = candidate_index[key]
        companion_branch = companion.ancestors[j][1]
        # Keep the nearest common scope, including its actual branches. A
        # disagreement above this scope cannot be rescued by a broader match.
        if (map_sample.ancestors[i + 1:] != companion.ancestors[j + 1:]
                or map_sample.path_end != companion.path_end or map_branch == companion_branch):
            return None
        return key, map_branch, companion_branch
    return None


def sample_details(sample):
    return {
        "node": sample.node, "frame": sample.frame, "packet": asdict(sample.packet), "mapCall": sample.map_call,
        "producerScope": sample.producer, "producerInside": sample.producer_inside,
        "layoutUsesMap": sample.layout_uses_map, "appliedX": sample.applied_x,
        "outcome": sample.outcome, "xyzChecked": sample.xyz_checked, "finalTicket": sample.final_ticket,
        "truncated": sample.truncated, "pathEnd": sample.path_end,
    }


def verified(sample):
    return sample.xyz_checked and sample.final_ticket and sample.outcome in {"native_pending", "corrected_submitted"}


def overlaps_draw(first, second):
    a, b = first.packet, second.packet
    return a.generation == b.generation and (
        a.quad != b.quad or first.batch_count != second.batch_count or max(a.first, b.first) < min(a.end, b.end)
    )


def compare(companion, maps):
    if not companion.ancestors:
        return "unavailable_ancestry", [], None
    if companion.role == "wide_companion":
        maps = [sample for sample in maps if sample.packet == companion.map_packet]
        if not maps:
            return "referenced_map_not_observed", [], None
    matched = [(sample, common_scope(sample, companion)) for sample in maps]
    matched = [(sample, scope) for sample, scope in matched if scope is not None]
    if companion.role == "mixed":
        return "ambiguous_role", [], None
    if not matched:
        return "no_distinct_common_scope" if maps else "map_not_observed", [], None
    calls = {sample.map_call for sample, _ in matched}
    if not all(calls) or (companion.role == "wide_companion" and companion.map_call not in calls):
        return "unverified_map_call", matched, None
    scopes = {scope for _, scope in matched}
    if len(calls) != 1 or len(scopes) != 1:
        return "ambiguous_map_call", matched, None
    scope = next(iter(scopes))
    group = (companion.identity, next(iter(calls)), scope[0], companion.role)
    if any(overlaps_draw(sample, companion) for sample, _ in matched):
        return "inconsistent_batch_range", matched, group
    if companion.truncated or any(sample.truncated for sample, _ in matched):
        return "truncated_batch", matched, group
    if not verified(companion) or not any(verified(sample) for sample, _ in matched):
        return "unverified_draw", matched, group
    return "observed_pair", matched, group


def analyze(lines):
    records = {}
    rejected = Counter()
    for line in lines:
        if not line.startswith(TAG):
            continue
        try:
            pairs = [token.split("=", 1) for token in line[len(TAG):].split()]
            fields = dict(pairs)
            if len(fields) != len(pairs) or "session" not in fields:
                raise ValueError("duplicate or missing record fields")
            if not REQUIRED_STAMP <= fields.keys():
                rejected["legacy"] += 1
                continue
            records[parse_sample(fields)] = None
        except (KeyError, ValueError, IndexError):
            rejected["malformed"] += 1
    maps = defaultdict(list)
    for sample in records:
        if sample.role == "map":
            maps[sample.identity].append(sample)
    comparisons, groups = [], defaultdict(list)
    for sample in records:
        if sample.role == "map":
            continue
        status, matches, group = compare(sample, maps[sample.identity])
        row = {
            "session": sample.identity[0], "role": sample.role, "status": status, "companion": sample_details(sample),
            "maps": [{"scope": scope, **sample_details(m)} for m, scope in matches],
        }
        comparisons.append(row)
        if group is not None and sample.role != "wide_companion":
            groups[group].append(row)
    for rows in groups.values():
        if len(rows) > 1:
            for row in rows:
                row["competingCompanions"] = len(rows)
                if row["status"] == "observed_pair":
                    row["status"] = "ambiguous_companions"
    return {
        "scope": "sampled layout and batch evidence only; no semantic ownership or native draw result",
        "records": dict(Counter(s.role for s in records)), "skipped": dict(rejected), "comparisons": comparisons,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    with args.log.open(encoding="utf-8-sig", errors="replace") as log:
        print(json.dumps(analyze(log), indent=2))


if __name__ == "__main__":
    main()
