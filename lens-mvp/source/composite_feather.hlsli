// Each shader provides maskAtPixel() in FINAL output-pixel coordinates.
// The hard center test remains independent: feather never expands coverage.
float inwardWeight(float2 p, float radius) {
    float distance = max(radius, .0001);
    // Eight support layers reach the entire 12-pixel band. Keep the first
    // four layers one pixel apart so the immediate inside edge stays gentle;
    // farther layers use two-pixel spacing to bound texture work in one pass.
    [loop] for (int i = 1; i <= 8; ++i) {
        float offset = i <= 4 ? i : i * 2 - 4;
        if (offset - .5 < radius) {
            float support = min(min(maskAtPixel(p + float2(offset, 0)),
                                    maskAtPixel(p - float2(offset, 0))),
                                min(maskAtPixel(p + float2(0, offset)),
                                    maskAtPixel(p - float2(0, offset))));
            if (support < .5) distance = min(distance, offset - .5);
        }
    }
    float t = saturate(distance / max(radius, .0001));
    return t * t * (3 - 2 * t);
}
