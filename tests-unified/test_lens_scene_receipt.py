"""Run in a Windows desktop session with x86 MSVC and D3D9 HAL."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import function, vc_environment


def main():
    source = (ROOT / "lens-mvp/source/component.cpp").read_text(encoding="utf-8-sig")
    initialize = function(source, 'BOOL __cdecl BF2OELensMVPInitialize(')
    hud_gate = r'if\s*\(okay\s*&&\s*\(effects\s*&\s*bf2oe_lens_effect::ComponentFlags\)\)\s*\{'
    assert re.search(hud_gate + r'\s*reticleScopeInstalled\s*=\s*bf2oe_hud_reticle::install', initialize)
    consume = function(source, 'bool Device::consume_aperture(')
    clip = function(source, 'bool Device::publish_aperture_clip(')
    late_side = function(source, 'void Device::capture_late_side_clip(')
    assert 'publish_aperture_clip(mask,domain,current,key,sight,sidePane,clipSource)' in consume
    assert '(configuredEffects&bf2oe_lens_effect::AdsReticleClip)' in clip
    assert 'clip_matches(sight,sidePane)' in clip and 'if(clipSource)clipModel=*clipSource;' in clip
    assert 'lateSideCapture' in late_side and 'lateSideBounds' in late_side
    assert not any(name in late_side for name in ('consume_aperture(', 'render_gpu_data(', 'effect_query('))
    clear = function(source, 'HRESULT Device::Clear(')
    assert 'finish_shaderredux_world_clear(native,entered)' in clear
    assert 'modelPass.boundary(auxiliary,native,verifiedWorld)' in clear
    temp = ROOT.parents[3] / "temp" if ROOT.parent.name == "BF2OE-5.2.0" else ROOT / "temp"
    temp.mkdir(exist_ok=True)
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(prefix="lens-receipt-", dir=temp) as td:
        d = Path(td)
        env.update(TEMP=td, TMP=td)
        subprocess.run([compiler, "/nologo", "/LD", "/MT", "/EHsc", "/std:c++17", "/utf-8",
                        str(Path(__file__).with_name("lens_scene_receipt.cpp").resolve()),
                        str(ROOT / "lens-mvp/source/R6BridgeX86.cpp"), "/Fe:scene.dll", "/link",
                        "/EXPORT:Run=_Run@16", "d3d9.lib", "user32.lib", "ole32.lib", "windowscodecs.lib"],
                       cwd=d, env=env, check=True)
        subprocess.run([Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe", str(d / "scene.dll")+",Run"],
                       cwd=d, env=env, check=True, timeout=45)
        result = (d / "scene-test.txt").read_text().splitlines()
        assert result == ["policy=0", "stockHeatShader=0", "Reset=0", "ResetEx=0"], result
        events = [dict(re.findall(r"(\w+)=(\S+)", line)) for line in
                  (d / "BF2OE/logs/BF2OE.LensMVP.log").read_text().splitlines() if "stage=lens_Reset" in line]
        assert len(events) == 16
        for a,b in zip(events[::2],events[1::2]):
            assert a["stage"].replace("_request","_return")==b["stage"]
            assert all(a[k]==b[k] for k in ("PID","processStartFileTime","deviceEpoch","attempt","tid","wrapperDevice","device","nativeDevice"))
            assert int(a["qpc"])<=int(b["qpc"])
            assert int(b["generation"])==int(a["generation"])+(int(b["hr"],16)==0)
        assert int(events[7]["hr"],16)!=0
        frames=json.loads((d / "f6.json").read_text())["frames"]
        heat,palette,highlight=[frame["diagnostic"]["thermal"] for frame in frames]
        assert heat["maskReady"] and heat["worldMaskSubmitted"] and not heat["paletteOnlySubmitted"]
        assert palette["compositeSubmitted"] and palette["paletteOnlySubmitted"] and not palette["worldMaskSubmitted"]
        assert highlight["highlightSubmitted"] and highlight["worldMaskSubmitted"] and not highlight["paletteOnlySubmitted"]
        assert frames[0]["sceneReceipt"]["lensEvidence"]["eligiblePixels"] is None
        assert frames[1]["adsElapsedTicks"]==0 and not frames[1]["firstObservedValid"]
        assert frames[2]["firstObservedValid"] and frames[2]["firstObservedValidMs"]==17
        sample=frames[2]["sceneReceipt"]["lensEvidence"]
        assert sample["materialSlots"]==[0,None,13,None]
        assert sample["boundsCenter"]==[25,35.5] and sample["channel"]==5 and sample["eligiblePixels"]==321
        f6=frames[0]["sceneReceipt"]
        f7=json.loads((d / "f7.json").read_text())
        assert f7["apertureProbe"]["bounds"] is None and not f7["apertureProbe"]["colorApplied"]
        assert f7["modelZoomStage"]=="not_attempted"
        assert f7["selectedMask"]["status"]=="not_selected" and f7["selectedMask"]["bounds"] is None
        assert f6["maskStage"]=="none" and f6["candidateOrdinal"]==f6["maskOrdinal"]==f6["supportDraws"]==0
        assert f7["apertureProbe"]["model"]["projection"] is None
        assert f7["apertureProbe"]["association"]=="no_geometry"
        assert f7["apertureProbe"]["withinConfiguredExtent"] is None
        assert not f7["apertureProbe"]["opticConfirmed"] and f7["existingLensSubmissions"]==0
        assert f6==f7["sceneReceipt"] and f6["target"]=="primary" and f6["alphaAfterClear"]==1
        assert f6["modelTiming"]==dict(weapon=77,zoom=55,level=1,displayedLod=0,mixed=0,
                                       poseQpc=100,matchQpc=111,submitQpc=114)
        assert f6["wrapperDevice"]==int(events[3]["wrapperDevice"],16)
        assert f6["clearTid"]==f6["tid"] and f6["clearQpc"]>=f6["qpc"]
        assert f6["waterPhase"]=="unknown" and f6["fireBeforeBoundary"]==1 and f6["fireAfterBoundary"]==2
        lights=next(v for v in f7.values() if isinstance(v,list) and v and "clearCountAtDraw" in v[0])
        assert lights[0]["lastClearHrAtDraw"] is None and lights[1]["lastClearHrAtDraw"]==0x80004005
        print("PASS: stock PS2 heat selection, 5 Reset (including failure/retry), 3 ResetEx, "
              "primary and auxiliary Present, debug hotkey gate, V1 optical offscreen proof, HUD scope, ultrawide/4K budget, F6/F7")


if __name__=="__main__":
    main()
