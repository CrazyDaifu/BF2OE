// Each node is a maximal run bounded by real walls. Positive overlap
// between neighboring rows is the only connection (four-neighbor rule).
sampler2D Open : register(s0);
sampler2D Choices : register(s1);
sampler2D Runs : register(s3);
float4 Size : register(c0);
float4 Mode : register(c1);
#include "aperture_shape.hlsli"
float freeAt(float x,float y){return tex2Dlod(Open,float4((float2(x,y)+.5)/Size.xy,0,0)).a;}
float4 lineAt(float y){return tex2Dlod(Runs,float4(.5,(y+.5)/Size.y,0,0));}
bool link(float2 a,float2 b){return max(a.x,b.x)<min(a.y,b.y);}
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
    if(failed||!joined||!windowSize(w,h,area))return 0;
    // With only the ADS axis as evidence, retain the fast path's shape
    // limits and require the axis inside the central region. Small occluders
    // may cross the axis but are never painted into the opening.
    if(pureHole()){
        float side=min(w,h);
        float2 offset=abs(float2(left+right-1,top+bottom-1)*.5-Size.zw);
        if(distance>0&&freeAt(Size.z,Size.w)>.5)return 0;
        if(any(offset>.45*float2(w,h))||distance>.1*side)return 0;
    }else if(Mode.z<1.5){
        // Empty support must never downgrade to depth-only evidence.
        float2 uv=.5*float2(left+right,top+bottom)/Size.xy;
        float4 evidence=max(tex2Dlod(Open,float4(uv,0,0)),
            tex2Dlod(Open,float4((Size.zw+.5)/Size.xy,0,0)));
        if(dot(evidence,1)<.5)return 0;
    }
    float proximity=saturate(1-3*distance/min(w,h));
    float score=windowScore(w,h,area,proximity);
    if(proximity<=0||score<(Mode.z>1.5?.54:.68))return 0;
    return float4(left,top,right,bottom);
}
// A centered cross can cut a fullscreen opening into well-sealed
// half/quarter windows. Test only the final inferred box, not every row.
// A true rim has thickness or curvature. A divider has a straight wall
// near the optical axis and open pixels well inside BOTH sides.
bool splitWindow(float4 b){
    float2 span=b.zw-b.xy;
    float shortSide=min(Size.x,Size.y);
    if(Mode.w>0||min(span.x,span.y)<.10*shortSide||max(span.x,span.y)<.22*shortSide)return false;
    float2 center=floor(Size.xy*.5);
    float2 wall=abs(b.xy-center)<abs(b.zw-center)?b.xy-1:b.zw;
    float2 distance=abs(wall-center);
    float band=max(2,ceil(shortSide*.018));
    if(min(distance.x,distance.y)>band)return false;
    // A thin offset 3D rim can also have open scenery beyond it.
    // Require a surrounding screen mask or two independent dividers.
    float corners=freeAt(1,1)+freeAt(Size.x-2,1)+freeAt(1,Size.y-2)+freeAt(Size.x-2,Size.y-2);
    float dividers=0;
    [loop]for(int d=0;d<2;++d){
        float2 axis=d==0?float2(1,0):float2(0,1);
        if(dot(axis,distance)>band)continue;
        float2 delta=axis*max(band*2+1,floor(.32*dot(span,axis)));
        float votes=0;
        [loop]for(int k=1;k<=4;++k){
            float2 q=lerp(floor(b.xy+span*(k*.2)),wall,axis);
            votes+=(1-freeAt(q.x,q.y))*freeAt(q.x+delta.x,q.y+delta.y)*freeAt(q.x-delta.x,q.y-delta.y);
        }
        if(votes>=3)dividers+=1;
    }
    return dividers>=2||(dividers>=1&&corners<.5);
}
float4 main(float2 pos:VPOS):COLOR0{
    float4 h=tex2Dlod(Choices,float4(.25,.5,0,0));
    float4 v=tex2Dlod(Choices,float4(.75,.5,0,0));
    float4 chosen=h.z>h.x?h:v;
    [branch]if(chosen.z<=chosen.x){
        if(h.w<0||v.w<0)return 0;
        chosen=certificate();
    }
    return splitWindow(chosen)?0:chosen;
}
