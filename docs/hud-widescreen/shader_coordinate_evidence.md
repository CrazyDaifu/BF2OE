# Mode 2: shader coordinate-domain evidence (2026-10-23)

Scope: read-only static analysis of canonical BF2 1.50 and the two newly user-authorized renderer DLLs. No DLL execution, game mutation, production change, or EXE build. Addresses below are preferred-base VAs; relocation must be applied at runtime.

## Useful conclusions

1. **The standard Picture's ancestor translation is already baked into CPU vertices.** It is not a per-node World matrix.
2. **QuadDrawer World is not assumed identity.** It is explicitly bound from the active HUD camera; View is explicitly identity. A shared parent translation cannot simply be treated as a post-shader screen translation.
3. **CPU clipping precedes the textured shader's 0.75 x shrink.** Changing Picture Transform rects for shader inversion changes clipping input as well as geometry. Matching text, background, and hit tests therefore needs separate logical and submitted-vertex domains.
4. **PortedFont HPos is a separate font path, NOT the current HUD .dif path.** Follow-up below proves both .dif and .font HUD glyphs submit textured quads through MenuShader; current loaded HUD uses .dif exclusively.
5. This disproves a safe *ancestor-offset-only* Mode 2. It does **not** prove Mode 2 impossible. A late render-domain adapter can algebraically cancel the specific shrink without assuming anything about World, but requires reliable draw/technique classification and validation of custom shader branches.

## Correction to earlier naming

BF2 `0x935270` is ASCII `QuadDrawer`, **not a vtable**. `7AE6D7` and `7AD3BA` construct a service name, query it via service manager virtual+48, then call the returned object. The renderer's actual QuadDrawer primary vtable is `1020B640`, installed by ctor `1008B8E0` at `1008B8F3`.

Its relevant slots:

| Offset | Function | Role established by callsites |
|---|---|---|
| +10 | 1008CFD0 | flush queued geometry |
| +14 | 1008B6D0 | begin shader state |
| +18 | 1008BC10 | clear batch / apply state |
| +1C | 1008B710 | end shader state |

## Standard Picture chain

- BF2 Picture ctor `7ACF30` installs vtable `935128`.
- Its +54 is inherited traversal `82BC60`; this calls virtual+68, Picture leaf `7ACAB0`.
- Transform traversal `82D340` adds ancestor rect x/y and node offsets (`82D357..82D378`), copies node w/h, and passes the composed local rect to the child (`82D3EF..82D401`).
- Picture `7ACAB0` calls packet constructor `7732D0` with its received rect and clip argument.
- `773362..7733B9` computes x, x+w, y, y+h, z and writes four vertices at packet+40,+60,+80,+A0. Packet[0] holds the clip pointer supplied as second constructor argument.
- Optional Picture rotation `800BE0` acts on this packet; the simple TVFrame ancestry has no such rotation.
- Submission `82D790` calls draw context virtual+88 when no effect context exists, otherwise effect context virtual+50. The exact dynamic draw-context vptr bridge is not yet established in this bounded pass; do not label it the renderer's main vtable.

## Renderer submission, clipping, and World

- Texture submission `10089190` / `100891F0` calls `1008BC80` on registered QuadDrawer `10247C38`.
- `1008BC80..1008BD0B` subtracts **0.5** from each x and y (constant `101DD4F0`, independently read in both DLLs).
- `1008BFA6` checks packet[0]. Null goes to six-vertex assembly (`1008BFB3..1008C1B4`); non-null enters CPU four-edge polygon clipping at `1008C1B5`.
- `1008C5FE..1008C677` compares vertex x/y with clip.x/clip.y/clip.x+w/clip.y+h. Following loops interpolate crossing vertices/attributes. This is before GPU shader execution.
- Flush `1008D0EA..1008D19A` locks and copies queued 44-byte vertices into GPU buffer, chooses `QuadWithTexture` and applies pass selected by batch state. `1008BA90` assigns pass 0 without texture, 1 with texture, 2 with mask.
- Shader handles initialized at `1008B410`:
  - object+1C = `matWORLD` (string `1020B5F8`)
  - object+20 = `matVIEW` (`1020B5F0`)
  - object+24 = `matPROJ` (`1020B5E8`).
- `1008BBB9..1008BC00` obtains active renderer camera (`renderer virtual+48`), sets matWORLD from camera virtual+64, sets matVIEW from `100798D0`, matPROJ from camera virtual+6C.
- `100798D0..1007997F` constructs and returns a static 4x4 identity matrix. This proves **View**, not World, identity.
- BF2 HUD pass `7AE6B9` calls projection setup `7AD450`; `7AE6C0` calls camera matrix setup `7AD6D0`; `7AE6D4` installs the HUD view. `7AD6D0` creates a matrix, applies 180-degree operation and translation then sets camera virtual+60. Thus assuming a permanently identity World would contradict the actual setup chain.

