// Exact normalized ID1 only. Fractional alpha is OFF; malformed encoding vetoes.
sampler2D Source : register(s0);
sampler2D PreviousBounds : register(s2);
float4 Size : register(c0); // sourceW, sourceH, fullW, fullH
float4 Control : register(c1); // seedX, seedY, unused, 4 = use verified pane midpoint
float4 main(float2 pos:VPOS):COLOR0 {
    // Multi-pane follow must select the current run nearest the last
    // verified pane, even if a different pane now covers screen center.
    float focus=Control.x;
    [branch] if(Control.w==4){
        float4 b=tex2Dlod(PreviousBounds,float4(.5,.5,0,0));
        if(all(b.zw>b.xy))focus=floor((b.x+b.z)*.5);
    }
    float2 p=floor(pos);
    float best=Size.z,count=0,found=0,bad=0;
    [loop] for(int i=0;i<16;++i){
        float x=p.x*16+i;
        if(x<Size.x){
            float4 v=tex2Dlod(Source,float4((x+.5)/Size.x,(p.y+.5)/Size.y,0,0));
            bad=max(bad,(v.g!=0||v.b!=0||v.r>1.0/255.0+.00001)?1:0);
            if(abs(v.r-1.0/255.0)<.00001&&v.g==0&&v.b==0&&v.a==1){
                float distance=abs(x-focus),oldDistance=abs(best-focus);
                if(found<.5||distance<oldDistance||(distance==oldDistance&&x<best))best=x;
                found=1;
                count+=1;
            }
        }
    }
    return float4(best,count,found,bad);
}
