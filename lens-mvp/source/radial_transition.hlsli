// c6 is explicitly saved, set and restored by both compositors.
// xy: inverse radii in original pixels; z: fraction 0..1; w: whole-shape valid.
float4 Radial : register(c6);
float2 radialSourceUV(float2 uv,float2 dimensions,float opacity) {
    float rho=length((uv-Zoom.xy)*dimensions*Radial.xy);
    float t=saturate((1-rho)/Radial.z);
    float weight=t*t*(3-2*t)*opacity;
    return Zoom.xy+(uv-Zoom.xy)*lerp(1,Zoom.z,weight);
}
