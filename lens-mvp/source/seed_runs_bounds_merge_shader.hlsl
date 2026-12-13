sampler2D Aux : register(s1);
sampler2D Source : register(s0);
float4 Size : register(c0);
float4 Control : register(c1);
#include "seed_runs_return_to_aim.hlsli"
float4 main(float2 pos:VPOS):COLOR0 {
    [branch] if(Control.w<0){
        // Dedicated 1x1 hint target. discard preserves only the search box;
        // the compositor still receives the independently reduced current box.
        float4 b=tex2Dlod(Source,float4(.5,.5,0,0));
        float2 e=b.zw-b.xy;
        bool valid=all(b.xy>=Size.xy+1)&&all(b.zw<=Size.zw-1)&&
                   min(e.x,e.y)>=2&&max(e.x,e.y)>=4&&max(e.x,e.y)<=Control.x;
        if(!valid&&Control.w==-1)discard;
        return valid?b:0;
    }
    float y0=floor(pos.y)*16;float left=Size.z,top=Size.w,right=0,bottom=0;
    [loop] for(int i=0;i<16;++i){float y=y0+i;if(y<Size.y){
        float4 v=tex2Dlod(Source,float4(.5,(y+.5)/Size.y,0,0));
        left=min(left,v.x);top=min(top,v.y);right=max(right,v.z);bottom=max(bottom,v.w);
    }}
    float4 box=float4(left,top,right,bottom);
    [branch] if(Control.w==3)return returnToAim(box,tex2Dlod(Aux,float4(.5,.5,0,0)).z);
    return box;
}
