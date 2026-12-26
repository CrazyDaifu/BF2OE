sampler2D HudColor : register(s0);
sampler2D Aperture : register(s1);
sampler2D CurrentBounds : register(s2);
// Aperture uses native scene pixels; HUD uses its own render target dimensions.
float4 Dimensions : register(c0); // lens W,H, HUD W,H
float4 KnownBounds : register(c1);
float4 Mode : register(c2); // rows, GPU bounds, CPU alpha mask, max extent in px
float4 View : register(c3);
float4 main(float2 pos : VPOS) : COLOR0 {
    float2 uv=(floor(pos)+.5)/Dimensions.zw;
    float2 p=floor(uv*Dimensions.xy);
    float4 b=KnownBounds;
    if(Mode.y>.5)b=tex2Dlod(CurrentBounds,float4(.5,.5,0,0));
    float2 extent=b.zw-b.xy;
    bool valid=min(extent.x,extent.y)>=1&&max(extent.x,extent.y)<=Mode.w;
    if(Mode.x>.5)valid=valid&&min(extent.x,extent.y)>=2&&max(extent.x,extent.y)>=4&&
        all(b.xy>=View.xy+1)&&all(b.zw<=View.zw-1);
    // Dynamic bounds can be empty even though this draw has a recognition
    // identity. Scratch already contains the native HUD over its background.
    if(!valid)return tex2Dlod(HudColor,float4(uv,0,0));
    if(any(p<b.xy)||any(p>=b.zw)||any(p<View.xy)||any(p>=View.zw))discard;
    if(Mode.x>.5){
        float kind=tex2Dlod(Aperture,float4(.5,.5/Dimensions.y,0,0)).z;
        bool columns=kind==2;
        float2 q=columns?float2(p.y,p.x-b.x):p;
        float4 span=tex2Dlod(Aperture,float4(.5,(q.y+.5)/Dimensions.y,0,0));
        if((q.x<span.x||q.x>=span.y)&&(kind!=3||q.x<span.z||q.x>=span.w))discard;
    }else{
        float4 m=tex2Dlod(Aperture,float4((p+.5)/Dimensions.xy,0,0));
        if(m.a<1||(Mode.z<.5&&abs(m.r-1.0/255.0)>.00001))discard;
    }
    return tex2Dlod(HudColor,float4(uv,0,0));
}