## PortedFont path (not the current .dif HUD glyph path)

- Standard TextNode ctor `7C24E0` installs `9360C0`, whose draw +68 is `7D39B0`.
- `7D39EC..7D3A0F` forwards composed rect (with y adjustment) into `838460`, which calls text style virtual+4C. The style-to-renderer bridge is not fully established here; do not claim every text variant uses the same font subclass.
- Renderer PortedFont function `100882B0` is referenced in vtable at `1020AF6C`. It obtains active camera virtual+14 viewport rect; computes `kx=2/width`, `ky=2/height` from rect+8/+C.
- At `10088444..10088463` it writes `HPos.x=kx*x-1`, `HPos.y=1-ky*y`; w=1. Glyph geometry follows the same formula. This final path uses no MenuShader World/Proj transform.
- PortedFontShader `HPosVS` returns the input HPos unmodified.

## Consequences and candidate compatible design

For ordinary textured shader branch, let S scale x by .75 and M be the actual World*View*Proj. Result is `p S M`. An ancestor translation t baked into p is therefore also scaled, whereas font HPos generation is independent of S. Untextured MenuShader uses `p M`. One uniform parent shift is not enough to guarantee all leaf types move equally. **Correction:** current .dif HUD glyphs use the textured MenuShader path too; this font-vs-picture counterexample concerns PortedFont, not those .dif text nodes. The textured-vs-untextured difference remains.

A mathematically clean candidate is:
1. Establish one logical layout and hit-test coordinate domain (the native canvas path already implements this).
2. Keep clipping in that domain.
3. **After clipping**, before GPU submission, for positively identified shrink-applying textured/masked vertices apply `p' = p S^-1`.
4. Existing shader then computes `p' S M = p M`, irrespective of nonidentity World. Leave font and untextured vertices alone. Leave UV, color, alpha and fade unchanged.

This is a candidate design, NOT implemented or game-validated. It requires ownership-safe access to final geometry and correct batch classification. It cannot blindly modify the shared dynamic vertex buffer or every textured draw: that would affect non-HUD/other effects.

Current custom shader branches complicate classification:
- alpha==.01 bypasses the shrink and forces alpha=1 (never use this as a new marker; do not alter blood opacity).
- alpha==.49 and position-dependent chat/other branches change placement after the shrink.
- masked path always shrinks but should still be identified by actual technique.
- additional position-dependent rotations must be assessed, not assumed to commute with a new canvas/layout.

Full-screen blood and TV decorative frame remain semantic stretch policies; reticles/text must not be grouped with them. For a confirmed full-screen Picture, late inverse shrink preserves the original image/fade more accurately than changing alpha or guessing a texture-width patch. CPU clipping and half-pixel treatment must remain consistent.

## Narrow remaining evidence needed (not a broad scan)

For a production Mode 2 adapter, establish the **actual draw classification tuple** for one canonical textured Picture, its text sibling, and one confirmed full-screen frame during the HUD pass: Picture drawContext vptr, effect-context presence, chosen texture/mask pass, packet clip rect, and final pre-GPU vertex range. The static pass already established what each domain does; the unresolved bridge is which of those branches the live node takes (particularly cached/effect-context nodes and customized shader branches). A bounded debugger trace of these existing seams, without modifying opacity or executing uploaded DLLs in this workspace, is sufficient. If the original package's standard draw-context vtable can be identified from its factory, the canonical Picture bridge can also be completed statically; do not extrapolate that to all modded nodes.

## Cross-DLL validation

Read-only byte comparison found these windows identical between original and ShaderRedux DLLs:
`8B410:190`, `8BA90:374`, `8BC80:140`, `8C5B6:210`, `798D0:176`, `8D0EA:220` (RVA:length).
Both contain half-pixel constant .5 at RVA1DD4F0. This establishes the listed shared mechanism, not identity of every renderer behavior or shader source actually mounted in game.

## Reproduce

`PYTHONPATH=/tmp/bf2oe495-python python hud-widescreen-review/shader_coordinate_evidence.py {exe|redux|stock} d VA LENGTH`
Other script commands: `s STRING`, `r ABSOLUTE_VA`, `v VTABLE_VA`. The script only reads the three authorized binary inputs.

## Delivery decision / smallest next experiment

**Ship the real native mode; keep Mode 2 unavailable in this build.** The missing fact is no longer “where does x live”; it is **the active node→batch/pass→compiled shader identity association**. DLL hashes alone do not identify the mounted/compiled FX. A late vertex adapter cannot safely decide whether .75 is actually applied, whether a packet participates in the custom chat branch, or whether a batch mixes exempt and ordinary geometry merely from renderer identity.

