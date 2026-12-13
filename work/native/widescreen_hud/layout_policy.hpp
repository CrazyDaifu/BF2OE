#ifndef BF2OE_WIDESCREEN_HUD_LAYOUT_POLICY_HPP
#define BF2OE_WIDESCREEN_HUD_LAYOUT_POLICY_HPP
// Shared native/helper coordinate math. This header owns no engine state.
// Authored coordinates stay 800x600; the output canvas follows the viewport.
namespace Bf2oeHudLayout {
enum Anchor { Left = -1, Center = 0, Right = 1 };
struct Rect { double x, y, width, height; };
struct Canvas {
    double width, height, pixelScale, edgeDelta, originX, originY;
};
template<class Real> inline Real LogicalWidth(Real width, Real height) {
    return Real(600) * (width / height);
}
inline double CenteredHalfWidth(double width, double height) {
    return 300.0 * width / height;
}
template<class Real> inline Real EdgeDelta(Real width, Real height) {
    return (LogicalWidth(width,height) - Real(800)) * Real(0.5);
}
inline bool ViewportCanvas(double width, double height, double originX,
                           double originY, Canvas& out) {
    // Ordered comparisons reject NaN as well as zero/negative sizes.
    // Limit avoids overflow/infinite coordinate results in untrusted fixtures.
    if (!(width >= 1.0 && width <= 65536.0 && height >= 1.0 && height <= 65536.0)
        || !(originX >= -65536.0 && originX <= 65536.0)
        || !(originY >= -65536.0 && originY <= 65536.0)) return false;
    Canvas value = {LogicalWidth(width,height), 600.0, height / 600.0,
                    EdgeDelta(width,height), originX, originY};
    out = value;
    return true;
}
// Legacy native layout supports 4:3 and wider. The corrective backend also
// retains its existing height-preserving behavior on narrower viewports.
inline bool NativeCanvas(double width, double height, double originX,
                         double originY, Canvas& out) {
    if (width * 3.0 < height * 4.0) return false;
    return ViewportCanvas(width,height,originX,originY,out);
}
inline double CenteredNdcScaleX(const Canvas& c) { return 2.0/c.width; }
inline double EdgeNdcOffset(const Canvas& c) { return 2.0*c.edgeDelta/c.width; }
inline Rect PlaceOriginal(const Rect& original, Anchor anchor, const Canvas& c) {
    Rect result = original;
    result.x += static_cast<int>(anchor) * c.edgeDelta;
    return result;
}
// Engine design coordinates are centered about x=400 in the 800px canvas.
inline double ToPixelX(double designX, const Canvas& c) {
    return c.originX + (designX + c.edgeDelta) * c.pixelScale;
}
inline double FromPixelX(double pixelX, const Canvas& c) {
    return (pixelX - c.originX) / c.pixelScale - c.edgeDelta;
}
inline double ToPixelY(double designY, const Canvas& c) {
    return c.originY + designY * c.pixelScale;
}
inline double FromPixelY(double pixelY, const Canvas& c) {
    return (pixelY - c.originY) / c.pixelScale;
}
inline Rect ToPixels(const Rect& r, const Canvas& c) {
    Rect result = {ToPixelX(r.x,c), ToPixelY(r.y,c),
                   r.width*c.pixelScale, r.height*c.pixelScale};
    return result;
}
// Complete full-screen coverage is a distinct policy, never an ordinary anchor.
inline Rect FullScreenOriginal(const Canvas& c) {
    Rect result = {-c.edgeDelta, 0.0, c.width, c.height};
    return result;
}
// Explicitly classified full-screen art retains the original normalized canvas
// mapping (including overscan); stretching 1024px art is not width=C cropping.
inline Rect StretchOriginal(const Rect& original,const Canvas& c) {
    Rect result=original;
    result.x=original.x*c.width/800.0-c.edgeDelta;
    result.width=original.width*c.width/800.0;
    return result;
}
// Fixed 0.75 shader is only a *candidate* at exact 16:9. This predicate does
// not enable compatibility mode: vertex/World/font/input domains remain unproven.
inline bool KnownShaderAspect(unsigned width, unsigned height) {
    return width && height && width <= 65536u && height <= 65536u
        && width * 9u == height * 16u;
}
}
#endif
