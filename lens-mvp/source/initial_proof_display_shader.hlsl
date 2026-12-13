sampler2D Rows : register(s0);
sampler2D Bounds : register(s1);
float4 Size : register(c0); // full width/height, display width/height
float4 main(float2 pos:VPOS):COLOR0 {
 float2 cell=floor(pos);float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));
 float2 lo=floor(cell*Size.xy/Size.zw);
 float2 hi=ceil((cell+1)*Size.xy/Size.zw);
 // Correct float division rounding using exactly representable integer products.
 if(lo.x*Size.z>cell.x*Size.x)lo.x-=1;
 if((lo.x+1)*Size.z<=cell.x*Size.x)lo.x+=1;
 if(lo.y*Size.w>cell.y*Size.y)lo.y-=1;
 if((lo.y+1)*Size.w<=cell.y*Size.y)lo.y+=1;
 if((hi.x-1)*Size.z>=(cell.x+1)*Size.x)hi.x-=1;
 if(hi.x*Size.z<(cell.x+1)*Size.x)hi.x+=1;
 if((hi.y-1)*Size.w>=(cell.y+1)*Size.y)hi.y-=1;
 if(hi.y*Size.w<(cell.y+1)*Size.y)hi.y+=1;
 float on=1;
 [loop]for(int y=0;y<5;++y){float py=lo.y+y;if(py<hi.y){
  float4 row=tex2Dlod(Rows,float4(.5,(py+.5)/Size.y,0,0));
  if(py<b.y||py>=b.w||row.z<.5||row.w>.5||lo.x<row.x||hi.x>row.y)on=0;
 }}
 if(b.x>=b.z||b.y>=b.w)on=0;
 return float4(on,on,on,on);
}
