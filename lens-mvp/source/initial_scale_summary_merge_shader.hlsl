sampler2D Source : register(s0);
float4 Size : register(c0); // input logical width/height, full width/height
float4 main(float2 pos:VPOS):COLOR0 {
 float halfWidth=ceil(Size.x/4),plane=floor(pos.x)>=halfWidth?1:0;
 float2 base=float2(floor(pos.x)-plane*halfWidth,floor(pos.y))*4;
 float4 r=plane<.5?float4(Size.zw,0,0):float4(0,0,0,0);
 [loop]for(int y=0;y<4;++y){[loop]for(int x=0;x<4;++x){float2 p=base+float2(x,y);
  if(p.x<Size.x&&p.y<Size.y){float4 v=tex2Dlod(Source,float4((p.x+plane*Size.x+.5)/(2*Size.x),(p.y+.5)/Size.y,0,0));
   if(plane<.5){r.xy=min(r.xy,v.xy);r.zw=max(r.zw,v.zw);}else{r.x+=v.x;r.y=max(r.y,v.y);}
  }
 }}return r;
}
