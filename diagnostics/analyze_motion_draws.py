"""Report per-draw numeric candidates from one Ctrl+F10 JSONL capture."""
import argparse
from collections import Counter
import json
from statistics import median
from pathlib import Path


def analyze(header, rows):
    if header.get("paletteMatchVersion") != 1 or not header.get("qpcFrequency"):
        return
    scale = 1000 / header["qpcFrequency"]

    def ms(end, start):
        return round((end-start)*scale, 5) if end >= start > 0 else None

    previous = {}
    last = 0
    for row in rows:
        if row.get("type") != "present":
            continue
        attempt = row["attempt"]
        if attempt != last+1 or not row.get("drawWitness"):
            previous.clear()
        last = attempt
        if not row.get("drawWitness"):
            continue
        native = row["native"]
        h = native["hierarchy"]
        owner = (row["captureDevice"], row["captureThread"], native["mesh"],
                 *(h[k] for k in ("actor","weapon","context","skeleton","epoch","thread")))
        clean = not any(row[k] for k in ("drawSamplesLost","drawFailures","targetMisses","ownerMisses"))
        current = {}
        for index, draw in enumerate(row["preDrawHierarchy"], 1):
            e = draw["paletteMatch"]
            key = (owner, draw["subset"], draw["slots"], tuple(draw["dip"]), e["lod"], e["shader"], draw["drops"])
            prior = current.get(key, previous.get(key))
            current[key] = None
            status = e["status"]
            t = draw["probeStart"]
            record = dict(attempt=attempt, draw=index, subset=draw["subset"], status=status,
                          latestH=draw["serial"], latestUpdate=e["latestUpdate"] or None,
                          latestHToProbeMs=ms(t, draw["hierarchyQpc"]), probeMs=ms(draw["qpc"], t),
                          latestUpdateToProbeMs=ms(t, e["updateQpc"]),
                          updateAfterH=draw["hierarchyQpc"] < e["updateQpc"] <= t if
                          draw["hierarchyQpc"] and e["updateQpc"] else None)
            if status in ("current_match","older_match"):
                record.update(candidateH=e["serial"], updateAtCandidate=e["update"] or None,
                              ageH=draw["serial"]-e["serial"], candidateToProbeMs=ms(t,e["qpc"]),
                              tableMask=e["tableMatches"], deviceMask=e["matches"],
                              tableEqualsDevice=e["sameSlots"] == (1 << draw["slots"])-1)
            if clean and native["drops"] == draw["drops"] and t >= draw["hierarchyQpc"] > 0:
                if prior and prior["probeStart"] < t and draw["serial"] >= prior["serial"]:
                    p = prior["paletteMatch"]
                    if (draw["serial"] > prior["serial"] and p["serial"] and p["qpc"]
                            and (p["serial"],p["qpc"]) == (e["serial"],e["qpc"])):
                        record["repeatCandidate"] = True
                    if (draw["serial"],draw["hierarchyQpc"]) == (prior["serial"],prior["hierarchyQpc"]):
                        record["noNewHierarchy"] = True
                        if e["latestUpdate"] > p["latestUpdate"] > 0:
                            record["updateAdvanced"] = True
                current[key] = draw
            yield record
        previous = current


def timing_interval(row, last, frequency):
    n = row["native"]
    t, prior = n.get("timing"), last[5]
    if not t or not prior or t["markLoss"] != prior["markLoss"]:
        return None
    u, h = n["update"], n["hierarchy"]
    names = ("entered","local","returned","lockMiss","scopeMiss","depthMiss","proofMiss")
    delta = {k:t[k]-prior[k] for k in names}
    if (min(delta.values()) < 0 or max(t["entryQpc"],t["returnQpc"]) > row["beginQpc"]
            or max(prior["entryQpc"],prior["returnQpc"]) > last[4]):
        return None
    out = dict(attempt=row["attempt"], update=u["serial"], hierarchy=h["serial"],
               gateAtUpdate=t["gateAtUpdate"], gateAtPresent=t["gateAtPresent"], **delta)
    def ms(end,start):
        return round((end-start)*1000/frequency,5)
    aligned = []
    if row.get("drawWitness"):
        for i,d in enumerate(row["preDrawHierarchy"],1):
            e = d.get("paletteMatch",{})
            if (d["serial"]==h["serial"] and d["hierarchyQpc"]==h["qpc"] and
                    d["drops"]==n["drops"] and e.get("latestUpdate")==u["serial"] and
                    e.get("updateQpc")==u["qpc"] and
                    max(u["qpc"],h["qpc"])<=d["probeStart"]<=d["qpc"]<=row["beginQpc"]):
                aligned.append(dict(draw=i, status=e["status"], hToProbeMs=ms(d["probeStart"],h["qpc"]),
                                    probeMs=ms(d["qpc"],d["probeStart"]),
                                    preDrawToPresentMs=ms(row["beginQpc"],d["qpc"])))
    out["alignedDraws"] = aligned
    if u["serial"] > last[2]["serial"] and h["serial"] == last[3]["serial"]:
        misses = [k for k in names[3:] if delta[k]]
        if misses:
            out["gap"] = misses[0] if len(misses)==1 else "multipleMisses"
        elif delta["returned"]:
            out["gap"] = "returnWithoutPublication"
        elif delta["entered"] or delta["local"]:
            out["gap"] = "noReturnObserved"
        elif t["gateAtUpdate"] and t["gateAtPresent"]:
            out["gap"] = "noEntryGateSet"
        elif t["gateAtUpdate"] or t["gateAtPresent"]:
            out["gap"] = "noEntryGateChanged"
        else:
            out["gap"] = "noEntryGateClear"
        if t["comparedHierarchy"] == h["serial"]:
            out["paletteAtUpdate"] = "different" if t["paletteDifferent"] else "same"
        out["witnessAfterUpdate"] = bool(aligned)
    elif (u["serial"]==last[2]["serial"]+1 and h["serial"]==last[3]["serial"]+1 and
          delta["entered"]==delta["returned"]==1 and not any(delta[k] for k in names[3:]) and
          t["entryThread"]==t["returnThread"]==h["thread"] and
          t["entryUpdate"]==t["returnUpdate"]==u["serial"] and
          last[4]<u["qpc"]<=t["entryQpc"]<=t["returnQpc"]<=h["qpc"]):
        out.update(updateToEntryMs=ms(t["entryQpc"],u["qpc"]),
                   entryToReturnMs=ms(t["returnQpc"],t["entryQpc"]),
                   returnToHMs=ms(h["qpc"],t["returnQpc"]),
                   hToPresentMs=ms(row["beginQpc"],h["qpc"]))
    return out


