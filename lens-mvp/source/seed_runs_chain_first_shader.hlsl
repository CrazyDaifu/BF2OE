sampler2D Source : register(s0); // final row intervals 1 x H
sampler2D Nearest : register(s1); // current row pixel count, follow only
sampler2D PreviousBounds : register(s2); // same committed draw only
float4 Size : register(c0);
float4 Control : register(c1);
float4 main(float2 pos:VPOS):COLOR0 {
    float y0=floor(pos.y)*16;
    float4 seed=tex2Dlod(Source,float4(.5,(Control.y+.5)/Size.w,0,0));
    float seedValid=(seed.z>.5&&Control.x>=seed.x&&Control.x<seed.y)?1:0;
    // A previously committed identity can move or narrow enough that neither
    // its old midpoint nor the screen-center pixel lies on today's visible pane.
    // Use the last nonempty box for association only. The mask always comes
    // from the current native-visible row runs.
    float4 search=float4(0,0,0,0);
    bool haveHistory=false;
    float chainY=Control.y;
    bool priorHit=false;
    [branch] if(Control.w>1.5){
        float4 prev=tex2Dlod(PreviousBounds,float4(.5,.5,0,0));
        haveHistory=all(prev.xy>=0)&&all(prev.zw<=Size.zw)&&all(prev.zw>prev.xy);
        if(haveHistory){
            float2 margin=min((prev.zw-prev.xy)*.25,min(Size.z,Size.w)*.05);
            search=float4(prev.xy-margin,prev.zw+margin);
            // A single draw may contain a second, disconnected glass pane.
            // After the aim exits the selected pane, anchor its current row
            // chain at the last midpoint, never at an unrelated visible island.
            if(seedValid==0||Control.w==4){
                float2 mid=floor((prev.xy+prev.zw)*.5);
                float4 hit=tex2Dlod(Source,float4(.5,(mid.y+.5)/Size.w,0,0));
                priorHit=hit.z>.5&&mid.x>=hit.x&&mid.x<hit.y;
                if(priorHit)chainY=mid.y;
            }
        }
    }
    bool aimNear=!haveHistory||(all(Control.xy>=search.xy)&&all(Control.xy<search.zw));
    [branch] if(Control.w>.5&&!priorHit&&(seedValid==0||!aimNear)){
        // A centered current seed outside the prior search region can request
        // shape/short-travel validation in the final single-pixel bounds pass.
        // A hit in the normal search region (-1) wins the existing MIN reduction.
        float top=0,bottom=Size.w,invalid=0,matched=haveHistory&&seedValid>.5?-.75:0;
        [loop] for(int j=0;j<16;++j){
            float y=y0+j;if(y>=Size.y)break;
            float2 uv=float2(.5,(y+.5)/Size.w);
            float4 row=tex2Dlod(Source,float4(uv,0,0));
            invalid=max(invalid,row.w);
            if(row.z>.5){
                float count=tex2Dlod(Nearest,float4(uv,0,0)).y;
                if(row.y-row.x!=count||row.x<1||row.y>=Size.z||y<1||y+1>=Size.w)invalid=1;
                float4 prior=tex2Dlod(Source,float4(.5,(max(0,y-1)+.5)/Size.w,0,0));
                float4 next=tex2Dlod(Source,float4(.5,(min(Size.w-1,y+1)+.5)/Size.w,0,0));
                if(prior.z<.5||max(row.x,prior.x)>=min(row.y,prior.y))top=max(top,y);
                if(next.z<.5||max(row.x,next.x)>=min(row.y,next.y))bottom=min(bottom,y+1);
                bool associated;
                if(haveHistory)
                    associated=y>=search.y&&y<search.w&&row.y>search.x&&row.x<search.z;
                else{
                    float dx=max(0,max(row.x-Control.x,Control.x-(row.y-1)));
                    associated=dx+abs(y-Control.y)<=4;
                }
                if(associated)matched=-1;
            }
        }
        // A single connected chain has max(start) < min(end). Two disconnected
        // vertical islands necessarily cross these bounds and produce no pixels.
        // MIN reduction carries a negative match from any intersecting row.
        return float4(top,bottom,matched,invalid);
    }
    float top=0,bottom=Size.w,bad=0;
    [loop] for(int i=0;i<16;++i){float y=y0+i;if(y<Size.y){
        float4 row=tex2Dlod(Source,float4(.5,(y+.5)/Size.y,0,0));
        float4 prior=tex2Dlod(Source,float4(.5,(max(0,y-1)+.5)/Size.y,0,0));
        bool linked=y>0&&row.z>.5&&prior.z>.5&&max(row.x,prior.x)<min(row.y,prior.y);
        bad=max(bad,row.w);
        if(!linked){if(y<=chainY)top=max(top,y);else bottom=min(bottom,y);}
    }}
    // Reuse the existing final bounds size and displacement checks.
    return float4(top,bottom,(priorHit||(Control.w==4&&haveHistory))?-.75:seedValid,bad);
}
