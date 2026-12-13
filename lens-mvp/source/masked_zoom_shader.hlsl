sampler2D Scene : register(s0);
sampler2D Mask : register(s1);
float4 Zoom : register(c0); // optical center UV, inverse ratio, thermal grade
float4 Feather : register(c1); // dimensions, resolved radius, opacity
float4 ClipBounds : register(c2); // effective source-domain pixel edges
float maskAtPixel(float2 p) {
    float2 valid = step(ClipBounds.xy, p) * (1 - step(ClipBounds.zw, p));
    return tex2Dlod(Mask, float4((p + .5) / Feather.xy, 0, 0)).a * valid.x * valid.y;
}
#include "composite_feather.hlsli"
#include "radial_transition.hlsli"
#include "lens_thermal_grade.hlsli"
float4 main(float2 uv : TEXCOORD0, float2 pos : VPOS) : COLOR0 {
    float2 p = floor(pos);
    clip(maskAtPixel(p) - .5);
    // Scene has exactly one mip; min/mag are LINEAR and mip filtering is NONE.
    // Explicit LOD0 avoids ps_3_0 implicit-gradient restrictions in this branch
    // and after its early return, without changing UVs or the legacy blend.
    bool radial = Radial.w > .5 && Radial.z > 0;
    float weight = 0;
    [branch] if (!radial || Zoom.w > .5)
        weight = Feather.w * inwardWeight(p, Feather.w > 0 ? Feather.z : 0);
    float2 source = lensLinearSource(uv);
    [branch] if (radial)
        source = radialSourceUV(uv, Feather.xy, Feather.w);
    return lensCompositeColor(uv, source, Feather.xy, weight, radial);
}
