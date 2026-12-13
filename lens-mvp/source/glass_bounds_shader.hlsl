// Reduce the current K1 row summary without a CPU fence. Two texels per
// block hold the box and (area, chain starts, invalid rows, center hit).
sampler2D Source : register(s0);
sampler2D PriorSize : register(s1);
float4 Frame : register(c0); // width, height, maximum span, pass

float4 main(float2 pos:VPOS):COLOR0 {
    // Fold four binary levels per draw. Keep the original first pass for
    // exact ID decoding and combine only its integer row statistics.
    [branch] if(Frame.w<0){
        float4 acc=float4(Frame.z,-1,0,0);
        float2 p=floor(pos);
        [loop] for(int k=0;k<16;k++){
            float x=p.x*16+k;
            if(x>=Frame.x)break;
            float4 a=tex2Dlod(Source,float4((float2(x,p.y)+.5)/Frame.xy,0,0));
            acc.x=min(acc.x,a.x);acc.y=max(acc.y,a.y);acc.zw+=a.zw;
        }
        // Last K1 merge only. A negative tag encodes the start of a
        // proven single gap. Its length is already known from the count.
        // If every missing pixel is in that gap, both other runs are solid.
        [branch] if(Frame.w==-2&&acc.w==0&&acc.z>1){
            float missing=acc.y-acc.x+1-acc.z;
            [branch] if(missing>0&&acc.y-acc.x<384){
                float first=-1;
                [loop] for(int block=0;block<2;block++){
                    [loop] for(int i=0;i<192;i++){
                        float x=acc.x+block*192+i;
                        if(x>acc.y|| (first>=0&&x>=first+missing))break;
                        float4 id=tex2Dlod(PriorSize,float4((x+.5)/Frame.z,(p.y+.5)/Frame.y,0,0));
                        bool hit=abs(id.r-1.0/255.0)<.00001&&id.g==0&&id.b==0&&id.a==1;
                        if(!hit&&first<0)first=x;
                        if(hit&&first>=0)return acc;
                    }
                }
                if(first>acc.x&&first+missing<=acc.y)acc.w=-1-first;
            }
        }
        return acc;
    }
    float4 box=float4(Frame.xy,0,0),stats=0;
    [branch] if(Frame.w==0){
        float start=floor(pos.y)*32;
        float4 prev=tex2Dlod(Source,float4(.5,(start-.5)/Frame.y,0,0));
        float2 aim=floor(Frame.xy*.5);
        [loop] for(int i=0;i<32;i++){
            float y=start+i;
            if(y>=Frame.y)break;
            float4 row=tex2Dlod(Source,float4(.5,(y+.5)/Frame.y,0,0));
            if(row.w!=0)stats.z=1;
            if(row.z>0){
                if(row.x<=0||row.y>=Frame.x-1||y==0||y>=Frame.y-1||row.z!=row.y-row.x+1)stats.z=1;
                if(prev.z==0||row.x>prev.y||row.y<prev.x)stats.y++;
                stats.x+=row.z;
                if(y==aim.y&&row.x<=aim.x&&aim.x<=row.y)stats.w=1;
                box.xy=min(box.xy,float2(row.x,y));
                box.zw=max(box.zw,float2(row.y+1,y+1));
            }
            prev=row;
        }
        return pos.x<1?box:stats;
    }
    float blocks=ceil(Frame.y/32);
    [loop] for(int j=0;j<128;j++){
        if(j>=blocks)break;
        float v=(j+.5)/blocks;
        float4 b=tex2Dlod(Source,float4(.25,v,0,0));
        box.xy=min(box.xy,b.xy);box.zw=max(box.zw,b.zw);
        stats+=tex2Dlod(Source,float4(.75,v,0,0));
    }
    float2 span=box.zw-box.xy;
    bool valid=stats.x>=4&&stats.y==1&&stats.z==0&&all(span>=2)&&all(span<=Frame.z);
    // Only a centered, complete proof updates size. Never store pixels or position.
    [branch] if(Frame.w>=3){
        if(!valid||stats.w==0){
            if(Frame.w==3)discard;
            return 0;
        }
        return float4(span,stats.x,1);
    }
    if(!valid)return 0;
    if(stats.w>0)return box;
    if(Frame.w!=2)return 0;
    float3 old=tex2Dlod(PriorSize,float4(.5,.5,0,0)).xyz;
    float3 current=float3(span,stats.x);
    if(any(old<=0)||any(current<old*.75)||any(current>old*1.25)||
       any(abs(box.xy+box.zw-Frame.xy)>2*old.xy))return 0;
    return box;
}
