sampler2D Source : register(s0);
float4 Size : register(c0);
float4 Control : register(c1);
float4 main(float2 pos:VPOS):COLOR0 {
    float y0=floor(pos.y)*16;float top=0,bottom=Size.w,valid=1,bad=0;
    [loop] for(int i=0;i<16;++i){float y=y0+i;if(y<Size.y){
        float4 v=tex2Dlod(Source,float4(.5,(y+.5)/Size.y,0,0));
        top=max(top,v.x);bottom=min(bottom,v.y);valid=min(valid,v.z);bad=max(bad,v.w);
    }}
    return float4(top,bottom,valid,bad);
}
