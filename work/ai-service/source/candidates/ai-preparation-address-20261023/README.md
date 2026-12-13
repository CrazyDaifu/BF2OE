# High-address local-map preparation observer

Preparation-only variant 21 cloned from ai-preparation-small-20261023. Payload and 0xD0000 layout are unchanged: 8192 64-byte event halves, last 16 native paths, MAX_NODES=201.

The owner is linked /LARGEADDRESSAWARE and allocates with MEM_TOP_DOWN. An LAA target can use available addresses above 2 GiB; non-LAA targets naturally receive low addresses. Allocation failure is still an explicit error.

Integration: invoke this directory's warmup.py with the same --pid, --seconds, --delay arguments. It derives request/map inputs from fresh native observations. This does not change snapshot lifetime or map generation guarantees.

Verification: build_fixture.cmd, then test_fixture.py and test_empty_adapter.py. The native fixture host is also LAA. The fixture asserts allocation >= 0x80000000 and executes all eight hook paths there, checks every event word, five path shapes, event/path ring wrap, GP/flags/ESP/x87/XMM/MXCSR preservation, original-byte restoration/readback and freeing. observe.require_validation requires high-address execution plus exact owner/payload identity. This is artificial-process evidence, not gameplay or FPS acceptance.

Passed receipt: fixture-results/1792771401180537400/RESULT.json. Retained 4096 logical events; 1897 native paths observed, last 16 retained, 1881 overwritten; no unassociated retained paths. GP/FP/PC/argument/state differences all zero. The no-work adapter also accepted valid empty buffers and rejected inconsistent path counts.
