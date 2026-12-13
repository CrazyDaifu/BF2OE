"""Execute production crosshair math/field writes against an in-memory HUD.

The exact placement block is extracted unchanged from DynamicCrosshairUpdate.
Only tanHalf's MSVC x87 spelling is replaced by host std::tan; this is not an
MSVC ABI test, an FX execution test, or live-game acceptance.
"""
from pathlib import Path
import ctypes
import math
import os
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'work/native/action_core/DynamicCrosshair.h'


def function(source, signature):
    if source.count(signature) != 1:
        raise ValueError('Unique production signature missing: ' + signature)
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def fixture(source):
    update = function(source, 'static void DynamicCrosshairUpdate(')
    # Preserve production rounding, bounds, offsets and pointer writes verbatim.
    placement = update[update.index(' float size=field<float>(hud,0xf8);'):update.index(' d.reason=0;')]
    helpers = '\n'.join(function(source, signature) for signature in (
        'static bool finite(', 'static bool project(', 'static bool axisBound('))
    return '''
#include <cmath>
#include <cstring>
#include "widescreen_hud/layout_policy.hpp"
typedef unsigned char u8;
template<class T> static T& field(void* p,unsigned int offset){return *(T*)((u8*)p+offset);}
namespace DynamicCrosshair {
static float tanHalf(float fov){return std::tan(fov*.5f);}
''' + helpers + '''
}
using namespace DynamicCrosshair;
extern "C" void placement(float width,float height,float rx,float ry,void* hud){
 struct {unsigned int sequence;} d={0};
''' + placement + '''
}
extern "C" int radius(float dev,float fov,float aspect,float width,float height,float* rx,float* ry){
 return DynamicCrosshair::project(dev,fov,aspect,width,height,*rx,*ry);
}
extern "C" int bound(float dev,float low,float high,float offset,float* radius){
 return DynamicCrosshair::axisBound(dev,low,high,offset,*radius);
}
extern "C" double pixel_x(double x,double width,double height){
 Bf2oeHudLayout::Canvas c;
 if(!Bf2oeHudLayout::NativeCanvas(width,height,0,0,c))return -1;
 return Bf2oeHudLayout::ToPixelX(x,c);
}
'''


