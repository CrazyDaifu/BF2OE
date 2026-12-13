# PWB2 sparse packet and ordered batch component

New component only; the accepted `ai-joint-batch-20261024` is unchanged.

## Integration

```python
from publisher_connection import Connection, BatchTransportError
connection = Connection(allocation, out, exe=owner_exe, variant=26)  # or cluster29
responses = connection.call_many([
    dict(op=2, slot=old_slot, cookie=old_cookie),
    dict(op=1, slot=new_slot, cookie=new_cookie, packet=exact_64k_bytes,
         allow_stop_rejection=True),
], raise_on_error=False)
```

Use this component's `local/observer_timed.exe` / `cluster/observer_timed.exe`, or
integrate `batch_service.inc`, `packet_codec.hpp` and the variant constant into
the new candidate's native owners. Cluster here is **variant29**, so a new
payload variant requires matching allocation identity and READY constant changes.
`packet_codec.dll` is x64 for the existing x64 Python host; native owners remain
i386 `/LARGEADDRESSAWARE`, `MEM_TOP_DOWN` and keep their original runtime CLI.
The Python module resolves its own DLL beside itself. Do not copy only the .py.

`call_many(operations, *, raise_on_error=True)` accepts1..16 dictionaries with:
`op` (1publish,2harvest,3DONE,4STOP), `slot=0`, `cookie=0`, `packet=b''`,
`allow_stop_rejection=False`. Publish requires exact immutable64KiB `bytes`.
DONE must be a separate single operation with zero slot/cookie; STOP also uses
zero slot/cookie. `call(...)`, `finish()` and `abort_transport()` remain available.
The connection is single-caller and batches are **ordered, nontransactional**.

- With `raise_on_error=False`, every semantic outcome returns in the ordered
  response list, including `ok:false`. Register every successful operation and
  its proof before handling a failure. Each response has
  `protocol,batch_id,index,count,op,slot,cookie,ok,state_before,state_after,state_changed`.
  A successful harvest adds exact64KiB `proof`. A rejection adds `error`.
- With the default `True`, `BatchOperationError.responses` still contains **all**
  responses and proofs; `failed_indexes` lists unallowed rejections and
  `unknown_from=None`. Approved STOP rejections keep the old exact condition.
- `BatchTransportError.responses` contains only the validated prefix;
  `unknown_from` is the first uncertain item. Later operations may have run.
  The connection becomes broken; do not replay unknown items or send DONE.
  Preserve the attempt journal and use the existing independent STOP/retirement
  recovery. Aborting transport does not clear the native pin.
- The owner validates and decodes the entire envelope before its first item,
  then executes each under its own original `Operation` lock. A semantic error
  does not cancel later items. PublisherLease, lifetime PIN, publish/harvest and
  cleanup contracts are retained. Whole-slot WPM is unchanged.

## Codec

Shared C++ exact64KiB codec chooses the smallest of nonzero DWORD ranges,
nonzero DWORD bitmap and aligned raw prefix. The Python host calls the x64 DLL
once per encode/decode; there is no Python per-DWORD scan. Every packet and proof
reconstructs the original complete64KiB. Frame sizes and range/bitmap bounds are
checked before use. New wire command is `--publisher-batch`; legacy commands
remain present for controlled recovery and artificial comparisons.

## Validation

`qualification.require_validation()` is read-only and binds15 files, the current
two native owners/codec DLL,12 artificial IPC boundaries and3,921 materialized
old game packets. It never opens a game or reruns tests. Artificial tests use
their own allocation-only x86 host at high addresses. They prove transport,
state, exact proof and pin behavior, not game algorithm acceptance.

`PACKET_BENCHMARK.json`: current saved game capture has1,202local+424cluster
packets; previous capture has2,022local+273cluster actual packets. The earlier
2,336 worker requests are a different population, with some never published;
they are not mislabeled as2,336 packet replays. Cost timing includes Python
ctypes dispatch, allocation and returned bytes, excludes file IO. No FPS or
gameplay result is claimed. The parent joint candidate owns full algorithm,
partial-success bookkeeping and stop/fault integration validation.
