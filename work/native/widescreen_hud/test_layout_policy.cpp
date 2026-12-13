#include "layout_policy.hpp"
#include <cassert>
#include <cmath>
#include <limits>
using namespace Bf2oeHudLayout;
static bool close(double a,double b) { return std::abs(a-b)<1e-8; }
int main() {
    const unsigned sizes[][2]={{800,600},{1920,1080},{1920,1200},{2560,1080}};
    const Rect base={20,30,40,50};
    for (unsigned i=0;i<4;++i) {
        Canvas c; assert(NativeCanvas(sizes[i][0],sizes[i][1],11,17,c));
        for (int a=-1;a<=1;++a) {
            Rect r=PlaceOriginal(base,static_cast<Anchor>(a),c), p=ToPixels(r,c);
            assert(close(FromPixelX(p.x,c),r.x));
            assert(close(FromPixelY(p.y,c),r.y));
            assert(close(p.width/p.height,base.width/base.height));
            // Rebuild/viewport refresh always starts from originals.
            Rect again=PlaceOriginal(base,static_cast<Anchor>(a),c);
            assert(close(again.x,r.x));
        }
        Rect full=ToPixels(FullScreenOriginal(c),c);
        assert(close(full.x,11)&&close(full.y,17));
        assert(close(full.width,sizes[i][0])&&close(full.height,sizes[i][1]));
        const Rect tv={0,0,1024,1024};
        Rect stretch=ToPixels(StretchOriginal(tv,c),c);
        assert(close(stretch.x,11));
        assert(close(sizes[i][0]/stretch.width,800.0/1024.0));
        assert(close(stretch.height,1024.0*c.pixelScale));
        assert(close(ToPixelX(400,c),11+sizes[i][0]*0.5));
    }
    Canvas a,b; assert(NativeCanvas(1920,1080,0,0,a));
    assert(NativeCanvas(2560,1080,0,0,b));
    for(int anchor=-1;anchor<=1;++anchor) {
        Rect pa=ToPixels(PlaceOriginal(base,static_cast<Anchor>(anchor),a),a);
        Rect pb=ToPixels(PlaceOriginal(base,static_cast<Anchor>(anchor),b),b);
        assert(close(pb.x-pa.x,(anchor+1)*320.0));
        assert(close(pa.width,pb.width));
    }
    Canvas unchanged=a;
    assert(!NativeCanvas(0,1080,0,0,a));
    assert(!NativeCanvas(800,1200,0,0,a));
    assert(!NativeCanvas(std::numeric_limits<double>::infinity(),1080,0,0,a));
    assert(!NativeCanvas(std::numeric_limits<double>::quiet_NaN(),1080,0,0,a));
    assert(close(a.width,unchanged.width));
    assert(KnownShaderAspect(1920,1080));
    assert(!KnownShaderAspect(1920,1200));
    assert(!KnownShaderAspect(2560,1080));
}
