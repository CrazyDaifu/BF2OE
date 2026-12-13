"""Exercise the integrated runner on the already accepted full game graph."""
from pathlib import Path
import time
import run


def main():
    original=run.ROOT/'temp/runs/ai-owned-astar-20261023/1792731645534834200'
    capture=Path(run.read(original/'SUMMARY.json')['capture'])
    out=run.HERE/'replay-fixture-results'/str(time.time_ns());out.mkdir(parents=True)
    summary=run.replay(capture,run.read(original/'SNAPSHOT.json'),out,geometry=original)
    assert summary['maps'][0]['eligible_requests']==1962
    assert summary['maps'][0]['selected_canceled']==25
    assert summary['native_comparison']['observed']==0, 'old capture has no full native path oracle'
    run.save(out/'RESULT.json',dict(passed=True,summary=summary,
        scope='Existing game geometry and input replay; new native observer not tested by this replay.'))
    print(out)


if __name__=='__main__':main()
