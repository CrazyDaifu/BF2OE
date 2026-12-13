"""Artificial transport process; never opens game processes."""
import json
import struct
import sys
import time
mode=sys.argv[-2]
if mode=='ready_timeout':time.sleep(30)
elif mode=='malformed':print('invalid-json',flush=True);time.sleep(30)
else:
    if mode=='stderr_backpressure':sys.stderr.write('x'*200000);sys.stderr.flush()
    print(json.dumps(dict(ready=True,graph_generation=999 if mode=='ready_mismatch' else 1,actual_threads=2)),flush=True)
    if mode=='ready_mismatch':time.sleep(30)
    else:
        n=struct.unpack('<I',sys.stdin.buffer.read(4))[0]
        assert sys.stdin.buffer.read(n)==b'QUIT'
        sys.exit(2 if mode=='finish_exit' else 0)
