sampler2D Source : register(s0);
float4 Size : register(c0);
float4 Control : register(c1);
float4 main(float2 pos:VPOS):COLOR0 {
    float2 p=floor(pos);float left=-1,right=Size.z,valid=0,bad=0;
    [loop] for(int i=0;i<16;++i){float x=p.x*16+i;if(x<Size.x){
        float4 v=tex2Dlod(Source,float4((x+.5)/Size.x,(p.y+.5)/Size.y,0,0));
        left=max(left,v.x);right=min(right,v.y);valid=max(valid,v.z);bad=max(bad,v.w);
    }}
    return float4(left+Control.z,right,valid,bad);
}
