// Presentation and acquisition admission are explicit peripheral doubles.
// The Defer, Maintain, identity predicates, scope and clear-pending below are production.
struct {u32 equipmentLifecycle=1;} RuntimeConfig;
struct {bool animationUsed=false,delayUsed=false,returning=false;void* actor=0;void* weapon=0;} quick_equip;
struct {bool launched=false;void* fire=0;} quick_attack;
static bool quick_equip_valid(){return false;}
static bool quick_attack_valid(){return false;}
using BusyMethod=bool(*)(void*,void*,bool);
struct GenericHolsterState{u32 stage;void *actor,*weapon,*context;};
static GenericHolsterState generic_holster={};
static unsigned genericClears=0,genericBegins=0,genericCancels=0;
static bool holsterReady=true;
static bool GenericHolsterAdmit(void*,void*,void*){return true;}
static bool GenericHolsterBegin(void* actor,void* weapon,void* context){++genericBegins;generic_holster={1,actor,weapon,context};return true;}
static void GenericHolsterCancel(){++genericCancels;generic_holster.stage=0;}
static void GenericHolsterClear(){++genericClears;generic_holster={};}
static bool GenericHolsterLive(){return generic_holster.stage!=0;}
static bool GenericHolsterLost(){return false;}
static bool GenericHolsterReady(){return holsterReady;}
static void* EquipmentContext(void* weapon){return weapon&&active[(U)weapon]?(u8*)weapon+0x800:0;}
// Presentation contract is tested by the production-header display fixture.
static void* GenericHolsterEquipmentContext(void* weapon){return EquipmentContext(weapon);}
static void* EquipmentFindInstance(EquipmentPhase&){return 0;}
static bool EquipmentFinished(void*,void*){return false;}
static bool other_selection(void*,u32){return false;}
static void EquipmentClearPending();
static bool EquipmentPrepare(void* actor){
 if(actor!=localActor||!identityLive)return false;
 if(!NativeIdentityLive(equipment_lifecycle.actorOwner,actor)){
  EquipmentClearPending();NativeIdentityClear(equipment_lifecycle.actorOwner);
  if(!NativeIdentityCapture(equipment_lifecycle.actorOwner,actor))return false;
  equipment_lifecycle.actor=actor;++equipment_lifecycle.epoch;
 }
 return RuntimeConfig.equipmentLifecycle!=0;
}
static bool EquipmentTargetMember(void* iface,void* target,u32 slot){
 U actor=(U)iface-0x15c,begin=field(actor,0x1fc),end=field(actor,0x200);
 return slot&&slot<128&&begin&&end>=begin&&end-begin<=1024&&slot<(end-begin)/4&&field(begin,slot*4)==(U)target;
}
