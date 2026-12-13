sampler2D Source : register(s0);
float4 Size : register(c0);
float4 main(float2 pos:VPOS):COLOR0{float4 r=0;float2 base=floor(pos)*4;
 [loop]for(int y=0;y<4;++y){[loop]for(int x=0;x<4;++x){float2 p=base+float2(x,y);if(p.x<Size.x&&p.y<Size.y)r=max(r,tex2Dlod(Source,float4((p+.5)/Size.xy,0,0)));}}return r;}
