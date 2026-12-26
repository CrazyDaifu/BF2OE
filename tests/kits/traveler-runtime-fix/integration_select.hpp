// Model audited 5A9280 -> patched 5A9377 hook -> native slot switch.
// Crucially every attempted native selection calls REAL EquipmentSwitchDefer.
static bool maintainReentry=false,insideMaintainReentry=false,forceInactive=false;
static unsigned maintainReentries=0, nativeSwitches=0;
static U replaceIdentityAt=0;
static void nativeSelect(void* control,void* wanted,u32 selector){
 boundaryEntry();++selectionCalls;
 U actor=(U)control-0x154,item=(U)wanted,slot=slotOf[item];
 check(field(field(actor,0x1fc),slot*4)==item,"native select requires inventory member");
 if(maintainReentry&&!insideMaintainReentry){insideMaintainReentry=true;++maintainReentries;EquipmentMaintain(0);insideMaintainReentry=false;}
 if(EquipmentSwitchDefer((void*)(actor+0x15c),wanted,slot,selector)){boundaryExit("select");return;}
 bool failed=fault("select");if(failed&&!failAfter){boundaryExit("select");return;}
 ++nativeSwitches;U stored=field(actor,0x1e0);
 if(slot!=stored){
  U old=field(field(actor,0x1fc),stored*4);deactivate(actor,old);cell(actor,0x1e0)=slot;active[item]=1;
  if(!field(item,0x28)){bool was=nestedNative;nestedNative=true;nativeAttach(actor,item);nestedNative=was;}
 }
 cell(actor,0x1b8)=item;if(forceInactive)active[item]=0;
 if(replaceIdentityAt==selectionCalls){++cell(actor,0x10);identityLive=false;}
 boundaryExit("select");
}
