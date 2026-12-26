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
bool link(float2 a,float2 b){return max(a.x,b.x)<min(a.y,b.y);}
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
float4 certificate(){
    float4 prev=0;
    float left=Size.x,right=0,top=0,bottom=0,area=0;
    bool joined=true,failed=false;
    float distance=Size.x+Size.y;
    float lo=max(1,Size.w-Mode.y),hi=min(Size.y-2,Size.w+Mode.y);
    [loop]for(int group=0;group<40;++group){
        [loop]for(int i=0;i<192;++i){
            float y=lo+group*192+i;
            if(y>hi)break;
            float4 r=lineAt(y);
            if(r.y==0){
                if(y>=Size.w)break;
                prev=0;left=Size.x;right=0;area=0;joined=true;failed=false;distance=Size.x+Size.y;
            }else{
                if(r.x<0)failed=true;
                bool two=r.w>0;
                if(prev.y==0){top=y;joined=!two;}
                else{
                    bool aa=link(prev.xy,r.xy),ab=link(prev.xy,r.zw);
                    bool ba=link(prev.zw,r.xy),bb=link(prev.zw,r.zw);
                    bool p=aa||ab,q=ba||bb;
                    // Disconnected branches must join before either disappears.
                    if(!(p||q)||(!joined&&!(p&&q)))failed=true;
                    joined=!two||((aa||ba)&&(ab||bb)&&(joined||(aa&&ab)||(ba&&bb)));
                }
                if(y==Size.w){
                    distance=max(0,max(r.x-Size.z,Size.z-r.y+1));
                    if(two)distance=min(distance,max(0,max(r.z-Size.z,Size.z-r.w+1)));
                }
                left=min(left,r.x);right=max(right,max(r.y,r.w));bottom=y+1;
                area+=r.y-r.x+r.w-r.z;prev=r;
            }
        }
        if(lo+(group+1)*192>Size.w&&bottom<lo+(group+1)*192)break;
    }
    float w=right-left,h=bottom-top;
    if(failed||!joined||min(w,h)<12||max(w,h)>Mode.y||area<64)return 0;
    // With only the ADS axis as evidence, retain the fast path's shape
    // limits and require the axis inside the central region. Small occluders
    // may cross the axis but are never painted into the opening.
    if(Mode.z<1.5&&Mode.w<.5){
        float side=min(w,h);
        float2 offset=abs(float2(left+right-1,top+bottom-1)*.5-Size.zw);
        if(distance>0&&freeAt(Size.z,Size.w)>.5)return 0;
        if(side<max(12,min(Size.x,Size.y)*.035)||max(w,h)>2.4*side||
           area<.62*w*h||any(offset>.45*float2(w,h))||distance>.1*side)return 0;
    }else if(Mode.z<1.5){
        // Empty support must never downgrade to depth-only evidence.
        float2 uv=.5*float2(left+right,top+bottom)/Size.xy;
        float4 evidence=max(tex2Dlod(Open,float4(uv,0,0)),
            tex2Dlod(Open,float4((Size.zw+.5)/Size.xy,0,0)));
        if(dot(evidence,1)<.5)return 0;
    }
    float proximity=saturate(1-3*distance/min(w,h));
    float score=.4*saturate(area/(w*h))+.2*min(w,h)/max(w,h)+.4*proximity;
    if(proximity<=0||score<(Mode.z>1.5?.54:.68))return 0;
    return float4(left,top,right,bottom);
}
float4 main(float2 pos:VPOS):COLOR0{
    float4 h=tex2Dlod(Choices,float4(.25,.5,0,0));
    float4 v=tex2Dlod(Choices,float4(.75,.5,0,0));
    [branch]if(h.z>h.x||v.z>v.x){
        if(Mode.x>5.5)return h.z>h.x?h:v;
        float y=floor(pos.y);
        if(h.z>h.x)return tex2Dlod(Fast,float4(.25,(y+.5)/Size.y,0,0));
        if(y>=v.z-v.x)return 0;
        return float4(tex2Dlod(Fast,float4(.75,(y+.5)/Size.y,0,0)).xy,2,0);
    }
    if(h.w<0||v.w<0)return 0;
    [branch]if(Mode.x<5.5)return verify(floor(pos.y));
    return certificate();
}
