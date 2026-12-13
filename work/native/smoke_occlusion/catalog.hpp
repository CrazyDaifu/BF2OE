#pragma once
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
};
constexpr Id gridCount=sizeof(grids)/sizeof(Grid);
}
