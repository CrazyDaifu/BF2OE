#pragma once
#include "profile.hpp"
namespace SmokeOcclusion {
struct Grid {const char* name; Vec size; Id bytes[3],hash[3];};
static const Grid grids[]={
    {"bf2oe_fog_v1_0",{4.0f,4.0f,4.0f},{51,166,917},{0xfd56e322u,0x5278d949u,0x4906d275u}},
    {"bf2oe_fog_v1_1",{6.0f,5.0f,6.0f},{51,166,1349},{0x4a891121u,0xbd059733u,0x94fa7ab4u}},
    {"bf2oe_fog_v1_2",{8.0f,5.0f,8.0f},{51,166,1637},{0xdbb11cd0u,0xb17882b1u,0x06fc1004u}},
    {"bf2oe_fog_v1_3",{10.0f,8.0f,10.0f},{51,166,2277},{0xf8cf7787u,0x659cb5efu,0x7445c050u}},
    {"bf2oe_fog_v1_4",{13.0f,13.5f,13.0f},{51,166,4253},{0x29058396u,0xfd758531u,0xe7e80f3du}},
    {"bf2oe_fog_v1_5",{16.0f,14.0f,16.0f},{51,166,5109},{0x66379865u,0x928dfda3u,0xd6afad28u}},
    {"bf2oe_fog_v1_6",{20.0f,20.0f,20.0f},{51,166,8521},{0x57108954u,0x8ccfd709u,0x48c1d056u}},
    {"bf2oe_fog_v1_7",{24.0f,16.0f,24.0f},{51,166,9261},{0x642ecadbu,0x551795d7u,0xb9084614u}},
    {"bf2oe_fog_v1_8",{30.0f,20.0f,30.0f},{51,166,13573},{0x64b43d3au,0x79991039u,0xf6e138c7u}},
    {"bf2oe_fog_v1_9",{40.0f,24.0f,40.0f},{51,166,16581},{0xd196ebb9u,0x34644903u,0xdac6c974u}},
    {"bf2oe_fog_v1_10",{3.0f,3.0f,3.0f},{52,168,917},{0xb9e0a795u,0xad64659fu,0x4117cf98u}},
};
constexpr Id gridCount=sizeof(grids)/sizeof(Grid);
// Smoke.zip SHA-256 4f62453fd2679602825e407a218819009393384fa3bf030d9fc67268dbf69dc5
constexpr Id packBytes=71145u, packHash=2675430612u, markerHash=2013933839u;
}
