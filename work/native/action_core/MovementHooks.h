#pragma once
// Exported symbol names are retained for the current catalog ABI.
// Pre/Dive/Slide/native/Post ordering is deliberately unchanged.
extern "C" void __fastcall SlideP1MoveSubmit(void* response,void*,void* vector){
    AirborneP0::submitPre(response,(const float*)vector);
    DiveP0::submit(response,(float*)vector);
    SlideP1::submit(response,(float*)vector);typedef void (__thiscall* Original)(void*,void*);engine<Original>(0x6ece70)(response,vector);
    AirborneP0::submitPost(response,(const float*)vector);
    DiveP0::submitPost(response);
}
extern "C" void __fastcall SlideP1Consume(void* response,void*,void* arg){
    AirborneP0::consumePre(response);
    SlideP1::contact(response);typedef void (__thiscall* Original)(void*,void*);engine<Original>(0x6ecf10)(response,arg);
    AirborneP0::consumePost(response);
}
extern "C" void __fastcall SlideP1PlayerFov(void* player,void*,float target,float duration){
    const void* caller=_ReturnAddress();
    UnifiedAimMapFov(player,target,duration,caller);
    if(SlideP1::state.mode==SlideP1::Active)SlideP1::playerSetFov(player,target,duration);
    else DiveP0::playerSetFov(player,target,duration);
    AdsFovTiming::captureFov(player,target,duration);
    LensFovProbe::setter(player,target,duration,(u32)caller);
}