Small fixed-profile experiment (not a production feature, no GPU readback loop):
- Pin one exact mounted PortedMenuShader source/compiled profile and the supplied renderer identity; reject unknown profiles.
- In one HUD pass, capture one named ordinary Picture and its text sibling, one TVFrame, and the already-relocated message group. Record draw-context/effect-context identity, packet clip pointer/rect, texture/mask pass, World/Proj, and the queued vertex interval *before* flush. This is a single bounded trace artifact, not many new persistent hooks or cross-frame node caching.
- A semantic tag, if introduced experimentally, must be transient call-scoped metadata owned by the adapter, **never** color/alpha or a persistent raw node pointer. Prove whether it survives clipping and batching sufficiently to select the final interval; do not assume it does.
- For the confirmed ordinary and full-screen intervals test the algebraic late inverse on a copied or exclusively owned submission buffer. Preserve shader-special message intervals unchanged. If a batch combines differently classified ranges, split only that known batch or abandon that seam; do not alter global shader constants for the whole batch.
- Compare image bounds, text anchor, visible clip edge, and click region; compare TV/blood UV and alpha fade. This simultaneously establishes the only remaining association and validates ownership/scope.

Possible seam is immediately after CPU clipping's final vertex emission and before `1008D0EA` uploads the queue. Data owner is QuadDrawer (queue base object+64, count+60, stride44). **This is a candidate, not an injection-ready verified hook**: final emission paths and semantic range association need the bounded trace above. Intervening only at flush would lose per-node identity and risk mixed-batch changes. This is why simply adding one global multiplier at flush is rejected.

The fixed800-projection alternative still requires leaf-specific text placement, logical clip/hit correspondence, and custom shader branch preservation. It is not a smaller proven implementation than the shared native logical canvas plus a profile-specific late adapter, so no additional unverified hook set is proposed here.


## Mode 1 follow-up: actual HUD .dif fonts use the SAME projection as pictures

This corrects the earlier overbroad interpretation of PortedFont. Looking at its shader alone does not identify the TextNode font implementation.

### Camera getters/setter are distinct (not themselves a bug)
Renderer camera vtable `1021C968`: +50=`101C2DD0` writes this+34 viewVolumeWidth and dirty flags; +54=`101C2E10` reads this+34. +14=`101C2B70` returns this+8 viewport, whose width/height are this+10/+14. Therefore projection-width setter does not directly overwrite the font HPos viewport denominator. This would matter only if the current HUD selected that PortedFont path.

### Actual file-type dispatch and glyph draw
- BF2 draw context ctor `7AF010` installs vtable `935410`. Its +70 glyph draw is `7AE850`, +74 glyph metrics is `7AE880`, +80 font load is `7AEBB0`, +88 picture submit is `7AD180`. The latter forwards packet to texture virtual+1C, completing the canonical Picture submission bridge previously left unidentified.
- Font loading calls `7D3840`: extension string `939A68` is `font`; `939A64` is `dif`.
- `.font`: `7D5440` atlas loader calls ctor `7D5200`, installs vtable `939F10`; glyph +4=`7D5250`. At `7D527E..7D5282`, this passes the existing geometry packet plus glyph UV bounds to texture virtual+18.
- `.dif`: `7D4E10` loads a texture and creates font object with vtable `939ED0` at `7D4F5F`, texture at font+24 and descriptor at +28. Glyph +4=`7D4FA0`. At `7D5076..7D509F` it adjusts glyph right-edge packet coordinates (+60/+80); `7D50A5..7D50BB` passes packet and UV bounds to texture virtual+18.
- Texture virtual+18 is `100891F0`, forwarding into `1008BC80` QuadDrawer. Thus these glyphs follow the **same MenuShader camera World / identity View / projection** as Picture; not `PortedFontShader.HPosVS`.
- `7AE850` resolves the explicit/default font, then calls its virtual+4 with character id and existing packet. The remaining upper TextStyle-to-packet construction is being independently checked by the native agent.
- Layout agent verified the actually loaded Menu_server graph has 20 normalized font paths and every one ends `.dif`, including ammo, chat, tickets, squad, deployment and commander text. No loaded .ttf/.otf request was found.

**Result:** the alleged Mode 1 mismatch “Picture divides by C but all HUD text still divides by 800” is not supported and is inapplicable to these verified .dif fonts. No PortedFont viewport patch should be added to fix that imagined mismatch. Mode 1 still needs normal game validation, and the TextStyle upper-chain check must be recorded, but the .dif glyph submission is definitively the same projection domain as images.
