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
// D3 GPU radial transition; original maskAtPixel above is unchanged.
#define maskAtPixel(p) maskSample(p,Scale.z)
#include "gpu_radial_transition.hlsli"
#undef maskAtPixel
#define maskAtPixel(p) maskSample(p,Zoom.w>.5?1.0:Scale.z)
#include "composite_feather.hlsli"
#undef maskAtPixel
#include "lens_thermal_grade.hlsli"
float4 main(float2 uv : TEXCOORD0, float2 pos : VPOS) : COLOR0 {
    float2 p=floor(pos);
    float zoomCoverage=maskSample(p,Scale.z);
#ifdef BF2OE_UNSCALED
    float postCoverage=zoomCoverage;
#else
    float postCoverage=0;
    [branch] if(Zoom.w>.5)postCoverage=maskSample(p,1.0);
#endif
    clip(max(zoomCoverage,postCoverage)-.5);
    float shade=0;
    float2 source=uv;
    [branch] if(zoomCoverage>.5)source=radialSource(uv,p,Pixel.xy,Feather.y,shade);
    float weight = 0;
    [branch] if (Zoom.w > .5)
        weight = Feather.y * inwardWeight(p, Feather.y > 0 ? Feather.x : 0);
    float4 color=lensCompositeColor(uv, source, Pixel.xy, weight, true, postCoverage>.5);
    color.rgb*=1-shade;
    return color;
}
