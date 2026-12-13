sampler2D Mask : register(s0);
float4 Size : register(c0); // full width/height
float4 Control : register(c1); // display width/height
float4 main(float2 pos:VPOS):COLOR0 {
 float2 cell=floor(pos),lo=floor(cell*Size.xy/Control.xy),hi=ceil((cell+1)*Size.xy/Control.xy);
 if(lo.x*Control.x>cell.x*Size.x)lo.x-=1;
 if((lo.x+1)*Control.x<=cell.x*Size.x)lo.x+=1;
 if(lo.y*Control.y>cell.y*Size.y)lo.y-=1;
 if((lo.y+1)*Control.y<=cell.y*Size.y)lo.y+=1;
 if((hi.x-1)*Control.x>=(cell.x+1)*Size.x)hi.x-=1;
 if(hi.x*Control.x<(cell.x+1)*Size.x)hi.x+=1;
 if((hi.y-1)*Control.y>=(cell.y+1)*Size.y)hi.y-=1;
 if(hi.y*Control.y<(cell.y+1)*Size.y)hi.y+=1;
 float on=1;
 [loop]for(int y=0;y<5;++y){[loop]for(int x=0;x<5;++x){float2 p=lo+float2(x,y);
  if(p.x<hi.x&&p.y<hi.y)on=min(on,tex2Dlod(Mask,float4((p+.5)/Size.xy,0,0)).a);
 }}return float4(on,on,on,on);
}
