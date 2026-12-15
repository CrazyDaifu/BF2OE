#pragma once
// Included inside MotionDiagnostic, with its existing lock held. All pointers
// are borrowed only for the current callback. The snapshot owns the names.
static void ScheduleName(char* out,u32 capacity,const char* src,u32 length){
    if(!src||!length||length>=capacity)return;
    for(u32 i=0;i<length;++i)out[i]=src[i];
    out[length]=0;
}

static void ScheduleLayerNames(bf2oe_motion_schedule::ActionSample& a,void* table,bool triggers){
    if(!table||!a.layerCount)return;
    void* sentinel=field<void*>(table,4);
    if(!sentinel)return;
    void* todo[64];
    u32 count=1,remaining=a.layerCount;
    todo[0]=field<void*>(sentinel,4);
    for(u32 visited=0;count&&remaining&&visited<512;++visited){
        void* node=todo[--count];
        if(!node||node==sentinel)continue;
        const u32 object=field<u32>(node,0x28);
        for(u32 i=0;object&&i<a.layerCount;++i){
            auto& layer=a.layers[i];
            if(object!=(triggers?layer.trigger:layer.bundle))continue;
            char* out=triggers?layer.triggerName:layer.bundleName;
            if(*out)continue;
            const u32 length=field<u32>(node,0x20),cap=field<u32>(node,0x24);
            if(length>cap||cap>4096)continue;
            const char* text=cap>=16?field<const char*>(node,0x10):(const char*)node+0x10;
            ScheduleName(out,triggers?sizeof(layer.triggerName):sizeof(layer.bundleName),text,length);
            if(*out)--remaining;
        }
        if(count>61)return;
        todo[count++]=field<void*>(node,0);
        todo[count++]=field<void*>(node,8);
    }
}

static void ScheduleActions(bf2oe_motion_schedule::ActionSample& a,const OwnedMotion::Input& in){
    void* context=in.context;
    void* zoom=DefaultSideZoomComponent(in.weapon);
    void* ammo=reload_ammo(in.weapon);
    a.zoomLevel=zoom?field<u32>(zoom,0xc):~0u;
    a.ammoState=ammo?field<u32>(ammo,0x3c):~0u;
    a.messages=field<u32>(context,8);
    a.previousMessages=field<u32>(context,0xc);
    a.defaultSide=default_side.valid&&default_side.owns&&default_side.actor==in.actor&&
        default_side.weapon==in.weapon&&default_side.contract.context==context&&default_side.motion.side;
    a.reloadInstance=root_reload.actor==in.actor&&root_reload.weapon==in.weapon&&
        root_reload.context==context?(u32)root_reload.instance:0;
    const auto& ticket=ModernReloadState;
    const bool modern=ticket.actor==in.actor&&ticket.weapon==in.weapon&&ticket.context==context&&ticket.ammo==ammo;
    a.modernInstance=modern?(u32)ticket.instance:0;
    a.modernAds=modern?ticket.ads:0;
    a.modernFast=modern?ticket.fast:0;
    a.modernEmpty=modern?ticket.empty:0;
    a.weaponName[0]=0;
    u32 length=0;
    const char* name=WeaponProfileTemplateName(in.weapon,length);
    ScheduleName(a.weaponName,sizeof(a.weaponName),name,length);
    const auto list=PlaybackInstanceList::Read(context);
    a.layerTotal=list.count;
    a.layerCount=a.listValid=0;
    void* head=list.head;
    if(!head||a.layerTotal>256)return;
    void* node=field<void*>(head,0);
    for(u32 j=0;j<a.layerTotal;++j){
        if(!node||node==head)return;
        void* instance=field<void*>(node,8);
        if(!instance)return;
        node=field<void*>(node,0);
        if(j>=bf2oe_motion_schedule::MaxLayers)continue;
        void* bundle=field<void*>(instance,8);
        if(!bundle)return;
        auto& layer=a.layers[j];
        layer.instance=(u32)instance;
        layer.trigger=field<u32>(instance,0xc);
        layer.bundle=(u32)bundle;
        layer.singleClip=(u32)RootSingleAnimation(bundle);
        layer.priority=field<u32>(instance,0x3c);
        layer.applicationClass=field<u8>(instance,0x37);
        layer.elapsed=field<float>(instance,0x10);
        layer.duration=field<float>(bundle,0x1c);
        layer.rate=field<float>(instance,0x38);
        layer.base=field<float>(instance,0x1c);
        layer.effective=field<float>(instance,0x28);
        layer.factor20=field<float>(instance,0x20);
        layer.factor24=field<float>(instance,0x24);
        layer.triggerName[0]=layer.bundleName[0]=0;
    }
    if(node!=head)return;
    a.listValid=1;
    a.layerCount=a.layerTotal<bf2oe_motion_schedule::MaxLayers?a.layerTotal:bf2oe_motion_schedule::MaxLayers;
    void* factory=field<void*>(context,0x48);
    if(!factory||field<void*>(factory,0)!=engine<void*>(0x940c74))return;
    ScheduleLayerNames(a,field<void*>(factory,4),true);
    ScheduleLayerNames(a,field<void*>(factory,8),false);
}

static bool ScheduleLocalPose(const OwnedMotion::Input& in,bf2oe_motion_schedule::LocalPose& out){
    const u32 slots[]={FirstPersonRig::Left+FirstPersonRig::Wrist,
        FirstPersonRig::Right+FirstPersonRig::Wrist,FirstPersonRig::Equipment,FirstPersonRig::Root};
    for(u32 k=0;k<4;++k){
        u32 bone=slots[k];
        PoseMatrix m=Read(in.pose,bone);
        if(k==3)m=PoseMul(m,PoseInv(Read(in.pose,FirstPersonRig::Camera)));
        else{
            // Use the validated hierarchy, including CND's shorter wrist chain.
            while(bone!=FirstPersonRig::Root){
                u32 parent=field<unsigned short>(in.definition,bone*36+6);
                if(!parent||parent>=bone)return false;
                bone=parent;
                if(bone!=FirstPersonRig::Root)m=PoseMul(m,Read(in.pose,bone));
            }
        }
        if(!PoseRigid(m))return false;
        for(u32 j=0;j<16;++j)out.matrix[k][j]=m.a[j];
    }
    return true;
}
