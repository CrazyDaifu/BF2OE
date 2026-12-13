import sys
from pathlib import Path
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from read_hud_map_evidence import TAG, analyze


def record(is_map=False, **changes):
    common = "00000100:00000080:10"
    paths = f"00000200:000000a0:12:000002aa,{common}:00000200" if is_map else f"{common}:000003bb"
    fields = dict(session="1_2", tid=7, ordinary=1, manager="000000ff", map="000000aa", side=1,
                  viewport="1600x900", rectBits="43450000,c3960000,43450000,43450000",
                  parentBits="c3c80000,c3960000,44480000,44160000,00000000", role="map" if is_map else "companion",
                  roles=0 if is_map else 2, node="000000aa" if is_map else "000003bb",
                  nodeFrame="00000019" if is_map else "00000017", domain="00000200" if is_map else "00000100",
                  frame="000000a0" if is_map else "00000080", serial=12 if is_map else 10,
                  branch="000002aa" if is_map else "000003bb", pathEnd=1, pathCount=2 if is_map else 1, ancestors=paths,
                  generation=60 if is_map else 61, quad="00000070", first=0, count=3 if is_map else 6, batchCount=6,
                  mapGeneration=0, mapQuad="0", mapFirst=0, mapCount=0, mapCall=14 if is_map else 0,
                  producerScope="000000aa:00000019:14" if is_map else "000003bb:00000017:15", producerInside=1,
                  appliedX="133.3333", layoutUsesMap=1, xyzChecked=1, finalTicket=1, batchOutcome=2 if is_map else 1,
                  truncated=0)
    fields.update(changes)
    if is_map:
        fields.update(mapGeneration=fields["generation"], mapQuad=fields["quad"],
                      mapFirst=fields["first"], mapCount=fields["count"])
        if "producerScope" not in changes and fields["mapCall"]:
            fields["producerScope"] = f"{fields['node']}:{fields['nodeFrame']}:{fields['mapCall']}"
    return TAG + " ".join(f"{k}={v}" for k, v in fields.items())


class HudMapEvidenceTests(unittest.TestCase):
    def test_independent_batches_are_order_neutral(self):
        # A footer can follow its own centering offset; equality of shifts
        # is not a proof requirement or an ownership label.
        mini, footer = record(True), record(roles=4, appliedX="94.8333")
        for lines in ([mini, footer], [footer, mini], [footer, footer, mini, mini]):
            result = analyze(lines)
            self.assertEqual(result["records"], {"map": 1, "footer": 1})
            row, = result["comparisons"]
            self.assertEqual(row["status"], "observed_pair")
            self.assertEqual(row["maps"][0]["scope"], ((0x100, 0x80, 10), 0x200, 0x3bb))
            self.assertEqual(row["maps"][0]["outcome"], "corrected_submitted")
            self.assertEqual(row["companion"]["outcome"], "native_pending")

    def test_same_batch_needs_separate_intervals(self):
        mini = record(True, first=6, batchCount=9)
        peer = record(generation=60, first=0, batchCount=9)
        self.assertEqual(analyze([peer, mini])["comparisons"][0]["status"], "observed_pair")
        for changed in [record(generation=60, first=3, batchCount=9), record(generation=60, first=0)]:
            self.assertEqual(analyze([mini, changed])["comparisons"][0]["status"], "inconsistent_batch_range")

    def test_identity_checks_use_exact_words(self):
        mini = record(True)
        for changes in [dict(manager="000000fe"), dict(tid=8), dict(session="1_3"),
                        dict(rectBits="43450001,c3960000,43450000,43450000"),
                        dict(parentBits="c3c80000,c3960000,44480000,44160000,00000001"), dict(viewport="1600x1000")]:
            with self.subTest(changes=changes):
                self.assertEqual(analyze([mini, record(**changes)])["comparisons"][0]["status"], "map_not_observed")

    def test_shared_pointer_or_branch_does_not_certify_domain(self):
        mini = record(True)
        reused = record(serial=11, ancestors="00000100:00000080:11:000003bb")
        same_branch = record(branch="00000200", ancestors="00000100:00000080:10:00000200")
        conflicting_outer = record(pathCount=2, ancestors="00000100:00000080:10:000003bb,00000050:00000060:8:00000100")
        for peer in (reused, same_branch, conflicting_outer, record(pathEnd=2)):
            self.assertEqual(analyze([mini, peer])["comparisons"][0]["status"], "no_distinct_common_scope")

    def test_unverified_map_call_cannot_hide_ambiguity(self):
        mini = record(True)
        other = record(True, generation=67, mapCall=16, batchOutcome=0, xyzChecked=0)
        peer = record()
        row = analyze([other, peer, mini])["comparisons"][0]
        self.assertEqual(row["status"], "ambiguous_map_call")
        self.assertEqual({m["mapCall"] for m in row["maps"]}, {14, 16})
        self.assertEqual(analyze([record(True, mapCall=0), peer])["comparisons"][0]["status"], "unverified_map_call")

    def test_competing_same_role_keeps_ambiguity(self):
        other_header = record(node="000003bc", nodeFrame="00000018", generation=63)
        rows = analyze([record(True), record(), other_header, record(roles=4, generation=64)])["comparisons"]
        self.assertEqual([r["status"] for r in rows], ["ambiguous_companions", "ambiguous_companions", "observed_pair"])
        self.assertEqual(rows[0]["competingCompanions"], 2)

    def test_batch_status_is_explicit(self):
        mini = record(True)
        for changes, expected in [(dict(xyzChecked=0), "unverified_draw"), (dict(finalTicket=0), "unverified_draw"),
                                  (dict(batchOutcome=3), "unverified_draw"), (dict(truncated=1), "truncated_batch"),
                                  (dict(roles=3), "ambiguous_role")]:
            self.assertEqual(analyze([mini, record(**changes)])["comparisons"][0]["status"], expected)

    def test_wide_companion_uses_explicit_map_packet(self):
        mini = record(True, ordinary=0, side=0, appliedX="0")
        peer = record(ordinary=0, side=0, roles=0, appliedX="0", mapCall=14,
                      mapGeneration=60, mapQuad="00000070", mapCount=3)
        self.assertEqual(analyze([peer, mini])["comparisons"][0]["status"], "observed_pair")
        other = record(True, ordinary=0, side=0, appliedX="0", generation=59, mapCall=13)
        self.assertEqual(analyze([peer, other])["comparisons"][0]["status"], "referenced_map_not_observed")

    def test_legacy_and_malformed_never_become_ownership(self):
        older = " ".join(part for part in record().split() if not part.startswith("rectBits="))
        invalid = [record(pathCount=3), record(first=15), record(mapGeneration=10), record() + " tid=7",
                   record(True, producerScope="000000aa:00000019:99")]
        result = analyze([older, *invalid])
        self.assertEqual(result["skipped"], {"legacy": 1, "malformed": 5})
        self.assertEqual(result["comparisons"], [])


if __name__ == "__main__":
    unittest.main()
