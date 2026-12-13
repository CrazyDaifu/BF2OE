sampler2D Visible : register(s0);
sampler2D Raw : register(s1);
sampler2D Rows : register(s2);
sampler2D Bounds : register(s3);
sampler2D Display : register(s4);
float4 Size : register(c0); // full width/height, display width/height
float4 View : register(c1); // viewport x0 y0 x1 y1
float4 Control : register(c2); // seed x y, boundary policy, existing footprint used only as a search hint
float4 bytesAt(sampler2D tex,float2 p){return floor(tex2Dlod(tex,float4((p+.5)/Size.xy,0,0))*255+.5);}
float bad(float4 v){return (v.y!=0||v.z!=0||v.x>1)?1:0;}
float on(float4 v){return (v.x==1&&v.y==0&&v.z==0&&v.w==255)?1:0;}
float member(float2 p,float4 b){
 if(p.x<0||p.y<0||p.x>=Size.x||p.y>=Size.y||p.y<b.y||p.y>=b.w)return 0;
 float4 r=tex2Dlod(Rows,float4(.5,(p.y+.5)/Size.y,0,0));
 return (r.z>.5&&r.w<.5&&p.x>=r.x&&p.x<r.y)?1:0;
}
float4 main(float2 pos:VPOS):COLOR0{
 float4 result=0;float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));float2 base=floor(pos)*4;
 // Strict viewport containment makes all current seed-connected rows a subset
 // of the CPU viewport-selected component. Other domains stay NeedCPU.
 bool rawRejectDomain=b.x>View.x&&b.y>View.y&&b.z<View.z&&b.w<View.w;
 [loop]for(int y=0;y<4;++y){[loop]for(int x=0;x<4;++x){float2 p=base+float2(x,y);
 if(p.x<Size.x&&p.y<Size.y){
  float4 v=bytesAt(Visible,p),r=bytesAt(Raw,p);result.x=max(result.x,max(bad(v),bad(r)));
  if(Control.w<.5&&p.x==Control.x&&p.y==Control.y)result.w=1-on(v);
  if(p.x<Size.z&&p.y<Size.w)result.z=max(result.z,tex2Dlod(Display,float4((p+.5)/Size.zw,0,0)).a);
  float a=member(p,b),right=member(p+float2(1,0),b),down=member(p+float2(0,1),b),diag=member(p+float2(1,1),b);
  if(a==diag&&right==down&&a!=right)result.y=max(result.y,1);
  if(a>.5){
   // Absent raw interior cannot be repaired by adding more visible members.
   if(rawRejectDomain&&on(r)<.5)result.y=2;
   if(on(v)<.5||on(r)<.5||p.x<=View.x||p.y<=View.y||p.x>=View.z-1||p.y>=View.w-1)result.y=max(result.y,1);
   [loop]for(int k=0;k<4;++k){float2 q=p;
    if(k==0)q.x-=1;else if(k==1)q.x+=1;else if(k==2)q.y-=1;else q.y+=1;
    if(member(q,b)<.5){if(q.x<0||q.y<0||q.x>=Size.x||q.y>=Size.y)result.y=max(result.y,1);
     else {float rawOn=on(bytesAt(Raw,q)),visibleOn=on(bytesAt(Visible,q));
      bool requireRaw=Control.z<.5||visibleOn>.5;
      if(visibleOn>.5||(requireRaw&&rawOn<.5))result.y=max(result.y,1);
      // If q is added to the complete component, absent raw fails its interior;
      // otherwise only automatic policy requires an exterior raw rim.
      // A marker NEVER excuses visible interior missing from raw coverage.
      if(rawRejectDomain&&requireRaw&&rawOn<.5)result.y=2;
     }
    }
   }
  }
 }
 }}return result;
}
