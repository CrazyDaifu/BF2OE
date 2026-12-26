"""Check the sprint-stamina policy and replay the exact stock B420 update."""
import argparse
from dataclasses import dataclass, replace
import hashlib
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_FPCW

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests-495"))
from test_default_side_crosshair import vc_environment

B420_SHA = "f34587e6975df383ff7e43ab30175f4e365d784ed79302e7fcf8a1fe3b8f1f0c"
B420_UPDATE = 0x66E860
MODE_QUERY = 0x44B950
DATA = 0x10000000
STOP = DATA + 0x100
MODE = DATA + 0x200
STATE = DATA + 0x1000
STACK = DATA + 0x8000
IDLE, START, STOPPED = 0x47, 0x2A, 0x2B

FIXTURE = r"""
#include <windows.h>
#include <cstdio>
#include "SprintStaminaPolicy.h"
extern "C" void CALLBACK Run(HWND, HINSTANCE, LPSTR, int) {
    FILE *input=nullptr, *output=nullptr;
    if(fopen_s(&input,"inputs.bin","rb"))return;
    if(fopen_s(&output,"steps.bin","wb")){fclose(input);return;}
    struct Case { DWORD flags; float gauge, duration, coefficient, dt; } test{};
    static_assert(sizeof(Case)==20,"fixture protocol");
    while(fread(&test,sizeof test,1,input)==1){
        const float dt=SprintStaminaPolicy::updateStep(
            (test.flags&1)!=0,(test.flags&2)!=0,(test.flags&4)!=0,
            test.gauge,test.duration,test.coefficient,test.dt);
        if(fwrite(&dt,sizeof dt,1,output)!=1)break;
    }
    fclose(output);fclose(input);
}
"""


@dataclass(frozen=True)
class Case:
    name: str
    expected_gauge: float | None
    expected_return: int | None = IDLE
    accepted: bool = True
    freeze: bool = False
    enabled: bool = True
    active: bool = True
    dry: bool = True
    gauge: float = .5
    duration: float = 20.
    recovery: float = 5.
    coefficient: float = 1.
    limit: float = .2
    dt: float = .125
    request: bool = True
    blocked: bool = False
    wait: float = 0.
    half_rate: bool = False

    def policy_input(self):
        flags = int(self.enabled) | (int(self.active) << 1) | (int(self.dry) << 2)
        return struct.pack("<Iffff", flags, self.gauge, self.duration, self.coefficient, self.dt)


START_DURING_RECOVERY = Case("native recovery can cross the start threshold", .215, START, True,
                             active=False, gauge=.19)
CASES = (
    Case("disabled still drains at the native rate", .49375, enabled=False),
    Case("enabled active dry sprint holds the existing gauge", .5, freeze=True),
    Case("active dry sprint with little stamina survives the step", .001, gauge=.001, freeze=True),
    Case("the same step exhausts stock stamina", 0., STOPPED, False, enabled=False, gauge=.001),
    Case("wet owner still uses the supplied step", .49375, dry=False),
    Case("release still ends the sprint", .5, STOPPED, False, request=False, freeze=True),
    Case("native block still ends the sprint", .5, STOPPED, False, blocked=True, freeze=True),
    Case("native start threshold still rejects", .195, IDLE, False, active=False, gauge=.17),
    START_DURING_RECOVERY,
    Case("native blocker also rejects an otherwise valid start", .525, IDLE, False, active=False, blocked=True),
    Case("native disabled duration still rejects a start", .525, IDLE, False, active=False, duration=0.),
    Case("native duration below its epsilon still rejects a start", .525, IDLE, False,
         active=False, duration=1e-8),
    Case("idle recovery is untouched", .525, IDLE, False, active=False, request=False),
    Case("idle recovery clamps at one", 1., IDLE, False, active=False, gauge=.99, request=False),
    Case("native recovery wait is respected", .5, IDLE, False, active=False, wait=.25, request=False),
    Case("native zero recovery duration refills the meter", 1., IDLE, False, active=False,
         recovery=0., request=False),
    Case("native half-rate modifier remains effective when off", .496875, enabled=False, half_rate=True),
    Case("enabled dry can hold the half-rate input too", .5, half_rate=True, freeze=True),
    Case("native zero drain coefficient does not require a new step", .5, coefficient=0.),
    Case("zero time is forwarded", .5, dt=0.),
    Case("dry exactly empty still ends natively", 0., STOPPED, False, gauge=0.),
    Case("out-of-range meter is not eligible", None, None, gauge=1.25),
    Case("negative meter is not eligible", None, None, gauge=-.01),
    Case("NaN meter is not eligible", None, None, gauge=math.nan),
    Case("zero dissipation duration is not eligible while active", None, None, duration=0.),
    Case("native epsilon dissipation duration is not eligible", None, None, duration=2 ** -23),
    Case("nonfinite dissipation duration is not eligible", None, None, duration=math.inf),
    Case("nonfinite coefficient is not eligible", None, None, coefficient=math.inf),
    Case("negative coefficient is not eligible", None, None, coefficient=-.1),
    Case("negative step is not eligible", None, None, dt=-.125),
    Case("NaN step is not eligible", None, None, dt=math.nan),
    Case("infinite step is not eligible", None, None, dt=math.inf),
)


