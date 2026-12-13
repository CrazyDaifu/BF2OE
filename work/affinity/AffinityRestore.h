struct RecoveryTrace {u32 magic;volatile u32 restoreFailures;volatile u32 fallbackFailures;volatile u32 disabled;};
static bool RestoreAffinity(SetThreadAffinityMaskFn set,GetProcessAffinityMaskFn masks,
                            HANDLE process,HANDLE thread,u32 previous,RecoveryTrace& trace) {
    if(set(thread,previous))return true;
    trace.restoreFailures++;trace.disabled=1;
    u32 available=0,system=0;
    if(masks&&masks(process,&available,&system)&&available){
        // Keep original thread restrictions when still permitted by the process.
        u32 safe=previous&available;if(!safe)safe=available;
        if(set(thread,safe))return false;
    }
    trace.fallbackFailures++;return false;
}