class CrosshairCoordinates(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='bf2oe-crosshair-')
        directory = Path(cls.temp.name)
        cpp, library = directory / 'fixture.cpp', directory / 'fixture.so'
        cpp.write_text(fixture(SOURCE.read_text(encoding='utf-8-sig')))
        subprocess.run(shlex.split(os.environ.get('CXX', 'c++')) + [
            '-std=c++11', '-O2', '-fPIC', '-shared', '-fno-strict-aliasing',
            '-I', str(ROOT / 'work/native'), str(cpp), '-o', str(library)], check=True)
        cls.native = ctypes.CDLL(str(library))
        cls.native.placement.argtypes = [ctypes.c_float] * 4 + [ctypes.c_void_p]
        cls.native.placement.restype = None
        cls.native.radius.argtypes = [ctypes.c_float] * 5 + [ctypes.POINTER(ctypes.c_float)] * 2
        cls.native.radius.restype = ctypes.c_int
        cls.native.bound.argtypes = [ctypes.c_float] * 4 + [ctypes.POINTER(ctypes.c_float)]
        cls.native.bound.restype = ctypes.c_int
        cls.native.pixel_x.argtypes = [ctypes.c_double] * 3
        cls.native.pixel_x.restype = ctypes.c_double

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def place(self, width, rx, ry, size=8):
        hud = (ctypes.c_ubyte * 0x200)(*[0x5A] * 0x200)
        ctypes.c_float.from_buffer(hud, 0xf8).value = size
        before = bytes(hud)
        self.native.placement(width, 600, rx, ry, hud)
        after = bytes(hud)
        # Only the four documented HUD variables may change.
        self.assertEqual(before[:0x10c], after[:0x10c])
        self.assertEqual(before[0x11c:], after[0x11c:])
        return [ctypes.c_int.from_buffer(hud, offset).value for offset in (0x10c, 0x110, 0x114, 0x118)], before, after

    def test_centers_and_dynamic_spread_at_every_supported_canvas(self):
        count = 0
        for width, height in [(800, 600), (1280, 800), (1600, 900), (1920, 1080),
                              (2560, 1080), (3440, 1440), (3840, 1080), (4320, 1080)]:
            canvas = ctypes.c_float(600.0 * width / height).value
            for size in [1, 8, 16, 32]:
                for rx in [0, .01, .99, 1, 25.125, 128.25, 999.9]:
                    for ry in [0, .25, 26.25, 128.125]:
                        with self.subTest(pixels=(width, height), size=size, rx=rx, ry=ry):
                            (up, down, left, right), _, _ = self.place(canvas, rx, ry, size)
                            self.assertEqual(left + size + 1, 400 - math.ceil(rx))
                            self.assertEqual(right, 400 + math.ceil(rx))
                            self.assertEqual(up + size, 300 - math.ceil(ry))
                            self.assertEqual(down - 1, 300 + math.ceil(ry))
                            # Logical 400 maps to physical viewport center once,
                            # not C/2 plus the canvas origin compensation.
                            midpoint = (left + size + 1 + right) / 2
                            self.assertAlmostEqual(self.native.pixel_x(midpoint, width, height), width / 2)
                            count += 1
        print('Crosshair source-derived placement cases:', count)

    def test_projection_radius_still_uses_camera_width(self):
        for width in [800, 960, 1066.666667, 1422.222222, 1600, 2400]:
            for dev in [0, .01, 1, 15, 100, 1000]:
                for fov in [.5, 1.0, 1.5]:
                    rx, ry = ctypes.c_float(), ctypes.c_float()
                    aspect = 600.0 / width
                    self.assertTrue(self.native.radius(dev, fov, aspect, width, 600, ctypes.byref(rx), ctypes.byref(ry)))
                    t = math.tan(fov / 2)
                    self.assertAlmostEqual(rx.value, width / 2 * dev * .01 * aspect / t, delta=max(.0001, rx.value * .000001))
                    self.assertAlmostEqual(ry.value, 300 * dev * .01 / t, delta=max(.0001, ry.value * .000001))
        # The same aspect but wider HUD must still increase rx, not fix spread
        # by silently substituting width=800 in the projection calculation.
        radii = []
        for width in [800, 1600]:
            rx, ry = ctypes.c_float(), ctypes.c_float()
            self.assertTrue(self.native.radius(10, 1, .75, width, 600, ctypes.byref(rx), ctypes.byref(ry)))
            radii.append(rx.value)
        self.assertAlmostEqual(radii[1], radii[0] * 2)

    def test_finite_table_offsets_and_zero_deviation_contract(self):
        for dev, low, high, offset in [(0, -3, 4, 8), (.01, -3, 4, 8), (.5, -3, 4, -2), (10, -3, 4, 1)]:
            radius = ctypes.c_float()
            self.assertTrue(self.native.bound(dev, low, high, offset, ctypes.byref(radius)))
            expected = 0 if dev <= .01 else max(abs(dev * low + offset), abs(dev * high + offset))
            self.assertAlmostEqual(radius.value, expected)

    def test_bad_size_cannot_write_hud(self):
        for size in [0, -1, 1025, math.nan, math.inf]:
            _, before, after = self.place(1066.666667, 30, 30, size)
            self.assertEqual(before, after)

    def test_800_fallback_and_repeated_resize_do_not_accumulate(self):
        for width in [800, 1066.666667, 960, 2400, 800, 1066.666667, 800]:
            for _ in range(8):
                positions, _, _ = self.place(width, 25.25, 26.25)
                self.assertEqual(positions, [265, 328, 365, 426])


if __name__ == '__main__':
    unittest.main(verbosity=2)
