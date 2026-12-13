sampler2D Scene : register(s0);
sampler2D Mask : register(s1);
float4 Zoom : register(c0); // optical center UV, inverse ratio, thermal grade
float4 Scale : register(c1);
float4 Bounds : register(c2);
float4 ClipBounds : register(c3);
float4 Pixel : register(c4); // dimensions, raw bbox center pixels
float4 Feather : register(c5); // resolved radius, opacity
float maskSample(float2 p,float inverseScale) {
    float2 uv = (p + .5) / Pixel.xy;
    float2 valid = step(ClipBounds.xy, uv) * (1 - step(ClipBounds.zw, uv));
#ifdef BF2OE_UNSCALED
    float2 qi = p;
#else
    float2 qi = floor(Pixel.zw + (p + .5 - Pixel.zw) * inverseScale);
#endif
    float2 q = (qi + .5) / Pixel.xy;
    valid *= step(Bounds.xy, q) * (1 - step(Bounds.zw, q));
    return tex2Dlod(Mask, float4(q, 0, 0)).a * valid.x * valid.y;
}
#define maskAtPixel(p) maskSample(p,Zoom.w>.5?1.0:Scale.z)
#include "composite_feather.hlsli"
#undef maskAtPixel
#include "radial_transition.hlsli"
#include "lens_thermal_grade.hlsli"
float4 main(float2 uv : TEXCOORD0, float2 pos : VPOS) : COLOR0 {
    float2 p = floor(pos);
    // Scene has exactly one mip; min/mag are LINEAR and mip filtering is NONE.
    // Explicit LOD0 avoids ps_3_0 implicit-gradient restrictions in this branch
    // and after its early return, without changing UVs or the legacy blend.
    bool radial = Radial.w > .5 && Radial.z > 0;
    float zoomCoverage=maskSample(p,Scale.z);
#ifdef BF2OE_UNSCALED
    float postCoverage=zoomCoverage;
#else
    float postCoverage=0;
    [branch] if(Zoom.w>.5)postCoverage=maskSample(p,1.0);
#endif
    clip(max(zoomCoverage,postCoverage)-.5);
    float weight = 0;
    [branch] if (!radial || Zoom.w > .5)
        weight = Feather.y * inwardWeight(p, Feather.y > 0 ? Feather.x : 0);
#ifndef BF2OE_UNSCALED
    // Outside the physical pane an expanded zoom must not inherit zero
    // opacity from the post-only edge feather.
    if(Zoom.w>.5&&postCoverage<.5)weight=Feather.y;
#endif
    float2 source = zoomCoverage>.5?lensLinearSource(uv):uv;
    [branch] if (radial&&zoomCoverage>.5)
        source = radialSourceUV(uv, Pixel.xy, Feather.y);
    return lensCompositeColor(uv, source, Pixel.xy, weight, radial, postCoverage>.5);
}
