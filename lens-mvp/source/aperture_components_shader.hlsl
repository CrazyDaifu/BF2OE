// Four independent masks share one color texture. Bounds are tiled 2 by 2.
sampler2D InputMap : register(s0);
sampler2D Decision : register(s1);
sampler2D Coverage : register(s2);
float4 Size : register(c0); // physical input WH, per-lane output WH
float4 Policy : register(c1); // pass, channel count, pixel cap, prior valid
float4 channel(float i){return 1-step(.5,abs(float4(0,1,2,3)-i));}
float2 tile(float i){float y=floor(i*.5);return float2(i-y*2,y);}
float4 main(float2 pos:VPOS):COLOR0{
    float2 p=floor(pos);
    [branch]if(Policy.x<1.5){
        float2 quadrant=floor(p/Size.zw);
        float lane=quadrant.x+2*quadrant.y;
        float4 b=float4(65535,65535,0,0);
        if(lane>=Policy.y)return b;
        float2 start=(p-quadrant*Size.zw)*4;
        float2 extent=Policy.x<.5?Size.xy:Size.xy*.5;
        float2 base=Policy.x<.5?0:quadrant*extent;
        [loop]for(int y=0;y<4;++y){
            [unroll]for(int x=0;x<4;++x){
                float2 q=start+float2(x,y);
                if(all(q<extent)){
                    float4 v=tex2Dlod(InputMap,float4((base+q+.5)/Size.xy,0,0));
                    if(Policy.x<.5){
                        if(dot(v,channel(lane))<.5)continue;
                        v=float4(q,q+1);
                    }
                    b.xy=min(b.xy,v.xy);b.zw=max(b.zw,v.zw);
                }
            }
        }
        return b;
    }
    [branch]if(Policy.x<2.5){
        float4 previous=tex2Dlod(Decision,float4(.5,.5,0,0));
        float4 winner=0;
        float best=-1;
        [loop]for(int i=0;i<4;++i){
            float4 b=tex2Dlod(InputMap,float4((tile(i)+.5)*.5,0,0));
            float2 span=b.zw-b.xy;
            if(i>=Policy.y||any(span<3)||any(span>Policy.z)||any(b.xy<1)||any(b.zw>=Size.xy))continue;
            float2 center=(b.xy+b.zw)*.5;
            float4 id=channel(i);
            float visible=0;
            [unroll]for(int t=0;t<5;++t){
                float2 delta=t==0?0:t<3?float2(t==1?-.24:.24,0):float2(0,t==3?-.24:.24);
                visible+=dot(id,tex2Dlod(Coverage,float4((center+delta*span)/Size.xy,0,0)));
            }
            if(visible<3)continue;
            float distance=length(center-Size.xy*.5)/min(Size.x,Size.y);
            float score=1-distance+.01*visible+.025*Policy.w*dot(id,previous);
            if(score>best){best=score;winner=id;}
        }
        return winner;
    }
    float4 active=tex2Dlod(Decision,float4(.5,.5,0,0));
    if(dot(active,1)<.5)return 0;
    if(Policy.x<3.5){
        float2 loc=float2(active.y+active.w,active.z+active.w);
        return tex2Dlod(InputMap,float4((loc+.5)*.5,0,0));
    }
    float inside=step(.5,dot(active,tex2Dlod(InputMap,float4((p+.5)/Size.xy,0,0))));
    return float4(inside/255,0,0,inside);
}
