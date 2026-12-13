sampler2D Source : register(s0);
#include "seed_recovery_domain.hlsli"

bool visible(float4 color) {
    return abs(color.r-1.0/255.0)<.00001&&color.g==0&&color.b==0&&color.a==1;
}
float4 main(float2 pixel:VPOS):COLOR0 {
    float4 last,search;
    if(!recoveryDomain(last,search))return 0;
    const float y=floor(pixel.y);
    if(y<search.y||y>=search.w)return 0;
    float left=search.z,right=search.x,count=0,added=0,removed=0,invalid=0;
    // The bounded two-part loop remains below the ps_3_0 iteration limit.
    [loop] for(int block=0;block<2;++block) {
        [loop] for(int column=0;column<192;++column) {
            const float x=search.x+block*192+column;
            if(x>=search.z)break;
            const float4 here=tex2Dlod(Source,float4((float2(x,y)+.5)/Frame.xy,0,0));
            const float4 above=tex2Dlod(Source,float4((float2(x,max(y-1,0))+.5)/Frame.xy,0,0));
            invalid=max(invalid,(here.g!=0||here.b!=0||here.r>1.0/255.0+.00001)?1:0);
            const bool on=visible(here),was=y>search.y&&visible(above);
            if(on) {
                left=min(left,x);right=max(right,x+1);count+=1;
                if(x==search.x||x+1==search.z||y==search.y||y+1==search.w)invalid=1;
                if(!was)added=1;
            }else if(was)removed=1;
        }
        if(search.x+(block+1)*192>=search.z)break;
    }
    return float4(left,right,count,added+2*removed+4*invalid);
}
