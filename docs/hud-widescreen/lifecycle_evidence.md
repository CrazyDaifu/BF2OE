# Canonical BF2 1.50 HUD lifecycle/minimap evidence

Source: `bf2oe_495_work/work/inputs/stock-bf2-150.gz`, inspected with pefile + Capstone. Read-only production inspection; no game execution, no hook implementation here. `lifecycle_evidence.py d ADDRESS LENGTH` reproduces bounded disassembly.

## Native name lookup

`0x79BEC0`: thiscall, builder ECX; two 28-byte by-value strings, `ret 0x38`. First group is looked up via `[builder+4]` / `0x82A300`, then `0x794F10` returns root. Descendant enumeration uses virtual +0x44 and name +0x18. Returns matching node in EAX at 0x79C043. Both by-value strings are destroyed before return. Normal successful name matching need not log; wildcard and failures have logging. Logging itself is no reason to reject this interface. Requires authentic Bf2String construction/copy ownership, not borrowed shallow long strings.

## Projection timing

`0x7AD450..0x7AD4B2` is a complete thiscall no-argument projection setup. It sets view virtual +0x50 to width (push800 at 0x7AD488), +0x58 to height600; saves state from +0x680 renderer virtual +0x48. Only direct call found in canonical executable is `0x7AE6B9`, inside `0x7AE6B0`, which then calls 0x7AD6D0 and installs view via `[this+680]` virtual +0x44. This is **not evidence of per-frame invocation**. Do not rely on patching immediate alone after view initialization to update an already built projection.

## Minimap identity and geometry

Map vtable `0x930188` has +0x58 = `0x7C1D90` (same Transform evaluation). Its +0x10C=0x772C60 is **not** a position getter; it returns bool depending on 68C/68D/68E and 694/67C. +0x110=0x7730B0 handles enum0x2E..0x32 returning 9A8..9B4. Transform's +10C/+110 calls apply to a discovered *child* type, not Map itself.

Direct position getter `0x65DDD0`: `lea eax,[ecx+0xC];ret`. Size getter `0x659990`: `lea eax,[ecx+0x14];ret`.

Map current rect: C/10/14/18. Target position780/784, targetsize778/77C. Mini reset position788/78C and reset size798/79C. Important coordinate-domain distinction: update at 77D148..207 converges currentX to targetX+400 and currentY to targetY+300 (constants90388C=400,930324=300). Current rect is top-left-canvas, target/reset positions are centered. Update uses exponential easing rate -6 (930328) and snaps tiny differences.

Initialization 781CB9 sets resetX197, resetY-300, copies reset to target, then current via native getter. Upstream only adding to resetX misses existing target/current until state transition and causes cumulative changes; avoid it.

## Minimap state switch

Function `0x777DC0`, event argument at EBP+8; byte table778500 and jump table7784D8:

|event|branch|geometry/flags|
|---|---|---|
|0|777E18|clear690,691,692; copy reset788/78C -> target780/784 and reset798/79C -> target778/77C|
|1|777F68|large pos7C0/7C4, size7B8/7BC; 690=1;691=692=0|
|2|778065|same large geometry but all three flags0 and visible6C=0|
|15|778197|691=1,690=692=0; pos7A8/7AC,size7B0/7B4|
|17|778283|692=1,690=691=0; large geometry|
|18|778219|692=1,690=691=0; large geometry|

Thus **flags alone do not identify mini**. Conservative mini predicate: all flags zero AND target position exactly equals reset position AND targetsize exactly equals reset size. These values are copied bit-for-bit in original event0; no arbitrary numeric tolerance required for target/reset. Visibility remains native. Current rect need not equal target during easing.

Minimal nonpersistent strategy compatible with shared Transform rect hook: recognize Map vptr; only mini target state gets right-edge offset on temporary evaluated rect, not fields/reset/target. This cannot accumulate offsets or retain stale pointers across rebuilds. It introduces a possible discontinuity at mini/large animation state changes; do not claim animation-perfect without an in-game test. If that is unacceptable, prove a proper transition-weight scheme before implementation rather than silently editing persistent targets.

## Shared Transform temporary rect

Independently confirmed local rectangle starts at EBP-10/-C/-8/-4. 7C1E6E starts parent composition after optional dynamic-child rect; node identity in EDI. This is the correct point to modify temporary x before parent composition. Raw object fields change earlier by original variable/animation logic; do not wrap whole function with persistent writes. Map shares this entry but child-specific virtuals must not be misinterpreted as Map geometry getters.

