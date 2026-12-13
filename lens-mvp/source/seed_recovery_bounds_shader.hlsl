sampler2D Rows : register(s0);
#include "seed_recovery_domain.hlsli"

float4 readRow(float y) {
    return tex2Dlod(Rows,float4(.5,(y+.5)/Frame.y,0,0));
}
float4 main(float2 pixel:VPOS):COLOR0 {
    float4 last,search;
    if(!recoveryDomain(last,search))return 0;
    float latestGrowth=search.y-1,firstShrink=search.w,top=search.w,bottom=search.y;
    [loop] for(int block=0;block<2;++block) {
        [loop] for(int rowIndex=0;rowIndex<192;++rowIndex) {
            const float y=search.y+block*192+rowIndex;
            if(y>=search.w)break;
            const float4 row=readRow(y);
            if(row.w>=4)return 0;
            if(frac(row.w*.5)>.25)latestGrowth=y;
            if(row.w>=2)firstShrink=min(firstShrink,y);
            if(row.z>0){top=min(top,y);bottom=max(bottom,y+1);}
        }
        if(search.y+(block+1)*192>=search.w)break;
    }
    if(latestGrowth<top||latestGrowth>=firstShrink)return 0;
    // Before the peak every row is a subset of the next; after it every
    // row is a subset of the previous. A full peak row proves one component
    // with no enclosed gap, even when edge occlusion splits some rows.
    const float4 peak=readRow(latestGrowth);
    if(peak.z<=0||peak.z!=peak.y-peak.x)return 0;
    const float4 now=float4(peak.x,top,peak.y,bottom);
    const float2 overlap=min(last.zw,now.zw)-max(last.xy,now.xy);
    const float2 lastSpan=last.zw-last.xy,nowSpan=now.zw-now.xy;
    if(!allowedBounds(now)||any(overlap<.5*min(lastSpan,nowSpan))||
       any(nowSpan<lastSpan*.60)||any(nowSpan>lastSpan*1.60))return 0;
    return now;
}