def native_intervals(rows, frequency, stats, emit=None):
    """Adjacent successful Presents with unchanged owner and no observation drops."""
    previous = None
    elapsed = []
    run = 0
    for row in rows:
        yield row
        if row.get("type") != "present":
            continue
        prior_run, run = run, 0
        last, previous = previous, None
        n = row.get("native")
        if not frequency or not n or not n["mesh"] or row["hresult"] or n["drops"]:
            continue
        u, h = n["update"], n["hierarchy"]
        keys = ("actor","weapon","context","skeleton","epoch","thread")
        if not u["serial"] or not h["serial"] or any(u[k]!=h[k] for k in keys):
            continue
        owner = (n["mesh"], *(h[k] for k in keys))
        if not 0 < min(u["qpc"],h["qpc"]) <= max(u["qpc"],h["qpc"]) <= row["beginQpc"]:
            continue
        previous = (row["attempt"], owner, u, h, row["beginQpc"], n.get("timing"))
        if not last or last[0]+1 != row["attempt"] or last[1] != owner:
            continue
        du, dh = u["serial"]-last[2]["serial"], h["serial"]-last[3]["serial"]
        stats["adjacent"] += 1
        item = timing_interval(row, last, frequency)
        if item:
            if emit:
                emit(item)
            if "gap" in item:
                totals = stats.setdefault("gapEvidence", Counter())
                totals[item["gap"]] += 1
                totals[item.get("paletteAtUpdate","uncompared")] += 1
                totals["witnessAfterUpdate"] += int(item["witnessAfterUpdate"])
            elif "entryToReturnMs" in item:
                stats["pairedTiming"] = stats.get("pairedTiming",0)+1
        if du > 0 and dh == 0:
            stats["updateOnly"] += 1
            run = prior_run+1
            if run > stats.get("longestUpdateOnly", 0):
                stats.update(longestUpdateOnly=run, first=row["attempt"]-run+1, last=row["attempt"],
                             lastH=h["serial"], lastUpdate=u["serial"],
                             hierarchyAgeMs=round((row["beginQpc"]-h["qpc"])*1000/frequency,5))
        if du == dh == 0:
            stats["neitherAdvanced"] += 1
        if u["qpc"] > h["qpc"]:
            stats["updateAfterH"] += 1
        if du == dh == 1 and last[4] < u["qpc"] <= h["qpc"]:
            elapsed.append((h["qpc"]-u["qpc"])*1000/frequency)
    if elapsed:
        elapsed.sort()
        stats.update(singleStep=len(elapsed), medianMs=round(median(elapsed),5),
                     p95Ms=round(elapsed[(95*len(elapsed)-1)//100],5), maxMs=round(elapsed[-1],5))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, nargs="+")
    parser.add_argument("--draws", action="store_true", help="include individual draw records")
    parser.add_argument("--timing", action="store_true", help="include native timing intervals")
    args = parser.parse_args()
    for path in args.capture:
        counts = Counter()
        stats = dict(adjacent=0, updateOnly=0, neitherAdvanced=0, updateAfterH=0)
        with path.open(encoding="utf-8-sig") as stream:
            lines = map(json.loads, stream)
            header = next(lines, {})
            def emit(item):
                print(json.dumps(dict(file=path.name, timing=item)))
            rows = native_intervals(lines, header.get("qpcFrequency"), stats, emit if args.timing else None)
            for item in analyze(header, rows):
                counts[item["status"]] += 1
                for flag in ("repeatCandidate","noNewHierarchy","updateAdvanced","updateAfterH"):
                    if item.get(flag):
                        counts[flag] += 1
                if args.draws:
                    print(json.dumps(dict(file=path.name, **item)))
            for _ in rows:  # Older logs still provide native observations.
                pass
        print(json.dumps(dict(file=path.name, native=stats, counts=counts or None,
                              result="observed" if counts else "insufficient_evidence")))


if __name__ == "__main__":
    main()
