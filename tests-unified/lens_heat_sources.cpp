// x86 source fixture. Include the bridge once so the test can open scoped
// draws without loading or modifying a game process.
#include "R6BridgeX86.cpp"
#include <vector>
#define CHECK(test) do{if(!(test))return __LINE__;}while(false)
using namespace r6bridge;
using namespace bf2oe_world_thermal_layout;
static uintptr_t& field(uintptr_t object,unsigned offset){
    return *reinterpret_cast<uintptr_t*>(object+offset);
}
int main(){
    std::vector<BYTE> image(0x520000);
    const uintptr_t game=uintptr_t(image.data()),renderer=0x10000000;
    alignas(4) BYTE recordBytes[0x120]{},meshBytes[0x700]{},actorBytes[0x300]{},
        playerBytes[0x100]{},kitBytes[0x100]{},templateBytes[0x100]{},proxyBytes[8]{},controlledBytes[8]{};
    const auto record=uintptr_t(recordBytes),mesh=uintptr_t(meshBytes)+0x340,actor=uintptr_t(actorBytes);
    const auto player=uintptr_t(playerBytes),kit=uintptr_t(kitBytes),tpl=uintptr_t(templateBytes);
    const auto proxy=uintptr_t(proxyBytes),controlled=uintptr_t(controlledBytes);
    field(game+PlayerVtable,0xe4)=game+PlayerTeamGetter;
    field(record,0)=123;field(record,0x118)=mesh+0x360;
    field(mesh,0)=renderer+SkinnedVtable;field(mesh,0x330)=actor;field(mesh,0x340)=0xbf800000;
    field(actor,0)=game+SoldierInstanceVtable;field(actor,0x14)=tpl;field(tpl,0)=game+SoldierTemplateVtable;
    field(actor,0x168)=proxy;field(proxy,4)=player;field(player,0)=game+PlayerVtable;
    playerBytes[0xd5]=1;field(player,0xd8)=2;field(player,0x80)=controlled;field(controlled,4)=actor;
    BeginFrame(1);
    const DipTuple tuple{1,4,0,0,4,0,2};
    MaterialSnapshot material{};Scope scope{};Token token{};
    ObserveLifecycle();
    scopes_.Begin(scope,GetCurrentThreadId(),1,tuple,material,123,record);
    const char* reason=nullptr;
    auto classify=[&](unsigned team,bool vehicles=false){
        return ClassifyWorldDraw(token,team,vehicles,reason);
    };
    CHECK(Current(token));
    thermalRenderer_=renderer;thermalGame_=game;
    CHECK(classify(1)==HeatSource::None);
    CHECK(Consume(token,tuple,DrawRole::Original,material));
    CHECK(classify(1)==HeatSource::Soldier&&classify(2)==HeatSource::None);
    CHECK(classify(0)==HeatSource::Soldier&&classify(3)==HeatSource::None);
    field(controlled,4)=0;CHECK(classify(1)==HeatSource::None);field(controlled,4)=actor;
    alignas(4) BYTE armor[32]{};
    field(actor,0x3c)=uintptr_t(armor);field(actor,0x10)=19;
    field(uintptr_t(armor),0)=game+0x50b570;field(uintptr_t(armor),12)=actor;
    auto& hp=*reinterpret_cast<float*>(armor+16);
    bf2oe_world_heat::SoldierCooling cooling;
    bf2oe_world_heat::SoldierSample sample;
    auto intensity=[&](unsigned team,unsigned now){
        return ClassifyWorldDraw(token,team,false,reason,&sample)==HeatSource::None?255u:cooling.cold(sample,now,team);
    };
    hp=100;CHECK(intensity(1,10)==0&&sample.serial==19);
    hp=0;playerBytes[0xd5]=0;CHECK(intensity(1,20)==0);
    field(proxy,4)=0;CHECK(intensity(1,620)==128&&intensity(2,620)==255);
    field(proxy,4)=player;field(player,0xd8)=1;CHECK(intensity(1,630)==255);
    field(player,0xd8)=2;CHECK(intensity(1,1220)==255);
    hp=100;CHECK(intensity(1,1230)==255&&!sample.actor);
    playerBytes[0xd5]=1;CHECK(intensity(1,1240)==0);
    field(mesh,0x340)=0;CHECK(classify(0)==HeatSource::None);field(mesh,0x340)=0xbf800000;
    field(mesh,0x330)=kit;field(kit,0)=game+KitInstanceVtable;
    field(kit,0x14)=tpl;field(tpl,0)=game+KitTemplateVtable;
    field(game+KitTemplateVtable,0x10)=game+KitTemplateTypeGetter;
    field(kit,0x38)=mesh;field(kit,0x28)=actor;field(actor,0x1f0)=kit;
    CHECK(classify(1)==HeatSource::None);
    thermalWornKit_=true;
    CHECK(classify(1)==HeatSource::WornGear&&classify(2)==HeatSource::None);
    hp=0;CHECK(intensity(1,1250)==0&&intensity(1,1850)==128&&sample.actor==actor);
    field(actor,0x1f0)=0;CHECK(classify(1)==HeatSource::None&&reason);
    field(record,0x118)=mesh+0x34;field(mesh,0)=renderer+BundledVtable;
    field(mesh,0x268)=0xbf800000;field(mesh,0x2ac)=actor;field(actor,0x38)=mesh;
    field(actor,0)=game+PcoInstanceVtable;field(tpl,0)=game+PcoTemplateVtable;
    templateBytes[0xdc]=2;
    field(controlled,0)=1;field(actor,0x20c)=controlled;field(actor,0x210)=controlled+8;
    field(actor,PcoControlOffset)=game+PcoControlVtable;field(actor,PcoOccupantOffset)=proxy;
    thermalVehicle_=true;
    CHECK(classify(0,true)==HeatSource::Vehicle);
    CHECK(classify(1,true)==HeatSource::None);
    thermalVehicleOccupant_=true;
    CHECK(classify(1,true)==HeatSource::Vehicle&&classify(2,true)==HeatSource::None);
    CHECK(classify(1,false)==HeatSource::None);
    field(record,0)=124;CHECK(classify(0,true)==HeatSource::None);field(record,0)=123;
    scopes_.End(scope,false);
    CHECK(classify(0,true)==HeatSource::None);
    ConfigureWorldThermal(0,0);
    CHECK(!WorldThermalSupported());
    return 0;
}

