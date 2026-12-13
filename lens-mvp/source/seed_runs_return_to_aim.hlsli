// Only the final 1x1 reduction receives Control.w==3. Tag -0.75 checks
// both a return to aim and a current chain anchored at the last midpoint.
sampler2D PreviousBounds : register(s2);
float4 returnToAim(float4 box,float tag) {
    if(tag!=-.75)return box;
    float4 prev=tex2Dlod(PreviousBounds,float4(.5,.5,0,0));
    float2 e=box.zw-box.xy,old=prev.zw-prev.xy;
    float2 delta=(box.xy+box.zw-prev.xy-prev.zw)*.5;
    float limit=min(1.25*max(old.x,old.y),.30*min(Size.z,Size.w));
    if(any(old<=0)||any(e<.60*old)||any(e>1.6*old)||dot(delta,delta)>limit*limit)return 0;
    return box;
}
