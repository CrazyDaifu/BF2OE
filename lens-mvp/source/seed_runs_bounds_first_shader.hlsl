sampler2D Source : register(s0); // final row intervals
sampler2D Aux : register(s1); // final chain (top, bottomExclusive, seedValid, bad)
float4 Size : register(c0);
float4 Control : register(c1);
#include "seed_runs_return_to_aim.hlsli"
float4 main(float2 pos:VPOS):COLOR0 {
    float4 chain=tex2Dlod(Aux,float4(.5,.5,0,0));
    float y0=floor(pos.y)*16;float left=Size.z,top=Size.w,right=0,bottom=0;
    [loop] for(int i=0;i<16;++i){float y=y0+i;if(y<Size.y&&y>=chain.x&&y<chain.y&&abs(chain.z)>.5&&chain.w<.5){
        float4 row=tex2Dlod(Source,float4(.5,(y+.5)/Size.y,0,0));
        if(row.z>.5){left=min(left,row.x);right=max(right,row.y);top=min(top,y);bottom=max(bottom,y+1);}
    }}
    float4 box=float4(left,top,right,bottom);
    [branch] if(Control.w==3)return returnToAim(box,chain.z);
    return box;
}
