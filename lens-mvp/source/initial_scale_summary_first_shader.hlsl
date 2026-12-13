sampler2D Mask : register(s0);
sampler2D Display : register(s1);
float4 Size : register(c0); // input logical width/height, full width/height
float4 Control : register(c1); // display width/height
float4 main(float2 pos:VPOS):COLOR0 {
 float halfWidth=ceil(Size.x/4),plane=floor(pos.x)>=halfWidth?1:0;
 float2 base=float2(floor(pos.x)-plane*halfWidth,floor(pos.y))*4;
 float4 r=plane<.5?float4(Size.zw,0,0):float4(0,0,0,0);
 [loop]for(int y=0;y<4;++y){[loop]for(int x=0;x<4;++x){float2 p=base+float2(x,y);
  if(p.x<Size.x&&p.y<Size.y){float on=tex2Dlod(Mask,float4((p+.5)/Size.xy,0,0)).a;
   if(plane<.5){if(on>.5){r.xy=min(r.xy,p);r.zw=max(r.zw,p+1);}}
   else {r.x+=on;if(p.x<Control.x&&p.y<Control.y)r.y=max(r.y,tex2Dlod(Display,float4((p+.5)/Control.xy,0,0)).a);}
  }
 }}return r;
}
