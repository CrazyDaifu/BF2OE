struct ProcessorNumber {unsigned short group;u8 number;u8 reserved;};
struct ThreadGroupAffinity {u32 mask;unsigned short group;unsigned short reserved[3];};
typedef int (__stdcall *GetThreadGroupFn)(HANDLE,ThreadGroupAffinity*);
typedef void (__stdcall *GetProcessorExFn)(ProcessorNumber*);
struct GroupTrace {u32 magic;volatile u32 status;u32 processGroup;u32 threadGroup;};
static bool GroupAllowed(CpuGetGroupsFn groups,HANDLE process,const ProcessorNumber& cpu,GroupTrace& trace,unsigned short primary=0){
    unsigned short count=1,group=0xffff;
    if(!groups){trace.status=4;return false;}
    if(!groups(process,&count,&group)){trace.processGroup=group;trace.threadGroup=cpu.group;trace.status=count>1?3:4;return false;}
    trace.processGroup=group;trace.threadGroup=cpu.group;
    if(count!=1||group!=0||cpu.group!=0||primary!=0){trace.threadGroup=primary;trace.status=3;return false;}
    trace.status=2;return true;
}
