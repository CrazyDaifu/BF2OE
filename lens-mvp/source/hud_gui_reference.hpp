#pragma once
#include "mcx_optic_protocol.hpp"

// In B420 the HUD manager owns HudVehicleInformation at +130, and registers
// that object's +A0 address as the integer named "GuiIndex". Read it afresh;
// zoom transitions, SIDE overrides and later native updates all write here.
namespace bf2oe_hud_gui {
enum Sight : unsigned { NativeAim=1, GenericSide, DedicatedMain, McxBaseMain, AuthoredSide=8, GeometryOnly=9 };
inline unsigned mcx_sight(unsigned optic,bool side){
    if(optic!=bf2oe_mcx_optic::Base&&optic!=bf2oe_mcx_optic::Combined)return 0;
    return McxBaseMain+2u*(optic-bf2oe_mcx_optic::Base)+unsigned(side);
}
// The authored switch can keep the main model and all of its effects
// while selecting an independent screen reticle. Never alias the HUD key.
inline unsigned geometry_sight(unsigned sight){
    return sight==AuthoredSide||sight==GeometryOnly?NativeAim:sight;
}
inline bool side_sight(unsigned sight){
    return sight==GenericSide||sight==AuthoredSide||
        sight==mcx_sight(bf2oe_mcx_optic::Base,true)||sight==mcx_sight(bf2oe_mcx_optic::Combined,true);
}
inline bool clip_matches(unsigned sight,bool sidePane){
    if(side_sight(sight))return sidePane;
    return !sidePane&&(sight==NativeAim||sight==DedicatedMain||
        sight==mcx_sight(bf2oe_mcx_optic::Base,false)||sight==mcx_sight(bf2oe_mcx_optic::Combined,false));
}
inline bool primary_optic(unsigned sight,bf2oe_mcx_optic::State optic){
    if(optic==bf2oe_mcx_optic::Unknown)return sight==NativeAim||sight==DedicatedMain;
    return sight&&sight==mcx_sight(optic,false);
}
inline bool geometry_optic(unsigned sight,bf2oe_mcx_optic::State optic){
    return primary_optic(geometry_sight(sight),optic);
}
inline bool sight_matches_optic(unsigned sight,bf2oe_mcx_optic::State optic){
    if(sight<McxBaseMain)return sight!=0&&optic==bf2oe_mcx_optic::Unknown;
    const unsigned main=mcx_sight(optic,false);
    return main!=0&&(sight==main||sight==main+1);
}
inline unsigned* current_slot(unsigned char* game){
    if(!game)return nullptr;
    auto* manager=*reinterpret_cast<unsigned char**>(game+0x610890);
    if(!manager||*reinterpret_cast<unsigned char**>(manager)!=game+0x526130)return nullptr;
    auto* info=*reinterpret_cast<unsigned char**>(manager+0x130);
    if(!info||*reinterpret_cast<unsigned char**>(info)!=game+0x531c18)return nullptr;
    return reinterpret_cast<unsigned*>(info+0xa0);
}
inline unsigned optical_alt(unsigned hip,unsigned alt){
    if(!alt||alt>0x7fffffffu||alt==hip)return 0;
    // The native four-tick presentation is not an optical ADS reticle.
    return alt==4||alt==5||alt==9?0:alt;
}
// A validated primary weapon can have no distinct optical GUI. It may
// still supply an actual mesh. Never authorize HUD clipping from this value.
inline unsigned lens_branch(unsigned sight,unsigned hip,unsigned active){
    if(optical_alt(hip,active))return sight;
    return sight==NativeAim||sight==DedicatedMain?GeometryOnly:0u;
}
inline unsigned distinct_ads(unsigned visible,unsigned hip,unsigned alt){
    return visible==alt?optical_alt(hip,alt):0;
}
}
