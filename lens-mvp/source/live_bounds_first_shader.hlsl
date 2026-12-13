// Current exact-ID1 coverage -> original-pixel minXY / exclusive maxXY.
// Empty texels use (fullWidth, fullHeight, 0, 0). No CPU result/readback.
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
                // Same admitted ID1 as gpu_summary; never admit another ID.
                if(abs(value.r-1.0/255.0)<.00001 && value.g==0 && value.b==0 && value.a==1) {
                    bounds.xy=min(bounds.xy,p);
                    bounds.zw=max(bounds.zw,p+1);
                }
            }
        }
    }
    return bounds;
}
