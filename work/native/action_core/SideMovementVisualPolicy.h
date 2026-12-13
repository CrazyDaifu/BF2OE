#pragma once
namespace SideMovementVisualPolicy {
// B420's MovementTrigger has a dedicated directional sampler for four entries.
static bool SingleToDirectional(unsigned sourceCount,unsigned targetCount){return sourceCount==1&&targetCount==4;}
// Zero means the resource pair cannot prove a speed-normalized movement path.
// Never invent a reference speed for fixed-rate, absent, or invalid descriptors.
static float Scale(float sourceSpeed,float targetSpeed,float sourceDuration,float targetDuration){
 if(!(sourceSpeed>0&&sourceSpeed<100&&targetSpeed>0&&targetSpeed<100&&
      sourceDuration>.001f&&sourceDuration<=60&&targetDuration>.001f&&targetDuration<=60))return 0;
 float result=(sourceSpeed/targetSpeed)*(sourceDuration/targetDuration);
 return result>0&&result<=100?result:0;
}
static bool Compatible(float a,float b){float d=a-b;if(d<0)d=-d;return d<=.0001f*(a>b?a:b);}
}