Unknown nodes should stay unchanged. Split wrappers need explicit builder-time replacement (true width800,height600; upstream's600,800 is transposed) or their own proven traversal-frame hook. No support claim based merely on names if Split bypasses Transform.

## Additional renderer pairing and clip checks

Projection setup caller7AE6B0 is referenced by function table at9354C0; adjacent slot9354C4 points7AD3B0. The first saves original render view at+67C then installs HUD view+678 on renderer+680, while the second restores saved view through renderer virtual+44. Both also call registered `QuadDrawer` (string935270) begin/end-like virtuals. This is strong evidence of **per render-pass setup/teardown**, not initialization-only, though generic virtual call-site frequency is not yet independently traced. Useful integration boundary: hook exact directcall7AE6B9 to refresh width before original projection setup; do not infer caller address from arbitrary assumed vtable base9354A0 (no direct reference to that base was found).

Map drawing/visiting confirmed:930188+50=82D2D0,+54=82D340,+58=7C1D90, all shared Transform methods. Hence update-only hook is insufficient; three traversal paths require identical geometry policy.

Root vtable94E5C0 +50=82BC30,+54=82BC60,+58=82BCB0. All forward the caller's rectangle unchanged; no root-local800x600 constant/intersection. Root update callback+64=635F60 is `mov al,1;ret10`; root draw callback+68=4D2AB0 is `ret14`. Root node itself therefore does **not** impose800x600 clipping or reject hits outside it.

Transform draw82D340 builds local combined rectangle, passes to own+68 and child's+54, preserves original parent rect for sibling. No parent-intersection calculation in this routine. Transform update7C1D90 checks point versus its **own combined** rect; resulting bool feeds state/animation838FB0, but child+58 is still invoked with combined rect. Thus moving a selected Transform/split subtree beyondx0..800 is not automatically rejected at these Root/Transform levels. This is not a blanket proof of every leaf shader's clip rules; native leaf-specific clipping remains a separate domain.

## Authorized RenderDX9 pair (new user attachments; static only)

See `lifecycle_evidence_renderers.json` for full SHA256, SizeOfImage, timestamps and eleven finite code/vtable windows. Both files export initDll RVA74470 and deinitDll RVA74910, and all eleven inspected windows match exactly (not a claim all DLL contents match). Actual windows must account for PE relocations when checked in live memory.

**Object chain is closed:** BF2 at45472C builds string89807C=`Renderer`, queries manager+48, stores returned object into9A557C at45474F. DLL100522C0 registers `Renderer` (101E7210) via global1023D098; registration10052390 associates `dice.hfe.dx9rend.Renderer` with factory10052120. Factory allocates8E0 then calls1002DC40, which calls base1000B810 and sets primaryvptr101E0468. Query10033490 returns originalthis (no interface-subobject displacement) for matching Renderer IDs. Vtable+48=C9C0 returns[this+F8] currentview.

**Actual size fields:**1000A9FD setsEBX=this+24 and passes it as D3DPRESENT_PARAMETERS to IDirect3D9::CreateDevice at1000AA1A (IDirect3D9+40), outputdevice=this+C.1000ABC4 passes the same block to IDirect3DDevice9::CreateAdditionalSwapChain(+34). Thus this+24/28 are BackBufferWidth/Height, not guessed window client dimensions.

**Lifecycle:**1000A3D0 clears14DWORDs=56B atthis+24 then fills presentation params. Fullscreen1000A45A..47B takes modewidth/height fromuint16+ A4/A6 into+24/28; windowed initially leaveswidth/heightzero for Direct3D to derive and write back. Runtime must rejectnonpositive/uninitialized sizes, not divide byzero or silently useClientRect. Mode change renderer virtual+10=1000B6D0 updates modeA0, updates viewviewport, calls1000A3D0 then10009A70; latter drives reset10009930, which passes **this+24** todevicevirtual+40=Reset. Initialpreparecall1000B004 thendispatches1000A650(fullscreen) or1000A890(windowed) CreateDevice. These paths are byte-identical in the two authorized files.

## Candidate Split wrappers review

Read-only review of current native_layout.hpp against8358B0/F0/5940 found argumentorder/child/sibling semantics matching. Visit calls `visitor[2](context,node+8,parent,state)` then `visitor[1](context,node+4,parent,state)`. Drawchild+54 precedes base82BC60 with originalparent. Updatechild+58false returns immediately; otherwise base82BCB0 receives originalparent. A 20B rectangle is evidenced by parent+10 reads in82D2E1,82D34F,7C1E79; fifthDWORD is not an inventedread. The two mini targetX hook sites77D178/77D1EC are originalFLD beginnings after a nativegettercall, with previous exponent intermediates already popped/stored; no known live x87 operand crosses their helpercall.
