// 4x4 min/max reduction, including partial right/bottom blocks.
sampler2D Source : register(s0);
float4 Size : register(c0); // input width/height, original width/height
float4 main(float2 pos : VPOS) : COLOR0 {
    float2 origin=floor(pos)*4;
    float4 bounds=float4(Size.zw,0,0);
    [unroll] for(int y=0;y<4;++y) {
        [unroll] for(int x=0;x<4;++x) {
            float2 p=origin+float2(x,y);
            if(p.x<Size.x && p.y<Size.y) {
                float4 value=tex2Dlod(Source,float4((p+.5)/Size.xy,0,0));
                bounds.xy=min(bounds.xy,value.xy);
                bounds.zw=max(bounds.zw,value.zw);
            }
        }
    }
    return bounds;
}
