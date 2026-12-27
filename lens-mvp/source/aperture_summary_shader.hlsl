// F6 only. First reduce one row (or a vertical run), then emit two
// float4 pixels. No frame image crosses the device boundary.
sampler2D Source : register(s0);
sampler2D Bounds : register(s1);
sampler2D Winner : register(s2);
float4 Size : register(c0); // viewport WH, limit, pass
float4 Layout : register(c1); // rows, has winner
float4 at(float2 uv){return tex2Dlod(Source,float4(uv,0,0));}
float4 main(float2 pos:VPOS):COLOR0{
    float4 b=tex2Dlod(Bounds,float4(.5,.5,0,0));
    float2 span=b.zw-b.xy;
    bool valid=all(span>0)&&all(b.xy>=0)&&all(b.zw<=Size.xy);
    float n=0;
    [branch]if(Size.w>.5){
        if(pos.x<1)return valid?b:0;
        float4 active=tex2Dlod(Winner,float4(.5,.5,0,0));
        if(!valid)return Layout.y>.5&&active.y<-.5?float4(0,2,0,0):0;
        if(any(span>Size.z))return float4(0,2,0,0);
        [loop]for(int g=0;g<64;g++){
            [loop]for(int i=0;i<128;i++){
                float y=g*128+i;
                if(y>=Size.y)break;
                n+=at(float2(.5,(y+.5)/Size.y)).x;
            }
            if((g+1)*128>=Size.y)break;
        }
        float selected=Layout.y>.5?(active.x<-.5?5:dot(active,float4(1,2,3,4))):0;
        return float4(n,n>0?1:0,selected,0);
    }
    if(!valid||any(span>Size.z))return 0;
    float y=floor(pos.y);
    [branch]if(Layout.x>.5){
        float kind=at(float2(.5,.5/Size.y)).z;
        bool col=kind==2;
        if(col?y>=span.x:(y<b.y||y>=b.w))return 0;
        float4 r=at(float2(.5,(y+.5)/Size.y));
        float2 lim=col?b.yw:b.xz;
        n=max(0,min(r.y,lim.y)-max(r.x,lim.x));
        if(kind==3)n+=max(0,min(r.w,lim.y)-max(r.z,lim.x));
    }else if(y>=b.y&&y<b.w){
        [loop]for(int block=0;block<64;block++){
            [loop]for(int j=0;j<128;j++){
                float x=b.x+block*128+j;
                if(x>=b.z)break;
                n+=step(.999,at((float2(x,y)+.5)/Size.xy).a);
            }
            if(b.x+(block+1)*128>=b.z)break;
        }
    }
    return float4(n,0,0,0);
}
