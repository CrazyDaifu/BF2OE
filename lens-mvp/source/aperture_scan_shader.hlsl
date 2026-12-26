// The first pass scans the seed chord and its recentered vertical span
// in one invocation. The second pass emits the exact horizontal intervals.
// The input is 1 where the original z=1 clear survived actual 1P occlusion.
sampler2D Open : register(s0);
sampler2D Axis : register(s1);
float4 Size : register(c0); // width, height, anchor x,y (pixel coordinates)
float4 Mode : register(c1); // pass, max diameter
// Lane 0 walks rows. Lane 1 walks columns with identical pixel tests.
static bool vertical;
float emptyAt(float2 p){
    return tex2Dlod(Open,float4(((vertical?p.yx:p)+.5)/Size.xy,0,0)).a;
}
// A rounded or angled end may extend one row beyond the middle column.
// Only cross to that row through an open pixel of the connected interior.
// A missing, disconnected or wider branch must still pass closure validation.
float capOffset(float x,float y,float side){
    float2 valid=1;
    float delta=0;
    [loop]for(int i=1;i<=64;++i){
        float2 q=float2(x-i,x+i);
        valid*=float2(emptyAt(float2(q.x,y)),emptyAt(float2(q.y,y)));
        float2 adjacent=float2(emptyAt(float2(q.x,y+side)),emptyAt(float2(q.y,y+side)))*valid;
        if(delta==0)delta=adjacent.x>.5?-float(i):adjacent.y>.5?float(i):0;
    }
    return delta;
}
float2 scan(float2 p,float2 dir){
    if(emptyAt(p)<.5)return 0;
    float center=dot(p,dir),limit=dot(vertical?Size.yx:Size.xy,dir);
    float left=-1,right=limit;
    // A missing wall, including one beyond the work budget, never closes a run.
    [loop]for(int block=0;block<4;++block){
        [loop]for(int k=0;k<192;++k){
            float start=block*384+k*2;
            if(start>=Mode.y)break;
            float l=5,r=5;
            [unroll]for(int tap=1;tap<=2;++tap){
                if(emptyAt(p-dir*(start+tap))<.5)l=min(l,float(tap));
                if(emptyAt(p+dir*(start+tap))<.5)r=min(r,float(tap));
            }
            if(left<0&&l<=4)left=center-start-l;
            if(right>=limit&&r<=4)right=center+start+r;
            if(left>=0&&right<limit)break;
        }
        if((left>=0&&right<limit)||(block+1)*384>=Mode.y)break;
    }
    if(left<1||right>=limit-1||right-left-1>Mode.y)return 0;
    return float2(left+1,right);
}
float4 main(float2 pos:VPOS):COLOR0 {
    vertical=pos.x>=1;
    float2 p=Size.zw;
    [branch]if(Mode.x>.5){
        float4 a=tex2Dlod(Axis,float4(vertical?.75:.25,.5,0,0));
        p=float2(a.w,floor(pos.y)+(vertical?a.x:0));
        if(a.z<.5||p.y<a.x||p.y>=a.y)return 0;
        float high=floor(a.z/256);
        float top=a.z-high*256-65;
        float bottom=high-65;
        p.x=a.w+(p.y==a.x?top:p.y==a.y-1?bottom:0);
    }
    else if(Mode.z>.5&&(vertical||Mode.z<1.5)){
        float4 best=0,runner=0;
        [loop]for(int k=0;k<49;++k){
            float y=floor(float(k)/7);
            float2 tile=float2(k-7*y,y);
            float4 candidate=tex2Dlod(Axis,float4((tile+.5)/7,0,0));
            if(candidate.z>best.z){
                if(best.w!=candidate.w&&best.w>0)runner=best;
                best=candidate;
            }else if(candidate.w>0&&candidate.w!=best.w&&candidate.z>runner.z)runner=candidate;
        }
        // A different independently supported opening can rescue a
        // failed primary in the same validation pass. A model seed wins.
        if(best.z>0)p=best.xy;
        if(vertical&&Mode.z<1.5&&best.w>0&&runner.z>0&&runner.w!=best.w)p=runner.xy;
    }
    if(vertical&&Mode.x<.5)p=p.yx;
    float2 chord=scan(p,float2(1,0));
    if(chord.y<=chord.x)return 0;
    [branch]if(Mode.x>.5)return float4(chord,1,0);
    if(chord.y-chord.x<12)return 0;
    // A hand entering from below moves the midpoint of the vertical
    // chord away from the wide part of the aperture. Keep the projected
    // scanline if it still lies inside that chord.
    p.x=vertical&&Mode.z>1.5&&Size.w>=chord.x&&Size.w<chord.y?
        Size.w:floor((chord.x+chord.y-1)*.5);
    float2 span=scan(p,float2(0,1));
    if(span.y-span.x<12)return 0;
    float above=capOffset(p.x,span.x,-1);
    float below=capOffset(p.x,span.y-1,1);
    float lo=span.x-(above!=0?1:0),hi=span.y+(below!=0?1:0);
    if(lo<2||hi>=(vertical?Size.x:Size.y)-1||hi-lo>Mode.y)return 0;
    return float4(lo,hi,(above+65)+(below+65)*256,p.x);
}
