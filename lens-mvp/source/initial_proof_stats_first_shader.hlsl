sampler2D Rows : register(s0);
sampler2D Bounds : register(s1);
float4 Size : register(c0); // full width/height
float4 getRow(float y,float4 b){if(y<b.y||y>=b.w)return 0;return tex2Dlod(Rows,float4(.5,(y+.5)/Size.y,0,0));}
float overlap(float4 a,float4 b){return max(0,min(a.y,b.y)-max(a.x,b.x));}
float4 main(float2 pos:VPOS):COLOR0{
 float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));float4 r=0;float start=floor(pos.y)*16;
 [loop]for(int i=0;i<16;++i){float y=start+i;if(y<Size.y){float4 row=getRow(y,b);float n=max(0,row.y-row.x);
  if(row.z>.5&&row.w<.5&&n>0){if(pos.x<1){float t=row.x+row.y-1;float half=floor(n*.5);float sx=half*2==n?half*t:n*(t*.5);float sy=n*y;
   float hx=floor(sx/4096),hy=floor(sy/4096);r+=float4(sx-hx*4096,hx,sy-hy*4096,hy);
  }else{float perimeter=2+2*n-overlap(row,getRow(y-1,b))-overlap(row,getRow(y+1,b));r+=float4(n,perimeter,0,0);}}
 }}
 if(pos.x<1){float cx=floor(r.x/4096),cy=floor(r.z/4096);r+=float4(-cx*4096,cx,-cy*4096,cy);}return r;
}
