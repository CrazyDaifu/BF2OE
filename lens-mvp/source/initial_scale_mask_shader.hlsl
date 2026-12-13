sampler2D Rows : register(s0);
sampler2D Bounds : register(s1);
sampler2D Axis : register(s2);
float4 Size : register(c0); // full width/height
float4 Control : register(c1); // display width/height, axis width
float4 main(float2 pos:VPOS):COLOR0 {
 float2 p=floor(pos);
 float sx=tex2Dlod(Axis,float4((p.x+.5)/Control.z,.25,0,0)).x;
 float sy=tex2Dlod(Axis,float4((p.y+.5)/Control.z,.75,0,0)).x;
 float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));
 float on=0;
 if(sx>=0&&sy>=b.y&&sy<b.w){float4 r=tex2Dlod(Rows,float4(.5,(sy+.5)/Size.y,0,0));
  if(r.z>.5&&r.w<.5&&sx>=r.x&&sx<r.y)on=1;}
 return float4(on,on,on,on);
}
