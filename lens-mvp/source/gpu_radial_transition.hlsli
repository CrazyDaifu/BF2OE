// Approximate the inward transition about a point on the current aperture.
// Use the current footprint on every frame so crossing screen center has no threshold. No shape fit or CPU field. All texture reads use explicit LOD (PS3).
float4 RadialControl : register(c6); // x: transition fraction, yz: small and large edge reserves
float4 RadialBounds : register(c7);  // conservative final pixel-index bbox
#ifndef RADIAL_CONTEXT_PARAMETER
#define RADIAL_CONTEXT_PARAMETER
#endif
#ifndef RADIAL_BOUNDS_VALUE
#define RADIAL_BOUNDS_VALUE RadialBounds
#endif
#ifndef RADIAL_REACH
#define RADIAL_REACH ((RADIAL_BOUNDS_VALUE.zw-RADIAL_BOUNDS_VALUE.xy)*.5)
#endif
float2 radialSource(float2 uv,float2 p,float2 dimensions,float opacity,out float shade RADIAL_CONTEXT_PARAMETER) {
    float2 center=(RADIAL_BOUNDS_VALUE.xy+RADIAL_BOUNDS_VALUE.zw)*.5-.5;
    // A concave silhouette can have an empty midpoint. Use its ordinary
    // contraction below when no central ray can be certified.
    float weight=1;
    float gain=(1-Zoom.z)*opacity;
    float2 delta=p-center;
    float radius=max(abs(delta.x),abs(delta.y));
    // Nearest output pixel for arbitrary pixel-index coordinates.
    float centerInside=maskAtPixel(floor(center+.5));
    [branch] if(centerInside>.5 && radius>=.0001) {
        float2 direction=delta/radius;
        // Bounds use exclusive right/bottom edges, center uses pixel indices.
        float2 distanceToWall=RADIAL_REACH+(direction>=0?.5:-.5);
        float2 reach=distanceToWall/max(abs(direction),.000001);
        float lo=0,hi=min(reach.x,reach.y);
        // Fixed center->bbox bracket: same direction estimates the same R.
        [loop] for(int stepIndex=0;stepIndex<8;++stepIndex) {
            float middle=(lo+hi)*.5;
            float inside=maskAtPixel(floor(center+direction*middle+.5));
            lo=inside>.5?middle:lo;
            hi=inside>.5?hi:middle;
        }
        // One actual pixel inward along this ray, without four edge probes.
        // Radial distance is approximate; no exact digital-edge claim.
        float pixelStep=rsqrt(dot(direction,direction));
        float edgeRadius=lo-min(lo*.25,pixelStep);
        // A raw glass projection can extend behind the opaque rim. End
        // UV displacement before that rim, without changing any mask.
        // Use the measured ray length so small windows retain their field.
        // lo is in dominant-axis steps. Convert to pixel radius for
        // consistent diagonal handling and normalize for resolution.
        float large=saturate((lo/pixelStep)/min(dimensions.x,dimensions.y)*8-1.2);
        float margin=lerp(RadialControl.y,RadialControl.z,large)*saturate((lo-16)*.015625);
        // The guard fixes the outer endpoint only. Adapt the inward
        // width to the actual inverse zoom, not the guard thickness.
        float width=min(1-margin,RadialControl.x*(.8+.45*gain));
        float t=saturate((edgeRadius-radius-margin*lo)/max(.0001,width*lo));
        weight=t*t*(3-2*t);
    }
    // Broad, shallow darkening inside the transition. The full-power
    // center, protected rim, unity gain and post processing remain exact.
    shade=(Zoom.w>.5?0:.48*gain)*weight*(1-weight);
    float2 pivot=(center+.5)/dimensions;
    float2 source=pivot+(uv-pivot)*(1-gain*weight);
    // Reject an unsafe bilinear scene footprint, without mixing scene colors.
    float2 base=floor(source*dimensions-.5);
#ifdef RADIAL_PACKED_RUNS
    // One membership test per tap, shared to fit the ps_3_0 budget.
    float4 taps=0;
    [loop] for(int k=0;k<4;++k){
        float row=floor(k*.5);
        float2 q=base+float2(k-2*row,row);
        taps=float4(taps.yzw,maskAtPixel(q));
    }
#else
    float4 taps=float4(maskAtPixel(base),maskAtPixel(base+float2(1,0)),
                       maskAtPixel(base+float2(0,1)),maskAtPixel(base+float2(1,1)));
#endif
    if(all(taps>.5))return source;
    // Reuse the four coverage taps when only the nearest scene texel is safe.
    float2 nearest=floor(source*dimensions);
    float2 side=nearest-base;
    float covered=lerp(lerp(taps.x,taps.y,side.x),lerp(taps.z,taps.w,side.x),side.y);
    if(covered<=.5)shade=0;
    return covered>.5?(nearest+.5)/dimensions:uv;
}