def policy_steps(cases):
    temp = ROOT.parents[3] / "temp" if ROOT.parent.name == "BF2OE-5.2.0" else ROOT / "temp"
    temp.mkdir(exist_ok=True)
    env, compiler = vc_environment()
    with tempfile.TemporaryDirectory(dir=temp, prefix="sprint-stamina-") as path:
        folder = Path(path)
        env.update(TEMP=path, TMP=path)
        (folder / "fixture.cpp").write_text(FIXTURE, encoding="ascii")
        (folder / "inputs.bin").write_bytes(b"".join(test.policy_input() for test in cases))
        subprocess.run([compiler, "/nologo", "/LD", "/MT", "/O2", "/EHsc", "/std:c++17",
                        "/I" + str(ROOT / "work/native/action_core"), "fixture.cpp", "/Fe:fixture.dll",
                        "/link", "/MACHINE:X86", "/NOIMPLIB", "/EXPORT:Run=_Run@16"],
                       cwd=path, env=env, check=True)
        subprocess.run([Path(os.environ["WINDIR"]) / "SysWOW64/rundll32.exe",
                        str(folder / "fixture.dll") + ",Run"], cwd=path, env=env, check=True, timeout=30)
        return struct.unpack("<" + "f" * len(cases), (folder / "steps.bin").read_bytes())


class NativeSprint:
    def __init__(self, baseline):
        data = baseline.read_bytes()
        assert hashlib.sha256(data).hexdigest() == B420_SHA, "Expected exact stock local B420"
        pe = pefile.PE(data=data)
        base = pe.OPTIONAL_HEADER.ImageBase
        self.machine = Uc(UC_ARCH_X86, UC_MODE_32)
        size = (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFF) & ~0xFFF
        self.machine.mem_map(base, size)
        self.machine.mem_write(base, pe.get_memory_mapped_image())
        self.machine.mem_map(DATA, 0x10000)
        # Stub only the mode-query function. Read its result from fixture data
        # so Unicorn can cache the same native instruction block across cases.
        self.machine.mem_write(MODE_QUERY, b"\xa1" + struct.pack("<I", MODE) + b"\xc3")

    def update(self, test, step):
        machine = self.machine
        machine.mem_write(MODE, struct.pack("<I", test.half_rate))
        machine.mem_write(STATE, struct.pack("<fffffBBBB", test.duration, test.recovery, test.limit,
                                             test.coefficient, test.gauge, test.request, 0, test.active, 0))
        machine.mem_write(STACK, struct.pack("<IIff", STOP, test.blocked, test.wait, step))
        machine.reg_write(UC_X86_REG_ECX, STATE)
        machine.reg_write(UC_X86_REG_ESP, STACK)
        machine.reg_write(UC_X86_REG_FPCW, 0x027F)
        machine.emu_start(B420_UPDATE, STOP, count=240)
        assert machine.reg_read(UC_X86_REG_EIP) == STOP and machine.reg_read(UC_X86_REG_ESP) == STACK + 16
        out = machine.reg_read(UC_X86_REG_EAX)
        gauge, request, _, accepted = struct.unpack("<fBBB", machine.mem_read(STATE + 0x10, 7))
        assert request == 0, f"{test.name}: request must be consumed once"
        return out, gauge, bool(accepted)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, default=ROOT / "work/artifacts/bf2-native-v440/baseline.exe")
    options = parser.parse_args()
    native = NativeSprint(options.baseline)
    stock_checks = 0
    for test, step in zip(CASES, policy_steps(CASES)):
        expected_step = 0. if test.freeze else test.dt
        assert (math.isnan(step) if math.isnan(expected_step) else
                struct.pack("<f", step) == struct.pack("<f", expected_step)), (test.name, step, expected_step)
        if test.expected_return is None:
            continue
        code, gauge, accepted = native.update(test, step)
        assert code == test.expected_return and accepted == test.accepted, (test.name, code, accepted)
        assert math.isclose(gauge, test.expected_gauge, rel_tol=0., abs_tol=2e-7), (test.name, gauge)
        stock_checks += 1
    # Starting uses the stock recovery path; the following accepted dry tick
    # freezes dissipation using the resulting meter, without a jump to full.
    start = START_DURING_RECOVERY
    code, gauge, accepted = native.update(start, start.dt)
    continuation = replace(start, active=accepted, gauge=gauge)
    next_step, = policy_steps((continuation,))
    channel, final_gauge, final_acceptance = native.update(continuation, next_step)
    assert code == START and accepted and channel == IDLE and final_acceptance and final_gauge == gauge
    print(f"Sprint stamina policy {len(CASES)} cases, actual B420 update {stock_checks + 2} steps PASS")


if __name__ == "__main__":
    main()
