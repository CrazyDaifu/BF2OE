#pragma once
#include "hud_outer_sibling.hpp"
#include "weapon_gui_role.hpp"

namespace hudvehicle {
// The stock GUI model registration (789480) binds GuiIndex at +A0,
// VehicleArmor at +1B8, and VehiclePassengersShow at +24E.
inline constexpr uint32_t ArmorFromSelector=0x118u;
inline constexpr uint32_t PassengersFromSelector=0x1aeu;

template<class Read> uint32_t passengerRosterSelector(uint32_t node,uint32_t exe,Read& read)noexcept {
 if(!node||node>UINT32_MAX-0x1bu||!exe||exe>UINT32_MAX-0x54b1c7u)return 0;
 hudanchor::HudOuterSibling transform,show;
 uint32_t child=0,callback=0,predicate=0,type=0,getter=0,binding=0;
 if(!hudanchor::readHudOuterSibling(node,read,transform)||transform.draw!=exe+0x42d340u||
    !read(transform.vptr+0x68u,callback)||callback!=exe+0xd2ab0u||!read(node+8u,child)||
    !child||child>UINT32_MAX-0x17u||!hudanchor::readHudOuterSibling(child,read,show)||
    show.vptr!=exe+0x5386c8u||show.draw!=exe+0x435df0u||!show.next||show.next==child||
    hudanchor::readHudOuterShowAlpha(show,read)!=hudanchor::HudShowAlpha::Visible||
    !read(child+8u,predicate)||!predicate||predicate>UINT32_MAX-11u||
    !read(predicate,type)||type!=exe+0x54b168u||
    !read(type+0x5cu,getter)||getter!=exe+0x42dec0u||!read(predicate+8u,binding))return 0;
 const uint32_t selector=hudanchor::readWeaponGuiSelector(exe,read);
 if(!selector||selector>UINT32_MAX-PassengersFromSelector||binding!=selector+PassengersFromSelector)return 0;
 uint32_t current=0;
 if(!hudanchor::sameHudOuterSibling(exe,transform,read)||!read(node+8u,current)||current!=child||
    !hudanchor::sameHudOuterSibling(exe,show,read)||!read(child+8u,current)||current!=predicate||
    !read(predicate+8u,current)||current!=binding)return 0;
 return selector;
}
}
