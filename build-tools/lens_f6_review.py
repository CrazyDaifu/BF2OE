"""Summarize BF2OE F6 windows offline. Never infer visible pixels from a draw."""
import argparse
from collections import Counter
import json
from math import ceil
from pathlib import Path
from statistics import median


def review(job):
    frames = job['frames']
    modes, paths, settings, reads = Counter(), Counter(), Counter(), Counter()
    submitted, missing_edge, missing_data, invalid = [], [], 0, 0
    times = []
    stages = job.get('stageNames', [])
    freq = job.get('qpcFrequency', 0)
    for frame in frames:
        diag = frame.get('diagnostic', {})
        modes[frame['mode']] += 1
        counts = dict(zip(job.get('counterNames', []), frame.get('counts', [])))
        for field in ('legacyFullReadbacks', 'newFullReadbacks', 'legacyCroppedReadbacks'):
            if field in counts:
                reads[field] += counts[field]
        for field in ('initialCompactReads', 'summaryRowReadbacks'):
            if field in diag:
                reads[field] += diag[field]
        attempt = diag.get('lastComposite', {})
        if not attempt.get('drawApiAccepted'):
            continue
        if not attempt.get('stateRestored') or attempt.get('resultHRESULT') != 0:
            invalid += 1
            continue
        if diag.get('submittedLensRatio', 0) <= 1:
            continue
        serial = frame['serial']
        submitted.append(serial)
        path = attempt.get('maskPath')
        scale = attempt.get('regionScalePercent')
        reserve = attempt.get('edgeReserveFraction')
        width = diag.get('spatialPercent')
        if None in (path, scale, reserve, width):
            missing_data += 1
        else:
            paths[path] += 1
            large = attempt.get('largeEdgeReserveFraction', reserve)
            settings[(scale, width, round(reserve, 5), round(large, 5))] += 1
            # Only flag the default non-inset case. Strong explicit insets
            # may legitimately consume the entire reserve.
            if width > 0 and scale == 0 and (not diag.get('radialShaderActive') or reserve <= 0):
                missing_edge.append(serial)
        sample = dict(zip(stages, frame.get('cost', []))).get('composite')
        if freq and sample and sample[0]:
            times.append(1000 * sample[1] / freq)
    times.sort()
    return dict(pid=job.get('pid'), session=job.get('session'), frames=len(frames),
                modes=dict(modes), zoom_submissions=len(submitted),
                failed_after_draw=invalid, missing_edge_data=missing_data,
                paths=dict(paths), settings=[dict(scale_percent=s, transition_percent=w,
                    reserve_fraction=r, large_reserve_fraction=lrg, frames=n) for (s,w,r,lrg),n in settings.items()],
                check_edge_serials=missing_edge, window_reads=dict(reads),
                composite_ms=dict(n=len(times), median=round(median(times),4),
                    p95=round(times[ceil(.95*len(times))-1],4)) if times else None)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', nargs='+', type=Path)
    for path in parser.parse_args().files:
        if path.is_dir():
            path = path / 'summary.json'
        print(json.dumps(review(json.loads(path.read_text(encoding='utf-8-sig')))))
