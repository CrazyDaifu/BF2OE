"""R173 isolated joint Reset test. No product hooks, executable build or game access."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TESTS = ROOT / "work/hud-product/component/tests"
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import function, vc_environment


def main():
    temp = ROOT.parents[3] / "temp" if ROOT.parent.name == "BF2OE-5.2.0" else ROOT / "temp"
    temp.mkdir(exist_ok=True)
    env, compiler = vc_environment()
    lens = (ROOT / "lens-mvp/source/component.cpp").read_text(encoding="utf-8-sig")
    methods = [function(lens, sig) for sig in ("void Device::begin_reset(", "void Device::finish_reset(",
                                             "HRESULT Device::Reset(", "HRESULT Device::ResetEx(")]
    if "--hal" in sys.argv:
        return hal(temp, env, compiler, methods)
    capture = (ROOT / "lens-mvp/source/live_mask_capture.hpp").read_text(encoding="utf-8-sig")
    depth_guard = capture[capture.index("    const HRESULT dh="):capture.index("    if(!check(targets[0].p->GetDesc")]
    scene = (ROOT / "lens-mvp/source/scene_receipt.hpp").read_text(encoding="utf-8-sig")
    hud = (TESTS / "corrective_apply_test.cpp").read_text(encoding="utf-8-sig")
    hud = hud[:hud.index("static void quarantineCase(")]
    fake = (TESTS / "fake_d3d9/d3d9.h").read_text(encoding="utf-8-sig")
    assert fake.count("++draws;lastStart=start;") == 1
    fake = fake.replace("++draws;lastStart=start;", "if(onDraw)onDraw();++draws;lastStart=start;")
    fake = "static void (*onDraw)()=nullptr;\n" + fake
    template = Path(__file__).with_suffix(".cpp.in").read_text(encoding="utf-8")
    template = template.replace("@@DEPTH@@",depth_guard).replace("@@SCENE@@",scene[scene.index("struct Domain {"):])
    with tempfile.TemporaryDirectory(dir=temp,prefix="joint-reset-") as td:
        d=Path(td)
        (d/"d3d9.h").write_text(fake,encoding="utf-8")
        (d/"joint.cpp").write_text(hud+template.replace("@@RESET@@","\n".join(methods)),encoding="utf-8")
        (d/"baseline__QuadWithTexture__tex__VS.bin").write_bytes(
            (TESTS/"fixtures/baseline__QuadWithTexture__tex__VS.bin").read_bytes())
        subprocess.run([compiler,"/nologo","/LD","/MT","/EHsc","/volatile:ms","/O2","/std:c++17","/utf-8",
                        "/I"+str(d),"/I"+str(TESTS),"joint.cpp","/Fe:joint.dll","/link","/machine:x86",
                        "/NOIMPLIB","/EXPORT:Run=_Run@16"],cwd=d,env=env,check=True)
        run=subprocess.run([Path(os.environ["WINDIR"])/"SysWOW64/rundll32.exe",str(d/"joint.dll")+",Run"],
                           cwd=d,timeout=30)
        if run.returncode:
            log=d/"assertions.txt"
            reason=log.read_text(errors="replace") if log.exists() else ""
            raise RuntimeError(f"joint reset DLL exited {run.returncode}: {reason}")
        result=(d/"result.txt").read_text(encoding="ascii")
        print(result,end="")
        if not result.endswith("PASS\n"):
            raise RuntimeError("joint reset fixture failed")


def hal(temp, env, compiler, methods):
    """Use the HUD probe's own hidden device. Never enter the game or call Present."""
    wrapper = Path(__file__).with_suffix(".cpp.in").read_text()
    wrapper = wrapper[wrapper.index("static void effect_scalar"):wrapper.index("@@RESET@@")]
    src = (TESTS / "windows_reset_probe.cpp").read_text(encoding="utf-8-sig")
    insert = r"""
#include <mutex>
#include "scene_receipt.hpp"
namespace isolated {
using Backend=IDirect3DDevice9;
enum class LensMode {Off,Normal,Force};
struct Device;
static Device* primarySceneDevice;
""" + wrapper + "\n".join(methods[:3]) + r"""
static HRESULT reset(Backend* real,D3DPRESENT_PARAMETERS* pp){
 static Device w{real,nullptr,real};
 const auto q=bf2oe_scene::now();
 const HRESULT status=w.Reset(pp);
 const auto& t=w.resetTrace;
 printf("pid=%lu creation=%llu tid=%lu device=%p attempt=%u generation=%u hr=%08x qpc=%llu..%llu\n",
  GetCurrentProcessId(),t.created,GetCurrentThreadId(),real,t.attempt,t.generation,unsigned(status),q,bf2oe_scene::now());
 if(status!=S_OK)return status;
 bf2oe_scene::Frame f;
 f.stamp(t,1,uintptr_t(real),uintptr_t(real));
 f.boundary(S_OK,bf2oe_scene::Snapshot::read(real));
 if(f.scene.depth||!f.back||f.scene.color!=f.back||f.recovery(t)||!t.waiting)
   throw std::runtime_error("unexpected depth / domain");
 return status;
}
}
"""
    assert src.count("r.device->Reset(&pp)")==2
    src = src.replace("int main(",insert+"\nint runProbe(").replace("r.device->Reset(&pp)","isolated::reset(r.device,&pp)")
    marker = "const bool first=trace.firstDraw(tid,dev,view,result,manager);"
    assert src.count(marker)==1
    src = src.replace(marker,marker+r"""
 printf("HUD tid=%lu device=%08x primary=%p viewport=%ux%u qpc=%llu observation=%llu first=%d\n",
        tid,dev,(void*)view.target,view.width,view.height,stampNow(),trace.observation,int(first));""")
    src = src.replace("void drawAndCheck(", "static unsigned long long stampNow(){LARGE_INTEGER v;QueryPerformanceCounter(&v);return v.QuadPart;}\nvoid drawAndCheck(")
    src += r"""
extern "C" void __stdcall Run(void*,void*,char*,int){
 FILE* log=nullptr;freopen_s(&log,"result.txt","w",stdout);
 FILE* err=nullptr;freopen_s(&err,"error.txt","w",stderr);
 char name[]="joint",path[]="vs.bin";char* argv[]={name,path,nullptr};
 int rc=runProbe(2,argv);
 printf("exit=%d\n",rc);fflush(stdout);fflush(stderr);
}
"""
    with tempfile.TemporaryDirectory(dir=temp,prefix="joint-hal-") as td:
        d=Path(td)
        (d/"hal.cpp").write_text(src,encoding="utf-8")
        (d/"vs.bin").write_bytes((TESTS/"fixtures/baseline__QuadWithTexture__tex__VS.bin").read_bytes())
        subprocess.run([compiler,"/nologo","/LD","/MT","/EHsc","/volatile:ms","/O2","/std:c++17","/utf-8",
                        "/I"+str(TESTS),"/I"+str(ROOT/"lens-mvp/source"),"hal.cpp","d3d9.lib","user32.lib",
                        "/Fe:hal.dll","/link","/machine:x86","/NOIMPLIB","/EXPORT:Run=_Run@16"],cwd=d,env=env,check=True)
        subprocess.run([Path(os.environ["WINDIR"])/"SysWOW64/rundll32.exe",str(d/"hal.dll")+",Run"],
                       cwd=d,check=True,timeout=40)
        result=(d/"result.txt").read_text(errors="replace")
        print(result,end="")
        if not result.endswith("exit=0\n"):
            raise RuntimeError((d/"error.txt").read_text(errors="replace"))


if __name__=="__main__":
    main()
