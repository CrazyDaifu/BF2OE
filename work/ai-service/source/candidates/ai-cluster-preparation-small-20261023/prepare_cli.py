"""Preparation child, isolated from the caller's payload/observe imports."""
from pathlib import Path
import json
import sys
import run


def main():
    source = Path(sys.argv[1])
    config = json.loads(source.read_text(encoding='utf-8'))
    metadata = config['metadata']
    with run.observe.helper.ProcessReader(metadata['pid']) as reader:
        if reader.creation_ticks != config['creation_ticks']:
            raise ValueError('cluster preparation process identity changed')
        run.phase(metadata, reader, config['seconds'], source.parent)


if __name__ == '__main__':
    main()
