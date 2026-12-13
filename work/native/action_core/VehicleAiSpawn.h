#pragma once
// EXE-only vehicle SpawnPoint completion.
//
// v3.8.6 uses the native PlayerControlObject runtime +0x1C initialization path.
// BF2.exe 0x5FA583 normally calls 0x6271D0. That base initializer immediately
// loads runtime+0x14 (the PCO template) and invokes ObjectTemplate +0xF0(runtime),
// which creates every child runtime. PCO +0x1C then collects SpawnPoint children
// and registers them with SpawnManager.
//
// The conditional patch replaces only the call at 0x5FA583 with
// VehicleAiSpawnPcoInit. The wrapper qualifies the current root vehicle, creates
// a missing SpawnPoint template/child, then calls the original 0x6271D0.
// Therefore the SpawnPoint is present before this exact PCO instance constructs
// children.
//
// "AI" in this feature always means the vehicle AI-template qualification gate.
// It prevents BOTs from entering vehicles without valid vehicle-AI data. It does
// not make the generated SpawnPoint BOT-only. Human players and BOTs may both use
// an automatic SpawnPoint.
//
// Automatic SpawnPoint semantics:
//   * isNotSaveable = 1
//   * createdInEditor = 1
//   * setEnterOnSpawn = 1        (interface +0x40)
//   * setAIEnterOnSpawn = 0      (interface +0x48)
//   * setOnlyForAI = 0           (interface +0x68)
//   * setOnlyForHuman = 0        (interface +0x70)
//
// Initial deployment visibility before the vehicle exists is explicitly outside
// the v3.8.6 acceptance target.
//
struct VehicleAiSpawnStatsNative {
    u32 attempts;
    u32 templates;
    u32 pco;
    u32 roots;
    u32 skippedChild;
    u32 skippedNoAi;
    u32 skippedNoAiMobile;
    u32 skippedNoEntry;
    u32 skippedNotMobile;
    u32 skippedExisting;
    u32 candidates;
    u32 created;
    u32 failed;
    u32 unresolved;
    u32 overflow;
    u32 completed;
};
extern "C" volatile VehicleAiSpawnStatsNative VehicleAiSpawnStats={0};

static void* vehicle_ai_query_type(void* object,u32 globalTypeVa) {
    if(!object)return 0;
    u32 type=*engine<u32*>(globalTypeVa);
    if(!type)return 0;
    typedef void* (__thiscall* QueryType)(void*,u32);
    return method<QueryType>(object,0x4c)(object,type);
}

static bool vehicle_ai_exact_type(void* object,u32 globalTypeVa) {
    if(!object)return false;
    u32 expected=*engine<u32*>(globalTypeVa);
    return expected && method<IntMethod>(object,0x10)(object)==expected;
}

static void* vehicle_ai_object_template_base(void* object) {
    return vehicle_ai_query_type(object,0x91c1d8);
}

static bool vehicle_ai_child_range(void* root,void*** begin,void*** end) {
    void* base=vehicle_ai_object_template_base(root);
    if(!base)return false;
    void** b=field<void**>(base,0x21c);
    void** e=field<void**>(base,0x220);
    if(!b && !e){*begin=*end=0;return true;}
    if(!b || !e || e<b)return false;
    u32 count=(u32)(e-b);
    if(count>4096)return false;
    *begin=b;*end=e;return true;
}

static void* vehicle_ai_find_object(void* manager,void* bfString) {
    if(!manager || !bfString)return 0;
    typedef void* (__thiscall* FindTemplate)(void*,void*);
    return method<FindTemplate>(manager,0x34)(manager,bfString);
}

static void* vehicle_ai_resolve_link(void* manager,void* link) {
    return link?vehicle_ai_find_object(manager,(u8*)link+4):0;
}

