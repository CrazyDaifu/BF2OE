// Each selected row must be completely sealed against the adjacent rows.
// Check the entire exposed interval, including flat end caps and diagonal
// contacts. Never bridge a gap based on shape similarity or previous frames.
sampler2D Open : register(s0);
sampler2D Axis : register(s1);
sampler2D Rows : register(s2);
float4 Size : register(c0);
float4 row(float y){return tex2Dlod(Rows,float4(.5,(y+.5)/Size.y,0,0));}
float openAt(float x,float y){return tex2Dlod(Open,float4((float2(x,y)+.5)/Size.xy,0,0)).a;}
float4 main(float2 pos:VPOS):COLOR0{
    float4 a=tex2Dlod(Axis,float4(.5,.5,0,0));
    float y=floor(pos.y);
    if(a.z<.5||y<a.x||y>=a.y)return 0;
    float4 r=row(y);
    if(r.z<.5||r.y<=r.x)return 0;
    [unroll]for(int side=-1;side<=1;side+=2){
        float v=y+side;
        float4 t=row(v);
        bool cap=v<a.x||v>=a.y;
        if(!cap&&(t.z<.5||max(t.x,r.x)>=min(t.y,r.y)))return 0;
        // A deep inward notch or abrupt branch is ambiguous, even when closed.
        // A faceted tube can end in a single off-axis pixel. Allow only a
        // contained terminal sliver; all exposed neighbors still need a wall.
        bool tip=(y==a.x||y==a.y-1)&&r.y-r.x<=2&&r.x>=t.x&&r.y<=t.y;
        bool nextTip=(v==a.x||v==a.y-1)&&t.y-t.x<=2&&t.x>=r.x&&t.y<=r.y;
        if(!cap&&!tip&&!nextTip&&max(abs(t.x-r.x),abs(t.y-r.y))>max(6,ceil((a.y-a.x)*.12)))return 0;
        // Scan only exposed edges, not the shared interior of every pair.
        float lo=r.x-1,hi=r.y+1;
        float skip=cap?0:max(0,min(hi,t.y)-max(lo,t.x));
        float split=max(lo,t.x);
        [loop]for(int block=0;block<9;++block){
            [loop]for(int k=0;k<192;++k){
                float x=lo+block*192+k;
                if(x>=split)x+=skip;
                if(x>=hi)break;
                if(openAt(x,v)>.5)return 0;
            }
            if(lo+(block+1)*192+skip>=hi)break;
        }
    }
    return float4(r.xy,1,r.y-r.x);
}
