BOUNDED_MONITOR=False
MONITOR_ROWS=256
"""Bounded live histories with disk-backed audit and retirement-only compaction."""
from collections import OrderedDict
import json
import os
from pathlib import Path
import runpy
_RETIREMENT=runpy.run_path(str(Path(__file__).resolve().parent.parent/"ai-path-expanded-20261023/retirement_event.py"))

EVENT_WINDOW = 32768
OUTPUT_WINDOW = 8192
TOMBSTONE_LIMIT = 8192
JOURNALS = {
    'events': 'STREAM_EVENTS.jsonl',
    'requests': 'REQUESTS.jsonl',
    'publications': 'PUBLICATIONS.jsonl',
    'rejections': 'PUBLISH_REJECTIONS.jsonl',
    'proofs': 'PROOFS.jsonl',
}
OUTPUTS = {
    'events': 'STREAM_EVENTS.json',
    'requests': 'REQUESTS.json',
    'publications': 'PUBLICATIONS.json',
    'rejections': 'PUBLISH_REJECTIONS.json',
    'proofs': 'PROOFS.json',
}


def _retirement_matches(request, evidence):
    retired=request.get('retired')
    if retired is True:return True
    return (isinstance(retired,dict) and retired.get('kind')==7
        and retired.get('sequence_extended')==evidence.get('sequence')
        and _RETIREMENT['matches'](request,retired))


def can_archive(request_id, request, active_request, pending_request_ids, attempts):
    """Only archive after exact kind-7 retirement, drained attempts and slots."""
    if not isinstance(request, dict) or request.get('request_id') != request_id:
        return False
    evidence = request.get('retirement_evidence')
    if (not isinstance(evidence, dict) or not _retirement_matches(request,evidence)
            or evidence.get('kind') != 7 or evidence.get('request_id') != request_id
            or evidence.get('generation') != request.get('generation')
            or evidence.get('resource') != request.get('resource')
            or evidence.get('owner') != request.get('owner')):
        return False
    if active_request is request or request_id in pending_request_ids:
        return False
    if any(binding[0] == request_id for binding in attempts.values()):
        return False
    if 'reply' in request and not request.get('handled'):
        return False
    return True


class Tombstones:
    """Small anti-reuse cache; old replies without a live record fail closed."""
    def __init__(self, limit=TOMBSTONE_LIMIT):
        if type(limit) is not int or limit < 1:
            raise ValueError('tombstone limit')
        self.limit = limit
        self.rows = OrderedDict()

    def remember(self, request):
        evidence = request.get('retirement_evidence')
        if (not isinstance(evidence, dict) or not _retirement_matches(request,evidence)
                or evidence.get('kind') != 7 or evidence.get('request_id') != request.get('request_id')
                or evidence.get('owner') != request.get('owner')
                or evidence.get('resource') != request.get('resource')):
            raise ValueError('tombstone requires matching native retirement evidence')
        rid = request['request_id']
        identity = (request['resource'], request['owner'], request['generation'],
                    request.get('ready_sequence'), evidence['sequence'])
        prior = self.rows.get(rid)
        if prior is not None and prior != identity:
            raise ValueError('request tombstone identity changed')
        self.rows[rid] = identity
        self.rows.move_to_end(rid)
        while len(self.rows) > self.limit:
            self.rows.popitem(last=False)

    def contains(self, request_id):
        return request_id in self.rows


class HistoryStore:
    """Append-only JSONL journals; in-memory retention stays independently bounded."""
    def __init__(self, root):
        self.root = Path(root)
        self.paths = {name: self.root / filename for name, filename in JOURNALS.items()}
        self.files = {name: path.open('x', encoding='utf-8', newline='\n')
                      for name, path in self.paths.items()}
        self.counts = {name: 0 for name in self.paths}

    def append(self, name, value):
        if name not in self.files:
            raise ValueError('unknown history journal')
        self.counts[name] += 1
        if BOUNDED_MONITOR and self.counts[name]>MONITOR_ROWS:return
        self.files[name].write(json.dumps(value, ensure_ascii=False, separators=(',', ':')) + '\n')
        if self.counts[name] % 256 == 0:
            self.files[name].flush()

    def flush(self):
        for handle in self.files.values():
            if not handle.closed:
                handle.flush()

    def close(self):
        self.flush()
        for handle in self.files.values():
            if not handle.closed:
                handle.close()

    def export(self, name, destination, tail=()):
        self.close()
        destination = Path(destination)
        temporary = destination.with_name(destination.name + '.tmp')
        first = True
        with temporary.open('w', encoding='utf-8', newline='\n') as output:
            output.write('[')
            with self.paths[name].open('r', encoding='utf-8') as journal:
                for line in journal:
                    value = line.rstrip('\r\n')
                    if not value:
                        continue
                    if not first:
                        output.write(',')
                    output.write(value)
                    first = False
            for value in tail:
                if not first:
                    output.write(',')
                json.dump(value, output, ensure_ascii=False, separators=(',', ':'))
                first = False
            output.write(']\n')
        os.replace(temporary, destination)

    def export_all(self, requests):
        self.close()
        for name, filename in OUTPUTS.items():
            tail = requests.values() if name == 'requests' else ()
            self.export(name, self.root / filename, tail)
