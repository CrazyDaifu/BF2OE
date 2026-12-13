sampler2D Source : register(s0);
float4 Size : register(c0);
float4 main(float2 pos:VPOS):COLOR0{float4 r=0;float x=floor(pos.x),start=floor(pos.y)*16;
 [loop]for(int i=0;i<16;++i){float y=start+i;if(y<Size.y)r+=tex2Dlod(Source,float4((x+.5)/2,(y+.5)/Size.y,0,0));}
 if(x<1){float cx=floor(r.x/4096),cy=floor(r.z/4096);r+=float4(-cx*4096,cx,-cy*4096,cy);}return r;}
