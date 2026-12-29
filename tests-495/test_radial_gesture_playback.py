"""Exercise the real ZIP index, BAF channel decoder, cache and movement controls.
Only file access, clock identity and the engine's pose sampler are substituted.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_radial_gesture_aim_guard import NATIVE, ROOT, extract


def read(name):
    return (NATIVE / name).read_text(encoding="utf-8-sig")


def replace_block(text, start, end, new):
    return text[:text.index(start)] + new + text[text.index(end, text.index(start)):]


def fixture():
    archive = read("GestureDynamicArchive.h")
    archive = archive[archive.index("struct GesturePool"):]
    archive = replace_block(archive, "static bool GestureReadAt(", "static u32 GestureRegisteredName(", """
static void* GestureOpen(){++opens;gesture_archive_bytes=(u32)zip.size();return zip.data();}
static void GestureClose(void*){++closes;}
static bool GestureReadAt(void*,u32 offset,u8* dest,u32 size){
 ++reads;
 if(offset>zip.size()||size>zip.size()-offset)return false;
 std::memcpy(dest,zip.data()+offset,size);return true;
}
""")
    archive = replace_block(archive, "static bool GestureStamp(", "static bool GestureSameStamp(", """
static bool GestureStamp(void*,GestureFileStamp& stamp){
 stamp={1,2,3,gesture_archive_bytes,revision,0};return known;
}
""")
    baf = replace_block(read("GestureBafSource.h"), "bool GestureBafSampleTrack(", "bool GestureBafSample(",
                        "bool GestureBafSampleTrack(u32,u32,PoseMatrix*){++samples;return true;}\n")
    source = Path(__file__).with_suffix(".cpp").read_text(encoding="utf-8")
    root = read("NativeRootReloadPolicy.h")
    radial = read("RadialGestureP1.h")
    retarget = read("ArmRetarget.h")
    axes = retarget[retarget.index("struct Axis"):retarget.index("// Target is a complete")]
    deadlines=next(line for line in radial.splitlines() if line.startswith('static constexpr u32 GestureDurationMs='))
    chunks = [deadlines,read("UniversalRigidPose.h").split("static bool PoseCorrect(")[0],
              extract(root, "static PoseMatrix RootArmInterpolate("),
              extract(radial, "static float GestureEase("),read("GestureResourceBindings.h"), read("GestureInflater.h"), baf, archive,
              read("GesturePlayback.h"),read("GestureParameters.h").split("static GestureParameters GestureReadParameters")[0],
              read("GestureMotion.h").split("static void GestureMotionOffset")[0], read("GestureEdges.h"),
              "namespace ArmRetarget {" + axes + "}", read("GestureTrajectory.h"),
              'struct { GestureParameters params; u32 command,variant; } gesture_session;',
              extract(radial,'static void GesturePresentationSample(')]
    return source.replace("// PRODUCTION", "\n".join(chunks).replace("#pragma once", ""))


@unittest.skipUnless(os.name == 'nt', 'Windows x86 native fixture')
class GesturePlayback(unittest.TestCase):
    def test_runtime(self):
        from test_default_side_crosshair import vc_environment
        env, cl = vc_environment()
        scratch = ROOT / 'temp'
        scratch.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch, prefix='gesture-cache-') as folder:
            d = Path(folder)
            (d/'fixture.cpp').write_text(fixture(),encoding='utf8')
            (d/'pack.zip').write_bytes((ROOT/'work/inputs/BF2OE.resources.zip').read_bytes())
            subprocess.run([cl,'/nologo','/LD','/O2','/MT','/EHsc','/std:c++14','/utf-8','/I'+str(NATIVE),'fixture.cpp',
                            '/link','/machine:x86','/NOIMPLIB','/EXPORT:Run=_Run@16'],cwd=d,env=env,check=True,timeout=60)
            subprocess.run([Path(os.environ['WINDIR'])/'SysWOW64/rundll32.exe',str(d/'fixture.dll')+',Run'],
                           cwd=d,check=True,timeout=30)
            self.assertEqual((d/'result.txt').read_text(),'PASS')


if __name__=='__main__':
    unittest.main()
