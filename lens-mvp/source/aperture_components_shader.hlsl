// Four independent masks share one color texture. Bounds are tiled 2 by 2.
sampler2D InputMap : register(s0);
sampler2D Decision : register(s1);
sampler2D Coverage : register(s2);
sampler2D DepthRows : register(s3);
sampler2D DepthBox : register(s4);
float4 Allowed : register(c2);
float4 Resolve : register(c3); // x: independent pane pass with certified depth fallback
float4 Ranks : register(c4); // stable material slot, not draw order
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
        float best=-1,bestRank=1e6;
        bool tooLarge=false;
        [loop]for(int i=0;i<4;++i){
            float4 b=tex2Dlod(InputMap,float4((tile(i)+.5)*.5,0,0));
            float2 span=b.zw-b.xy;
            float strength=dot(channel(i),Allowed);
            if(i>=Policy.y||strength<.5||any(span<3))continue;
            if(any(span>Policy.z)){tooLarge=true;continue;}
            if(any(b.xy<1)||any(b.zw>=Size.xy))continue;
            float2 center=(b.xy+b.zw)*.5;
            float4 id=channel(i);
            float visible=0;
            [unroll]for(int t=0;t<5;++t){
                float2 delta=t==0?0:t<3?float2(t==1?-.24:.24,0):float2(0,t==3?-.24:.24);
                visible+=dot(id,tex2Dlod(Coverage,float4((center+delta*span)/Size.xy,0,0)));
            }
            if(visible<3)continue;
            float distance=length(center-Size.xy*.5)/min(Size.x,Size.y);
            float score=strength-distance+.01*visible+.025*Policy.w*dot(id,saturate(previous));
            // A candidate without an optical center cannot displace the
            // current aperture. Ties use the stable slot, never queue order.
            if(Resolve.x>.5&&any(abs(center-Size.xy*.5)>max(span*.5,3.5*clamp(floor(Size.y/18.75),8,64))))continue;
            float rank=dot(id,Ranks);
            if(score>best||(score==best&&rank<bestRank)){
                best=score;bestRank=rank;winner=id;
            }
        }
        if(Resolve.x>.5&&!tooLarge&&(best<0||Resolve.x>1.5)){
            // A physically bowed rectangular pane may extend under its
            // housing. Prefer a certified inner aperture on that same plane.
            float4 depth=tex2Dlod(DepthBox,float4(.5,.5,0,0));
            float2 dim=depth.zw-depth.xy;
            if(all(dim>=3)&&all(dim<=Policy.z)&&all(depth.xy>=1)&&all(depth.zw<Size.xy)){
                if(best<0)return float4(-1,0,0,0);
                float2 loc=float2(winner.y+winner.w,winner.z+winner.w);
                float4 pane=tex2Dlod(InputMap,float4((loc+.5)*.5,0,0));
                if(all(depth.xy>=pane.xy-1)&&all(depth.zw<=pane.zw+1)&&
                   all((pane.xy+pane.zw)*.5>=depth.xy)&&all((pane.xy+pane.zw)*.5<depth.zw))
                    return float4(-1,0,0,0);
            }
        }
        if(Resolve.x>.5&&best<0&&tooLarge)return float4(0,-1,0,0);
        return winner;
    }
    float4 active=tex2Dlod(Decision,float4(.5,.5,0,0));
    [branch]if(Resolve.x>.5&&active.x<-.5){
        float4 b=tex2Dlod(DepthBox,float4(.5,.5,0,0));
        if(Policy.x<3.5)return b;
        if(any(p<b.xy)||any(p>=b.zw))return 0;
        float kind=tex2Dlod(DepthRows,float4(.5,.5/Size.y,0,0)).z;
        float2 q=kind==2?float2(p.y,p.x-b.x):p;
        float4 runs=tex2Dlod(DepthRows,float4(.5,(q.y+.5)/Size.y,0,0));
        float hit=(q.x>=runs.x&&q.x<runs.y)||(kind==3&&q.x>=runs.z&&q.x<runs.w);
        return float4(hit/255,0,0,hit);
    }
    if(dot(active,1)<.5)return 0;
    if(Policy.x<3.5){
        float2 loc=float2(active.y+active.w,active.z+active.w);
        return tex2Dlod(InputMap,float4((loc+.5)*.5,0,0));
    }
    float inside=step(.5,dot(active,tex2Dlod(InputMap,float4((p+.5)/Size.xy,0,0))));
    return float4(inside/255,0,0,inside);
}
