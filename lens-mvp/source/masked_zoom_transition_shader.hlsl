sampler2D Scene : register(s0);
sampler2D Mask : register(s1);
float4 Zoom : register(c0); // optical center UV, inverse ratio, thermal grade
float4 Feather : register(c1); // dimensions, resolved radius, opacity
float4 ClipBounds : register(c2); // effective source-domain pixel edges
float maskAtPixel(float2 p) {
    float2 valid = step(ClipBounds.xy, p) * (1 - step(ClipBounds.zw, p));
    return tex2Dlod(Mask, float4((p + .5) / Feather.xy, 0, 0)).a * valid.x * valid.y;
}
// D3 GPU radial transition; original maskAtPixel above is unchanged.
#include "gpu_radial_transition.hlsli"
#include "composite_feather.hlsli"
#include "lens_thermal_grade.hlsli"
float4 main(float2 uv : TEXCOORD0, float2 pos : VPOS) : COLOR0 {
    float2 p=floor(pos);
    clip(maskAtPixel(p)-.5);
    float shade=0;
    float2 source=radialSource(uv,p,Feather.xy,Feather.w,shade);
    float weight = 0;
    [branch] if (Zoom.w > .5)
        weight = Feather.w * inwardWeight(p, Feather.w > 0 ? Feather.z : 0);
    float4 color=lensCompositeColor(uv, source, Feather.xy, weight, true);
    color.rgb*=1-shade;
    return color;
}
