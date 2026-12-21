"""Exercise the V1 Clear policy in an isolated x86 DLL."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import vc_environment

FIXTURE = r"""
#include "shaderredux_world_clear.hpp"
#include <cstdio>

using namespace bf2oe_v1_clear;

namespace {
const Domain target{1,2,3,{0,0,1280,720,0.f,1.f},4};
unsigned checks=0;
#define REQUIRE(value) do {++checks;if(!(value))throw __LINE__;} while(0)

void verify_owner(State& state,std::uint64_t local,std::uint64_t provider){
    REQUIRE(state.begin(local,target));
    REQUIRE(!state.before(provider,S_OK,target));
    REQUIRE(state.seen());
    state.after(provider,S_OK,target);
    REQUIRE(!state.owned());
    REQUIRE(state.finish(S_OK,target)==Finish::OwnerVerified);
    REQUIRE(state.owned()&&!state.active()&&!state.seen());
}

void publish(State& state,std::uint64_t local,std::uint64_t provider){
    REQUIRE(state.begin(local,target));
    REQUIRE(state.before(provider,S_OK,target));
    state.after(provider,S_OK,target);
    REQUIRE(state.finish(S_OK,target)==Finish::Ready);
}

template<class Events>
void rejected(Events events,HRESULT actual=S_OK,const Domain& returned=target){
    State state;
    verify_owner(state,0,20);
    REQUIRE(state.begin(1,target));
    events(state);
    REQUIRE(state.seen());
    REQUIRE(state.finish(actual,returned)==Finish::Rejected);
    REQUIRE(state.owned()&&!state.active());
    REQUIRE(state.begin(1,target));
    REQUIRE(!state.before(22,S_OK,target));
    state.after(22,S_OK,target);
    REQUIRE(state.finish(S_OK,target)==Finish::Rejected);
    publish(state,2,23);
}

void test(){
    State state;
    REQUIRE(!state.active()&&!state.owned());
    REQUIRE(!state.before(1,S_OK,target));
    state.after(1,S_OK,target);
    REQUIRE(!state.seen()&&state.finish(S_OK,target)==Finish::Rejected);
    REQUIRE(state.begin(0,target));
    REQUIRE(!state.seen());
    REQUIRE(state.finish(S_OK,target)==Finish::Rejected);
    verify_owner(state,0,1);
    publish(state,1,2);
    REQUIRE(state.begin(1,target));
    REQUIRE(!state.seen());
    REQUIRE(state.finish(S_OK,target)==Finish::Rejected);
    publish(state,2,3);
    state.reset();
    REQUIRE(!state.owned()&&!state.active()&&!state.seen());
    REQUIRE(state.begin(2,target));
    REQUIRE(!state.before(3,S_OK,target));
    state.after(3,S_OK,target);
    REQUIRE(state.finish(S_OK,target)==Finish::Rejected);
    verify_owner(state,3,4);
    publish(state,4,5);
    State replacement;
    verify_owner(replacement,0,1);

    auto both=[](State& s){
        REQUIRE(s.before(21,S_OK,target));
        s.after(21,S_OK,target);
    };
    rejected(both,E_FAIL);
    rejected(both,S_FALSE);
    rejected([](State& s){REQUIRE(s.before(21,S_OK,target));});
    rejected([](State& s){s.after(21,S_OK,target);});
    rejected([](State& s){
        REQUIRE(s.before(21,S_OK,target));
        REQUIRE(!s.before(21,S_OK,target));
        s.after(21,S_OK,target);
    });
    rejected([&](State& s){both(s);s.after(21,S_OK,target);});
    rejected([&](State& s){both(s);s.reject();});
    rejected([](State& s){
        REQUIRE(s.before(21,S_OK,target));
        s.after(22,S_OK,target);
    });
    rejected([](State& s){
        REQUIRE(s.before(21,S_OK,target));
        s.after(21,S_FALSE,target);
    });
    rejected([](State& s){REQUIRE(!s.before(0,S_OK,target));});
    rejected([](State& s){REQUIRE(!s.before(20,S_OK,target));});
    rejected([](State& s){REQUIRE(!s.before(21,S_FALSE,target));});

    Domain others[11];
    for(auto& other:others)other=target;
    others[0].device++;
    others[1].thread++;
    others[2].color++;
    others[3].depth++;
    others[4].viewport.X++;
    others[5].viewport.Y++;
    others[6].viewport.Width--;
    others[7].viewport.Height--;
    others[8].viewport.MinZ=.1f;
    others[9].viewport.MaxZ=.9f;
    others[10].color=0;
    for(const auto& other:others){
        rejected([&](State& s){REQUIRE(!s.before(21,S_OK,other));});
        rejected([&](State& s){
            REQUIRE(s.before(21,S_OK,target));
            s.after(21,S_OK,other);
        });
        rejected(both,S_OK,other);
    }
}
}

extern "C" void CALLBACK Run(HWND,HINSTANCE,LPSTR,int) {
    int failure=0;
    try{test();}
    catch(int line){failure=line;}
    FILE* output=nullptr;
    if(fopen_s(&output,"shaderredux-clear-result.txt","w")==0){
        std::fprintf(output,"%d %u\n",failure,checks);
        std::fclose(output);
    }
}
"""


def main():
    temp = ROOT.parents[3] / "temp" if ROOT.parent.name == "BF2OE-5.2.0" else ROOT / "temp"
    temp.mkdir(exist_ok=True)
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(prefix="shaderredux-clear-", dir=temp) as td:
        folder = Path(td)
        env.update(TEMP=td, TMP=td)
        (folder / "fixture.cpp").write_text(FIXTURE, encoding="utf8")
        subprocess.run([compiler, "/nologo", "/LD", "/MT", "/O2", "/EHsc", "/std:c++17",
                        "/I" + str(ROOT / "lens-mvp/source"), "fixture.cpp", "/Fe:fixture.dll",
                        "/link", "/MACHINE:X86", "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                       cwd=td, env=env, check=True)
        subprocess.run([Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe",
                        str(folder / "fixture.dll") + ",Run"], cwd=td, env=env, check=True, timeout=30)
        failure, checks = map(int, (folder / "shaderredux-clear-result.txt").read_text().split())
        assert not failure, f"V1 Clear policy failed at fixture line {failure}"
        print(f"SHADERREDUX_WORLD_CLEAR_PASS checks={checks}")


if __name__ == "__main__":
    main()
