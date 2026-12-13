sampler2D Source : register(s0); // current visible image
sampler2D Aux : register(s1); // final nearest 1 x H
float4 Size : register(c0);
float4 Control : register(c1); // seedX, seedY, finalHorizontalLevel, unused
float4 main(float2 pos:VPOS):COLOR0 {
    float2 p=floor(pos);float4 anchor=tex2Dlod(Aux,float4(.5,(p.y+.5)/Size.w,0,0));
    float left=-1,right=Size.z;
    [loop] for(int i=0;i<16;++i){float x=p.x*16+i;if(x<Size.x){
        float4 v=tex2Dlod(Source,float4((x+.5)/Size.x,(p.y+.5)/Size.y,0,0));
        bool on=abs(v.r-1.0/255.0)<.00001&&v.g==0&&v.b==0&&v.a==1;
        if(!on){if(x<anchor.x)left=max(left,x);if(x>anchor.x)right=min(right,x);}
    }}
    return float4(left+Control.z,right,anchor.z,anchor.w);
}
