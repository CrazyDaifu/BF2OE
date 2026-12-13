sampler2D Scene : register(s0);
sampler2D Visible : register(s1);
sampler2D CurrentBounds : register(s2);
float4 Zoom : register(c0);
float4 ClipBounds : register(c3);
float4 Pixel : register(c4);
float4 Feather : register(c5);
float4 LiveControl : register(c8);
#include "lens_thermal_grade.hlsli"

float visibleAtPixel(float2 pos,float4 box) {
    const float2 uv=(pos+.5)/Pixel.xy;
    const float2 valid=step(ClipBounds.xy,uv)*(1-step(ClipBounds.zw,uv));
    const float2 mapped=pos;
    const float2 inside=step(box.xy,mapped)*(1-step(box.zw,mapped));
    const float4 id=tex2Dlod(Visible,float4((mapped+.5)/Pixel.xy,0,0));
    const bool exact=abs(id.r-1.0/255.0)<.00001&&id.g==0&&id.b==0&&id.a==1;
    return exact?min(valid.x*valid.y,inside.x*inside.y):0;
}
float4 main(float2 uv:TEXCOORD0,float2 position:VPOS):COLOR0 {
    const float4 bounds=tex2Dlod(CurrentBounds,float4(.5,.5,0,0));
    const float2 span=bounds.zw-bounds.xy;
    clip(min(span.x,span.y)-1.5);
    const float2 pos=floor(position);
    clip(float4(pos-bounds.xy,bounds.zw-pos-.5));
    clip(visibleAtPixel(pos,bounds)-.5);
    // Recovery holds thermal coverage only. The ordinary aperture path
    // still uses its paired zoom, radial transition and normal feather.
    const float requested=LiveControl.x;
    const float radius=requested<0?clamp(floor(min(span.x,span.y)*.05+.5),4,12):requested;
    float distance=max(radius,.0001);
    [loop] for(int tap=1;tap<=8;++tap) {
        const float offset=tap<=4?tap:tap*2-4;
        if(offset-.5<radius) {
            const float inside=min(min(visibleAtPixel(pos+float2(offset,0),bounds),visibleAtPixel(pos-float2(offset,0),bounds)),
                min(visibleAtPixel(pos+float2(0,offset),bounds),visibleAtPixel(pos-float2(0,offset),bounds)));
            if(inside<.5)distance=min(distance,offset-.5);
        }
    }
    const float t=saturate(distance/max(radius,.0001));
    return lensCompositeColor(uv,uv,Pixel.xy,Feather.y*t*t*(3-2*t),false);
}
