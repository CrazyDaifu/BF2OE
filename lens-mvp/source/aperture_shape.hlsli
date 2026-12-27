// Shared by the fast directional scan and the connected fallback.
// With only a depth hole, retain conservative shape and size checks.
// Independent geometry can compensate for an elongated or notched opening.
bool pureHole(){return Mode.z<1.5&&Mode.w<.5;}
bool windowSize(float w,float h,float area){
    float s=min(w,h),l=max(w,h);
    if(s<12||l>Mode.y||area<64)return false;
    return !pureHole()||(s>=min(Size.x,Size.y)*.035&&l<=2.4*s&&area>=.62*w*h);
}
float windowScore(float w,float h,float area,float proximity){
    return .4*saturate(area/(w*h))+.2*min(w,h)/max(w,h)+.4*proximity;
}
