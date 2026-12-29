#pragma once
#include <cstddef>

// Authored UI names refer to logical textures, before atlas packing. Both the
// picture and the asset must identify a handheld reticle: the CrossHair folder
// also contains hit, lock and kill indicators.
namespace bf2oe_hud_reticle {
inline char folded(char c){
    if(c=='\\')return '/';
    return c>='A'&&c<='Z'?char(c-'A'+'a'):c;
}
inline bool prefix(const char* text,const char* pattern){
    while(*pattern)if(folded(*text++)!=*pattern++)return false;
    return true;
}
inline bool equal(const char* text,const char* pattern){
    while(*pattern)if(folded(*text++)!=*pattern++)return false;
    return *text==0;
}
inline bool contains(const char* text,const char* pattern){
    for(;*text;++text)if(prefix(text,pattern))return true;
    return false;
}
// Match the role of the leaf itself. Parent prefixes such as
// "LaserCrosshair" also occur on battery, range and spread widgets.
inline bool reticle_leaf(const char* node){
    const char* end=node;
    while(*end)++end;
    const auto ends=[&](const char* word,std::size_t n){
        return std::size_t(end-node)>=n&&equal(end-n,word);
    };
    return ends("crosshair",9)||ends("reticle",7)||ends("reddot",6)||ends("chevron",7);
}
inline bool logical_reticle(const char* picture,const char* texture){
    if(!picture||!texture)return false;
    if(prefix(texture,"menu/hud/texture/"))texture+=17;
    // The full-screen reference cross is independently controlled by
    // ReferenceCrossShow. It shares the optics folder with handheld sights.
    if(equal(picture,"referencecrosspicturenode"))return false;
    // This shipped handheld reticle intentionally borrows a texture
    // outside the weapon HUD folders. Match the whole pair.
    if(equal(picture,"iglacrosshairpicturenode")&&
       equal(texture,"ingame/vehicles/icons/hud/land/tunguska/crosshair.tga"))return true;
    // Authored hip spread leaves can still be fading inside an optic parent.
    if(contains(texture,"vsp_crosshair_single.")||prefix(picture,"genericcrosshair")||
       prefix(picture,"jackhammercrosshair")||prefix(picture,"shutcrosshairmiddle"))return false;
    const bool optics=prefix(texture,"ingame/crosshair/");
    if(!optics&&!prefix(texture,"ingame/weapons/icons/hud/"))return false;
    const char* file=texture;
    for(const char* at=texture;*at;++at)if(folded(*at)=='/')file=at+1;
    if(contains(file,"hitind")||contains(file,"kill")||contains(file,"lock")||
       contains(picture,"hitind")||contains(picture,"kill")||contains(picture,"heatlock"))return false;
    // The live ADS GuiIndex is checked by picture_submit. Inside the
    // crosshair folder an explicit reticle node can name a generic asset.
    // Keep broad terms like "scope" dependent on the texture semantics.
    if(optics&&*file&&reticle_leaf(picture)&&!prefix(file,"null.")&&
       !contains(picture,"indicator")&&!contains(picture,"lock")&&!contains(picture,"spread")&&
       !contains(file,"indicator")&&!contains(file,"spread"))return true;
    const bool named=contains(picture,"cross")||contains(picture,"scope")||contains(picture,"sight")||
        contains(picture,"aimpoint")||contains(picture,"reticle")||contains(picture,"rds")||
        contains(picture,"chevron")||contains(picture,"reddot");
    return named&&(contains(file,"cross")||contains(file,"_ret")||contains(file,"reticle")||
        contains(file,"sight")||contains(file,"scope")||contains(file,"_rds")||
        contains(file,"chevron")||contains(file,"aimpoint")||contains(file,"reddot"));
}
}
