"""Read the latest accepted bounded stream; outputs only in this research task."""
import json
from pathlib import Path
from failure_summarize import summarize

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
SOURCE=ROOT/'temp/runs/ai-joint-batch-20261024/1792773893517712900/round-1/local'
OUT=ROOT/'research/ai-failure-owned-20261024'


def main():
    requests=json.loads((SOURCE/'STREAM_REQUESTS.json').read_text(encoding='utf-8'))
    events=json.loads((SOURCE/'STREAM_EVENTS.json').read_text(encoding='utf-8'))
    result=summarize(requests,events)
    result['source']=str(SOURCE)
    (OUT/'GAME_FAILURE_COVERAGE.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in result.items() if k not in ('model_failures','limits')},ensure_ascii=False,indent=2))

if __name__=='__main__':main()
