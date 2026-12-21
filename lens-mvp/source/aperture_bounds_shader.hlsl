sampler2D Rows : register(s0);
sampler2D Axis : register(s1);
float4 Size : register(c0);
float4 Mode : register(c1);
float4 Model : register(c2);
float4 main(float2 pos:VPOS):COLOR0{
    float4 a=tex2Dlod(Axis,float4(.5,.5,0,0));
    if(a.z<.5)return 0;
    float l=Size.x,r=0,area=0;
    [loop]for(int group=0;group<8;++group){
        [loop]for(int i=0;i<192;++i){
            float y=a.x+group*192+i;
            if(y>=a.y)break;
            float4 t=tex2Dlod(Rows,float4(.5,(y+.5)/Size.y,0,0));
            if(t.z<.5)return 0;
            area+=t.w;l=min(l,t.x);r=max(r,t.y);
        }
        if(a.x+(group+1)*192>=a.y)break;
    }
    float w=r-l,h=a.y-a.x;
    if(min(w,h)<max(12,min(Size.x,Size.y)*.035)||max(w,h)>Mode.y||
       max(w,h)>2.4*min(w,h)||area<.62*w*h)return 0;
    if(abs((l+r-1)*.5-a.w)>.18*w)return 0;
    if(Model.z>Model.x){
        float2 size=Model.zw-Model.xy;
        float2 extent=float2(w,h);
        float2 center=float2(l+r,a.x+a.y)*.5;
        // A foreground hole, another optic or an oversized outer ring must
        // not become the mask just because it contains the same seed.
        if(any(extent<size*.65)||any(extent>size*1.10)||
           any(abs(center-Size.zw)>size*.16))return 0;
    }
    return float4(l,a.x,r,a.y);
}
