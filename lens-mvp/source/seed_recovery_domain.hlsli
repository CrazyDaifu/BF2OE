sampler2D PrimaryBounds : register(s1);
sampler2D PreviousBounds : register(s2);
float4 View : register(c0);
float4 Frame : register(c1); // source width, height, maximum extent, recovery half span

bool allowedBounds(float4 bounds) {
    const float2 span=bounds.zw-bounds.xy;
    return all(bounds.xy>=View.xy+1)&&all(bounds.zw<=View.zw-1)&&
           min(span.x,span.y)>=2&&max(span.x,span.y)>=4&&max(span.x,span.y)<=Frame.z;
}
bool recoveryDomain(out float4 previous,out float4 search) {
    previous=0;
    search=0;
    if(allowedBounds(tex2Dlod(PrimaryBounds,float4(.5,.5,0,0))))return false;
    previous=tex2Dlod(PreviousBounds,float4(.5,.5,0,0));
    if(!allowedBounds(previous))return false;
    const float2 margin=clamp(floor((previous.zw-previous.xy)*.22),4,24);
    const float2 center=floor((View.xy+View.zw)*.5);
    search=float4(max(max(View.xy,center-Frame.w),previous.xy-margin),
                  min(min(View.zw,center+Frame.w),previous.zw+margin));
    return all(search.zw>search.xy)&&all(search.zw-search.xy<=384);
}
