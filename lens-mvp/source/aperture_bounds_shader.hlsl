sampler2D Rows : register(s0);
sampler2D Axis : register(s1);
float4 Size : register(c0);
float4 Mode : register(c1);
#include "aperture_shape.hlsli"
// Pass 1 verifies both directions. Passes 2 and 3 publish a single
// decision for all consumers. Recovery never inherits a failed row.
float4 main(float2 pos:VPOS):COLOR0{
    [branch]if(Mode.x>1.5){
        float4 primary=tex2Dlod(Axis,float4(.25,.5,0,0));
        float4 recovery=tex2Dlod(Axis,float4(.75,.5,0,0));
        if(Mode.x<2.5)return primary.z>primary.x?primary:recovery;
        float y=floor(pos.y);
        if(primary.z>primary.x)return tex2Dlod(Rows,float4(.25,(y+.5)/Size.y,0,0));
        // Keep the validated columns in their native orientation. Their
        // count is bounded by the short screen dimension. No row truncation.
        if(y>=recovery.z-recovery.x)return 0;
        float2 span=tex2Dlod(Rows,float4(.75,(y+.5)/Size.y,0,0)).xy;
        return float4(span,2,0);
    }
    bool vertical=floor(pos.x)>.5;
    float lane=vertical?.75:.25;
    float4 a=tex2Dlod(Axis,float4(lane,.5,0,0));
    if(a.z<.5)return a; // Carry the depth-only open-axis rejection to the run pass.
    float l=vertical?Size.y:Size.x,r=0,area=0;
    [loop]for(int group=0;group<18;++group){
        [loop]for(int i=0;i<192;++i){
            float y=a.x+group*192+i;
            if(y>=a.y)break;
            float4 t=tex2Dlod(Rows,float4(lane,(y-(vertical?a.x:0)+.5)/Size.y,0,0));
            if(t.z<.5)return 0;
            area+=t.w;l=min(l,t.x);r=max(r,t.y);
        }
        if(a.x+(group+1)*192>=a.y)break;
    }
    float w=r-l,h=a.y-a.x;
    if(!windowSize(w,h,area))return 0;
    float delta=abs((l+r-1)*.5-a.w)/w;
    if(pureHole()){
        if(delta>.18)return 0;
    }else if(windowScore(w,h,area,saturate(1-2*delta))<.66)return 0;
    return vertical?float4(a.x,l,a.y,r):float4(l,a.x,r,a.y);
}
