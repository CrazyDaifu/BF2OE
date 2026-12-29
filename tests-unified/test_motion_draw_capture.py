"""Ctrl+F10 path through the actual scope, owner checks and capture on hidden D3D9."""
from pathlib import Path
import json
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
CORE = ROOT / "lens-mvp/source"
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import function, vc_environment
sys.path.insert(0, str(ROOT / "diagnostics"))
from analyze_motion_draws import analyze, native_intervals


def fixture():
    source = (CORE / "component.cpp").read_text(encoding="utf8")
    bridge = (CORE / "R6BridgeX86.cpp").read_text(encoding="utf8")
    def boundary(route):
        pos = source.index('motionSchedule.boundary(auxiliary,' + route)
        return source[source.rindex("if(", 0, pos):source.index(";", pos)+1]
    draw = source[source.index("unsigned motionSubset=0"):source.index("// Exactly one unchanged native lens draw")]
    return (Path(__file__).with_suffix(".cpp.in").read_text(encoding="utf8")
            .replace("@HAND@", function(bridge, "bool ScheduleHandDraw("))
            .replace("@V1@", boundary("native")).replace("@RENDERER@", boundary("hr"))
            .replace("@DRAW@", draw))


def main():
    env, compiler = vc_environment()
    scratch = ROOT.parents[3]/"temp" if ROOT.parent.name=="BF2OE-5.2.0" else ROOT/"temp"
    scratch.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch, prefix="motion-draw-") as folder:
        d = Path(folder)
        env.update(TEMP=folder, TMP=folder)
        if len(sys.argv)>1:
            data=Path(sys.argv[1]).read_bytes()
            (d/"shader.h").write_text("alignas(4) const BYTE shaderCode[]={"+",".join(map(str,data))+"};")
        else:
            fxc=sorted(Path("C:/Program Files (x86)/Windows Kits/10/bin").glob("*/x64/fxc.exe"))[-1]
            (d/"test.hlsl").write_text("column_major float4x3 MatBones[26];"
                "float4 main(float4 p:POSITION0,float4 i:BLENDINDICES0):POSITION0"
                "{return float4(mul(p,MatBones[(int)i.x]),1);}")
            subprocess.run([fxc,"/nologo","/T","vs_3_0","/Fh","shader.h","/Vn","shaderCode","test.hlsl"],
                           cwd=d,env=env,check=True)
        # Read the same rows synchronously instead of writing to a game log.
        capture = (CORE/"motion_schedule_capture.hpp").read_text(encoding="utf8")
        (d/"capture.hpp").write_text(capture.replace("class Capture {","class Capture { public:"),encoding="utf8")
        (d/"fixture.cpp").write_text(fixture(),encoding="utf8")
        subprocess.run([compiler,"/nologo","/LD","/O2","/MT","/std:c++17","/utf-8","/EHsc",
                        "/I"+str(CORE),"fixture.cpp","/Fe:fixture.dll","/link","/machine:x86",
                        "/NOIMPLIB","/EXPORT:Run=_Run@16","d3d9.lib","user32.lib","ole32.lib","windowscodecs.lib"],
                       cwd=d,env=env,check=True)
        subprocess.run([Path(os.environ["WINDIR"])/"SysWOW64/rundll32.exe","fixture.dll,Run"],
                       cwd=d,env=env,check=True,timeout=40)
        lines=(d/"out").read_text().splitlines()
        assert lines and not lines[0].startswith("FAIL"), lines
        header,*rows,summary=map(json.loads,lines)
        assert header["pid"] and header["processStartFileTime"] and header["drawSampleVersion"]==1
        assert rows[0]["preDrawHierarchy"][0]["dip"]==[4,0,0,3,0,1]
        assert header["paletteConsumed"]=="unknown" and header["movementVersion"]==1
        parts=rows[0]["native"]["gunParts"]
        assert parts["lod"]==1 and parts["splitMask"]==128 and parts["after"][0][:4]==[7,0,0,.125]
        assert rows[2]["native"]["gunParts"] is None
        move=rows[0]["native"]["movement"]
        assert move["sprintStep"]["requested"] is None and move["sprintStep"]["result"]==43
        assert move["plays"][0]["instance"]==42 and move["plays"][0]["start"]==-1
        event,pose=move["weights"]
        assert event["path"]=="event" and event["eventFactor"]==.125 and event["selected"]==.5
        assert pose["path"]=="pose" and pose["source"]==42 and pose["instance"]==43
        assert "eventFactor" not in pose
        limited=rows[1]["native"]["movement"]
        assert limited["sprintStep"] is None
        assert len(limited["plays"])==8<limited["playCount"]
        assert len(limited["weights"])==12<limited["weightCount"]
        assert rows[2]["native"]["movement"] is None
        assert len(rows)==13 and summary["presentWithLocalMeshWitness"]==4
        assert [i for i,r in enumerate(rows) if r["drawWitness"]]==[0,1,2,10]
        assert [r["captureRoute"] for r in rows[:3]]==["forwarded_passthrough","renderer_passthrough","renderer_native"]
        assert rows[3]["nearClears"]==0 and rows[4]["captureRoute"]=="multiple_boundaries"
        assert rows[5]["targetMisses"]==1 and rows[6]["ownerMisses"]==1
        assert rows[7]["drawFailures"]==1 and rows[8]["handMatches"]==0
        assert rows[9]["matchedTokens"]==0 and rows[10]["drawSamplesLost"]==0 and len(rows[10]["preDrawHierarchy"])==10
        assert rows[11]["nearClears"]==0 and rows[12]["targetMisses"]==1
        assert [x["serial"] for x in rows[0]["preDrawHierarchy"]]==[10,11]
        assert rows[0]["native"]["hierarchy"]["serial"]==12
        assert all(r["consumedHierarchy"] is None and r["reuse"] is None for r in rows)
        assert header["timingVersion"]==1
        t=rows[0]["native"]["timing"]
        assert t["gateAtUpdate"]==1 and t["gateAtPresent"]==0 and t["entryQpc"]==2**32+2
        assert t["entered"]==3 and rows[2]["native"]["timing"] is None
        assert header["paletteMatchVersion"]==1
        samples=[x["paletteMatch"] for x in rows[10]["preDrawHierarchy"]]
        assert [e["status"] for e in samples]==["current_match","older_match","older_match","ambiguous",
            "split_candidates","unmatched","unmatched","history_gap","current_match","current_match"],samples
        assert samples[1]["serial"]==10 and samples[1]["update"]==100 and samples[1]["latestUpdate"]==101
        assert samples[1]["tableMatches"]==1 and samples[1]["sameSlots"]==0
        assert samples[2]["tableMatches"]==samples[2]["matches"]==4 and samples[2]["sameSlots"]==2**18-1
        assert samples[3]["matches"]==3 and samples[5]["tested"]==4 and samples[6]["tested"]==1
        assert rows[1]["preDrawHierarchy"][0]["paletteMatch"]["status"]=="no_shader"
        assert not list(analyze({}, rows))
        records=list(analyze(header, rows))
        assert records[1]["repeatCandidate"] and records[1]["ageH"]==1
        assert records[1]["tableMask"]==1 and not records[1]["tableEqualsDevice"]
        assert records[6]["tableEqualsDevice"] and records[6]["ageH"]==2
        assert "candidateH" not in records[7]
        first,second=rows[0]["preDrawHierarchy"]
        a=dict(rows[0],preDrawHierarchy=[first])
        b=dict(a,attempt=2,preDrawHierarchy=[second])
        assert list(analyze(header,[a,b]))[-1]["repeatCandidate"]
        for change in (dict(attempt=3),dict(captureThread=0),dict(drawFailures=1)):
            assert "repeatCandidate" not in list(analyze(header,[a,dict(b,**change)]))[-1]
        delayed=dict(first,probeStart=second["probeStart"],qpc=second["qpc"],
                     paletteMatch=dict(first["paletteMatch"],latestUpdate=101,updateQpc=second["hierarchyQpc"]))
        event=list(analyze(header,[a,dict(b,preDrawHierarchy=[delayed])]))[-1]
        assert event["updateAdvanced"] and event["updateAfterH"] and event["noNewHierarchy"]
        stats=dict(adjacent=0,updateOnly=0,neitherAdvanced=0,updateAfterH=0)
        base=a["native"]["hierarchy"]
        def present(i, serial):
            return dict(a,attempt=i,beginQpc=10*i,native=dict(a["native"],
                update=dict(base,serial=i,qpc=10*i-2),hierarchy=dict(base,serial=serial,qpc=10*serial-1)))
        history=[present(1,1),present(2,2),present(3,2),present(4,2),present(6,2)]
        assert list(native_intervals(history,1000,stats))==history
        assert stats["singleStep"]==1 and stats["medianMs"]==1 and stats["adjacent"]==3
        assert stats["longestUpdateOnly"]==2 and stats["hierarchyAgeMs"]==21 and stats["last"]==4
        evidence=[]
        for j,row in enumerate(history):
            q=dict(t,entered=j>0,returned=j>0,entryThread=base["thread"],returnThread=base["thread"],
                   entryUpdate=2,returnUpdate=2,entryQpc=18 if j else 0,returnQpc=19 if j else 0,gateAtUpdate=1,gateAtPresent=1,
                   comparedHierarchy=2,paletteDifferent=1)
            row["native"]["timing"]=q
        list(native_intervals(history,1000,stats,evidence.append))
        assert evidence[0]["entryToReturnMs"]==1 and evidence[0]["hToPresentMs"]==1
        assert evidence[1]["gap"]=="noEntryGateSet" and evidence[1]["paletteAtUpdate"]=="different"
        assert not evidence[1]["witnessAfterUpdate"] and len(evidence)==3
        history[2]["preDrawHierarchy"]=[dict(first,serial=2,hierarchyQpc=19,probeStart=28,qpc=29,
            paletteMatch=dict(first["paletteMatch"],latestUpdate=3,updateQpc=28))]
        history[2]["native"]["timing"].update(returned=2,proofMiss=1)
        history[3]["native"]["timing"]["markLoss"]=1
        evidence.clear()
        list(native_intervals(history,1000,stats,evidence.append))
        assert evidence[-1]["gap"]=="proofMiss" and len(evidence)==2
        assert evidence[-1]["witnessAfterUpdate"] and evidence[-1]["alignedDraws"][0]["hToProbeMs"]==9
        assert evidence[-1]["alignedDraws"][0]["preDrawToPresentMs"]==1
        print("PASS 13 D3D9 intervals, pre-draw H10/H11 vs Present H12, no game or Present")


if __name__=="__main__":
    main()