static bool vehicle_ai_has_child_type(void* root,u32 globalTypeVa,void* manager) {
    void** b=0,**e=0;
    if(!vehicle_ai_child_range(root,&b,&e))return false;
    for(void** p=b;p && p<e;p++) {
        void* child=vehicle_ai_resolve_link(manager,*p);
        if(child && vehicle_ai_exact_type(child,globalTypeVa))return true;
    }
    return false;
}

static bool vehicle_ai_mobile_physics(void* root) {
    void* base=vehicle_ai_query_type(root,0x91c204);
    if(!base)return false;
    return (field<u8>(base,0xdc)&2)!=0;
}

static void* vehicle_ai_find_ai_template(void* aiManager,void* nameString) {
    if(!aiManager || !nameString || !field<u32>(nameString,0x14))return 0;
    void* sentinel=field<void*>(aiManager,8);
    if(!sentinel)return 0;
    void* node=sentinel;
    typedef void (__thiscall* TreeFind)(void*,void**,void*);
    engine<TreeFind>(0x7f6dc0)((u8*)aiManager+4,&node,nameString);
    if(!node || node==sentinel)return 0;
    void* holder=field<void*>(node,0x28);
    return holder?field<void*>(holder,0x1c):0;
}

static void vehicle_ai_name(char* out,void* root) {
    static const char prefix[]="BF2AutoAISpawn_";
    static const char hex[]="0123456789ABCDEF";
    u32 n=0;
    for(u32 i=0;prefix[i];i++)out[n++]=prefix[i];
    u32 value=(u32)root;
    for(int shift=28;shift>=0;shift-=4)out[n++]=hex[(value>>shift)&15];
    out[n]=0;
}

static bool vehicle_ai_create_spawn(void* root,void* manager) {
    if(!root || !manager)return false;
    if(vehicle_ai_has_child_type(root,0x892bac,manager))return true;

    char generated[32];
    vehicle_ai_name(generated,root);

    typedef void (__thiscall* StringCreate)(void*,const char*);
    typedef void (__thiscall* StringDestroy)(void*);
    typedef void* (__thiscall* CreateTemplate)(void*,u32,void*);
    typedef void (__thiscall* SetBool)(void*,u8);
    typedef void (__thiscall* SetFlags)(void*,u32,u32);
    typedef void (__thiscall* AddTemplate)(void*,void*);
    typedef void (__thiscall* SetCurrent)(void*,void*);

    u32 nameText[7];
    (*engine<StringCreate*>(0x87f46c))(nameText,generated);

    void* savedCurrent=method<PtrMethod>(manager,0x54)(manager);
    void* spawn=vehicle_ai_find_object(manager,nameText);
    if(spawn && !vehicle_ai_exact_type(spawn,0x892bac))spawn=0;

    if(!spawn) {
        u32 spawnType=*engine<u32*>(0x892bac);
        spawn=spawnType?method<CreateTemplate>(manager,0x60)(manager,spawnType,nameText):0;
    }

    bool ok=false;
    if(spawn && vehicle_ai_exact_type(spawn,0x892bac)) {
        // Mirror the common hand-authored vehicle SpawnPoint template flags.
        // ObjectTemplate vtable +0x48 is (setMask, clearMask).
        method<SetFlags>(spawn,0x48)(spawn,0x08|0x20,0);

        // SpawnPoint interface starts at template +0x60.
        // Command mapping recovered from BF2 1.50:
        //   +0x40 setEnterOnSpawn
        //   +0x48 setAIEnterOnSpawn
        //   +0x68 setOnlyForAI
        //   +0x70 setOnlyForHuman
        void* spawnInterface=(u8*)spawn+0x60;
        method<SetBool>(spawnInterface,0x40)(spawnInterface,1);
        method<SetBool>(spawnInterface,0x48)(spawnInterface,0);
        method<SetBool>(spawnInterface,0x68)(spawnInterface,0);
        method<SetBool>(spawnInterface,0x70)(spawnInterface,0);

        void* base=vehicle_ai_object_template_base(root);
        if(base) {
            void* childInterface=(u8*)base+0x210;
            method<AddTemplate>(childInterface,0x10)(childInterface,nameText);
            ok=vehicle_ai_has_child_type(root,0x892bac,manager);
        }
    }

    method<SetCurrent>(manager,0x58)(manager,savedCurrent);
    (*engine<StringDestroy*>(0x87f228))(nameText);
    return ok;
}


