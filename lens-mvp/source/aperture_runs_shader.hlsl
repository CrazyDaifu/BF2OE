// Each node is a maximal run bounded by real walls. Positive overlap
// between neighboring rows is the only connection (four-neighbor rule).
sampler2D Open : register(s0);
sampler2D Choices : register(s1);
sampler2D Fast : register(s2);
sampler2D Runs : register(s3);
float4 Size : register(c0);
float4 Mode : register(c1);
float freeAt(float x,float y){return tex2Dlod(Open,float4((float2(x,y)+.5)/Size.xy,0,0)).a;}
float4 lineAt(float y){return tex2Dlod(Runs,float4(.5,(y+.5)/Size.y,0,0));}
bool contains(float4 r,float x){return (x>=r.x&&x<r.y)||(x>=r.z&&x<r.w);}
float4 verify(float y){
    if(y==0)return float4(0,0,3,0);
    float4 r=lineAt(y);
    if(r.y==0)return 0;
    float4 a=lineAt(y-1),b=lineAt(y+1);
    float miss=0,first=r.y-r.x,n=first+r.w-r.z;
    [loop]for(int group=0;group<40;++group){
        [loop]for(int i=0;i<192;++i){
            float k=group*192+i;
            if(k>=n)break;
            float x=k<first?r.x+k:r.z+k-first;
            if(!contains(a,x))miss=max(miss,freeAt(x,y-1));
            if(!contains(b,x))miss=max(miss,freeAt(x,y+1));
        }
        if((group+1)*192>=n)break;
    }
    return miss>.5?float4(-1,-1,-1,-1):r;
}
// Read four pixels at a time. Only mixed groups and transitions need
// per-pixel run accounting. This pass is skipped on any fast acceptance.
float4 main(float2 pos:VPOS):COLOR0{
    float4 h=tex2Dlod(Choices,float4(.25,.5,0,0));
    float4 v=tex2Dlod(Choices,float4(.75,.5,0,0));
    [branch]if(Mode.x>4.5){
        [branch]if(h.z>h.x||v.z>v.x){
            float y=floor(pos.y);
            if(h.z>h.x)return tex2Dlod(Fast,float4(.25,(y+.5)/Size.y,0,0));
            if(y>=v.z-v.x)return 0;
            return float4(tex2Dlod(Fast,float4(.75,(y+.5)/Size.y,0,0)).xy,2,0);
        }
        if(h.w<0||v.w<0)return 0;
        return verify(floor(pos.y));
    }
    if(h.z>h.x||v.z>v.x||h.w<0||v.w<0)return 0;
    float y=floor(pos.y);
    if(y<1||y>=Size.y-1||abs(y-Size.w)>Mode.y)return 0;
    float lo=max(0,Size.z-Mode.y-1),hi=min(Size.x-1,Size.z+Mode.y+1);
    float4 r=0;
    float start=0,prev=freeAt(lo,y);
    [loop]for(int group=0;group<10;++group){
        [loop]for(int i=0;i<192;++i){
            float x=lo+1+4*(group*192+i);
            if(x>hi)break;
            float4 taps=float4(freeAt(x,y),freeAt(x+1,y),freeAt(x+2,y),freeAt(x+3,y));
            [branch]if(any(taps!=prev)){
                [unroll]for(int j=0;j<4;++j){
                    float here=taps[j],at=x+j;
                    if(prev<.5&&here>.5)start=at;
                    if(prev>.5&&here<.5&&start>0&&at<=hi){
                        if(at-start<=Mode.y){
                            if(r.y==0)r.xy=float2(start,at);
                            else if(r.w==0)r.zw=float2(start,at);
                            else if(abs(start+at-2*Size.z)<abs(r.x+r.y-2*Size.z))r=float4(r.zw,start,at);
                        }
                        start=0;
                    }
                    prev=here;
                }
            }
        }
        if(lo+(group+1)*768>=hi)break;
    }
    return r;
}
