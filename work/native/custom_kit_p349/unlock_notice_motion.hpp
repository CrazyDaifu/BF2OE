#ifndef BF2OE_UNLOCK_NOTICE_MOTION_HPP
#define BF2OE_UNLOCK_NOTICE_MOTION_HPP
// Pure elapsed-time sampling. No allocation, floating-point dependency, input,
// threads or timer ownership. Keep the managed preview's NoticePose identical.
namespace UnlockNoticeMotion {
static const unsigned EndMs=420;
struct Pose {int scale,x,y;};
static unsigned Ease(unsigned value){return (value*value*(3000u-2u*value)+500000u)/1000000u;}
static int Lerp(int a,int b,unsigned unit){int value=(b-a)*(int)unit;return a+(value>=0?(value+500)/1000:-((-value+500)/1000));}
static Pose Sample(unsigned elapsed){
 Pose pose={1000,0,0};
 if(elapsed<200)pose.scale=Lerp(480,1120,Ease(elapsed*1000u/200u));
 else if(elapsed<320)pose.scale=Lerp(1120,1000,Ease((elapsed-200u)*1000u/120u));
 static const unsigned times[]={180,210,250,290,330,370,420};
 static const int xs[]={0,3,-3,2,-1,1,0},ys[]={0,-1,1,0,0,0,0};
 for(unsigned i=0;i<sizeof(times)/sizeof(times[0])-1;i++)if(elapsed>=times[i]&&elapsed<times[i+1]){
  unsigned unit=Ease((elapsed-times[i])*1000u/(times[i+1]-times[i]));
  pose.x=Lerp(xs[i],xs[i+1],unit);pose.y=Lerp(ys[i],ys[i+1],unit);break;
 }
 return pose;
}
struct Rectangle {int x,y,width,height;};
// Reduce the whole trajectory once by its authored screen margin. This avoids
// clipping at custom edge positions without changing the apparent center by
// clamping a different rectangle each frame. The normal default uses 1000.
static int Strength(int x,int y,int width,int height){
 int marginX=x<800-x-width?x:800-x-width,marginY=y<600-y-height?y:600-y-height;
 int padX=(width*120+1999)/2000+3,padY=(height*120+1999)/2000+1;
 int amount=1000;if(marginX*1000/padX<amount)amount=marginX*1000/padX;if(marginY*1000/padY<amount)amount=marginY*1000/padY;return amount<0?0:amount;
}
static Rectangle Place(int x,int y,int width,int height,unsigned elapsed,int strength=1000){
 Pose pose=Sample(elapsed);int screenStrength=Strength(x,y,width,height);if(screenStrength<strength)strength=screenStrength;pose.scale=1000+(pose.scale-1000)*strength/1000;pose.x=pose.x*strength/1000;pose.y=pose.y*strength/1000;int w=(width*pose.scale+500)/1000,h=(height*pose.scale+500)/1000;if(w<1)w=1;if(h<1)h=1;
 Rectangle result={x+(width-w)/2+pose.x,y+(height-h)/2+pose.y,w,h};return result;
}
}
#endif