static bool vehicle_ai_runtime_parent_is_pco(void* instance) {
    if(!instance)return false;
    void* parent=field<void*>(instance,0x28);
    if(!parent)return false;
    void* parentTemplate=field<void*>(parent,0x14);
    return parentTemplate && vehicle_ai_exact_type(parentTemplate,0x91c404);
}

static void vehicle_ai_prepare_pco_instance(void* instance) {
    if(!RuntimeConfig.vehicleAiSpawn || !instance)return;
    VehicleAiSpawnStats.attempts++;
    VehicleAiSpawnStats.pco++;

    void* root=field<void*>(instance,0x14);
    if(!root || !vehicle_ai_exact_type(root,0x91c404)) {
        VehicleAiSpawnStats.failed++;
        VehicleAiSpawnStats.completed=1;
        return;
    }

    // 0x62889B attaches a PCO child runtime to its parent before the child's
    // +0x1C initializer is called, so this rejects gunner/copilot child PCOs.
    if(vehicle_ai_runtime_parent_is_pco(instance)) {
        VehicleAiSpawnStats.skippedChild++;
        VehicleAiSpawnStats.completed=1;
        return;
    }
    VehicleAiSpawnStats.roots++;
    VehicleAiSpawnStats.templates++;

    void* manager=*engine<void**>(0xa08f5c);
    void* aiManager=*engine<void**>(0xa386d4);
    if(!manager || !aiManager) {
        VehicleAiSpawnStats.failed++;
        VehicleAiSpawnStats.completed=1;
        return;
    }

    if(vehicle_ai_has_child_type(root,0x892bac,manager)) {
        VehicleAiSpawnStats.skippedExisting++;
        VehicleAiSpawnStats.completed=1;
        return;
    }
    if(!vehicle_ai_has_child_type(root,0x91c1f0,manager)) {
        VehicleAiSpawnStats.skippedNoEntry++;
        VehicleAiSpawnStats.completed=1;
        return;
    }
    if(!vehicle_ai_mobile_physics(root)) {
        VehicleAiSpawnStats.skippedNotMobile++;
        VehicleAiSpawnStats.completed=1;
        return;
    }

    // Vehicle AI-template qualification gate. This decides whether the vehicle
    // is safe for BOT use; it does NOT make the SpawnPoint BOT-only.
    void* base=vehicle_ai_object_template_base(root);
    void* ai=base?vehicle_ai_find_ai_template(aiManager,(u8*)base+0x18c):0;
    if(!ai) {
        VehicleAiSpawnStats.skippedNoAi++;
        VehicleAiSpawnStats.completed=1;
        return;
    }
    void** plugins=field<void**>(ai,0);
    void* mobile=plugins?plugins[3]:0;
    if(!mobile || method<IntMethod>(mobile,0x8)(mobile)!=3) {
        VehicleAiSpawnStats.skippedNoAiMobile++;
        VehicleAiSpawnStats.completed=1;
        return;
    }

    VehicleAiSpawnStats.candidates++;
    if(vehicle_ai_create_spawn(root,manager))VehicleAiSpawnStats.created++;
    else VehicleAiSpawnStats.failed++;
    VehicleAiSpawnStats.completed=1;
}

extern "C" void __fastcall VehicleAiSpawnPcoInit(void* instance,void*) {
    // This wrapper replaces exactly the original call at BF2.exe 0x5FA583.
    // Mutation happens immediately before 0x6271D0 calls template +0xF0(runtime),
    // guaranteeing the new child participates in this PCO's native child
    // construction and the subsequent SpawnPoint collection/SpawnManager path.
    vehicle_ai_prepare_pco_instance(instance);
    engine<VoidMethod>(0x6271d0)(instance);
}
