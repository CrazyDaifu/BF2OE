sampler2D Bounds : register(s0);
sampler2D Stats : register(s1);
sampler2D Flags : register(s2);
float4 View : register(c1);
float4 Control : register(c2); // z: boundary policy 0 automatic, 1 current marker
float4 main(float2 pos:VPOS):COLOR0{
 float4 flags=tex2Dlod(Flags,float4(.5,.5,0,0));
 // During a known lens's empty-seed cooldown only, keep the current
 // complete visibility/rim certificate on the GPU. No lock is learned.
 [branch] if(Control.w>1.5){
    if(flags.x!=0||flags.y!=0||flags.w!=0)return 0;
    float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));
    float2 span=b.zw-b.xy;
    if(any(span<4)||any(b.xy<=View.xy)||any(b.zw>=View.zw))return 0;
    float area=tex2Dlod(Stats,float4(.75,.5,0,0)).x;
    if(area<span.x*span.y*.25||area>span.x*span.y)return 0;
    float4 sums=tex2Dlod(Stats,float4(.25,.5,0,0));
    float2 massCenter=(sums.xz+4096*sums.yw)/area+.5;
    if(any(abs(massCenter-(View.xy+View.zw)*.5)>span*.25))return 0;
    return b;
 }
 if(pos.x<1)return tex2Dlod(Bounds,float4(.5,.5,0,0));
 if(pos.x<2)return tex2Dlod(Stats,float4(.25,.5,0,0));
 float4 a=tex2Dlod(Stats,float4(.75,.5,0,0));
 float bits=flags.x+2*(flags.y>.5?1:0)+4*(flags.z>.5?1:0)+8*flags.w+16*(flags.y>1.5?1:0);
 return float4(a.x,a.y,bits,Control.z>.5?5702:5701);
}
