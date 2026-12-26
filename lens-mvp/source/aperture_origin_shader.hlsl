// Four chords are a ranking hint only. Nothing here can authorize pixels:
// scan, validate and bounds still verify the selected opening at full resolution.
sampler2D Open : register(s0);
sampler2D Surface : register(s1);
float4 Size : register(c0);
float4 Mode : register(c1);
float4 Guide0 : register(c2);
float4 Guide1 : register(c3);
float4 Guide2 : register(c4);
float4 Guide3 : register(c5);
float openAt(float2 p){return tex2Dlod(Open,float4((p+.5)/Size.xy,0,0)).a;}
float4 support(float2 p){return tex2Dlod(Surface,float4((p+.5)/Size.xy,0,0));}
float4 main(float2 pos:VPOS):COLOR0{
    float pitch=clamp(floor(Size.y/18.75),8,64);
    float2 grid=floor(pos)+1;
    float2 p=Size.zw+(grid-4)*pitch;
    float4 g=0;
    [branch]if(Mode.w>1.5){
        // Partition the existing 49 threads; no second draw or full-screen pass.
        float count=Mode.w*.5;
        float index=grid.x+grid.y*7-8;
        float side=count<1.5?5:3;
        float lane=floor(index/(side*side));
        if(lane<count){
            g=lane==0?Guide0:lane<1.5?Guide1:lane<2.5?Guide2:Guide3;
            float k=index-lane*side*side;
            float row=floor(k/side);
            float2 offset=float2(k-row*side,row)-(side*.5-.5);
            float localPitch=clamp(floor(g.z*.19+.5),3,pitch);
            p=g.xy+offset*localPitch;
        }else{
            // Keep a symmetric coarse ring for wrong or clipped projections.
            float k=fmod(index*17,49);
            float y=floor(k/7);
            p=index==48?floor(Size.xy*.5):Size.zw+(float2(k-y*7,y)-3)*pitch;
        }
    }
    if(any(p<2)||any(p>=Size.xy-2)||openAt(p)<.5)return 0;
    float4 hits=0;
    // Coarse taps may skip a thin wall. Only the exact pass decides closure.
    [loop]for(int i=0;i<192;++i){
        float t=1+2*i;
        if(t>Mode.y)break;
        float2 x=float2(t,0),y=x.yx;
        float4 tap=float4(openAt(p-x),openAt(p+x),openAt(p-y),openAt(p+y));
        hits+=float4(hits==0)*float4(tap<.5)*t;
        if(all(hits>0))break;
    }
    float2 span=hits.xz+hits.yw;
    if(any(hits==0)||any(span<12)||any(span>Mode.y+4))return 0;
    float2 mid=floor(p+.5*(hits.yw-hits.xz)+.5);
    if(any(mid<2)||any(mid>=Size.xy-2)||openAt(mid)<.5)return 0;
    float2 offset=abs(mid-Size.zw);
    float distance=max(offset.x,offset.y);
    float smaller=min(span.x,span.y),larger=max(span.x,span.y);
    if(g.w!=0){
        float2 delta=abs(mid-g.xy);
        distance=max(delta.x,delta.y);
    }
    if(distance>3.5*pitch)return 0;
    float evidence=0,owner=0;
    if(Mode.w>.5){
        float2 dx=float2(span.x*.22,0),dy=float2(0,span.y*.22);
        // Each draw owns a channel. Do not assemble a false pane from
        // partial coverage of several unrelated overlays.
        float4 scores=support(mid)*2+support(mid-dx)+support(mid+dx)+support(mid-dy)+support(mid+dy);
        if(g.w!=0){
            float4 active=1-step(.5,abs(abs(g.w)-float4(1,2,3,4)));
            scores*=active;
            if(dot(scores,1)<2)return 0;
        }
        evidence=max(max(scores.x,scores.y),max(scores.z,scores.w));
        float4 leaders=step(evidence,scores);
        if(evidence>=3&&dot(leaders,1)==1)owner=dot(leaders,float4(1,2,3,4));
    }
    // Uncorroborated secondary holes must be near the active sight.
    if(evidence==0&&(larger>3*smaller||distance>max(1.5*pitch,smaller)))return 0;
    float balance=min(min(hits.x,hits.y),min(hits.z,hits.w))/larger;
    float score=8+min(evidence,4)*2+smaller/larger+balance-distance/pitch;
    if(g.w!=0){
        float nearAxis=length(mid-Size.xy*.5)/pitch;
        score+=(g.w>0?1.0:.25)-min(3,nearAxis*.35);
    }else if(Mode.w>1.5&&evidence==0)return 0;
    return float4(mid,score,owner);
}
