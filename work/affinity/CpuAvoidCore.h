// Self-process only. No heap, imports, worker or per-frame setter.
// Status: 2 applied/readback; 3 API unavailable; 4 existing defaults;
// 5 unsupported topology/no alternative; 6 API failure; 7 malformed data;
// 8 apply readback unknown; 9 default changed before commit.
typedef int (__stdcall *CpuGetInfoFn)(void*,u32,u32*,HANDLE,u32);
typedef int (__stdcall *CpuGetDefaultsFn)(HANDLE,u32*,u32,u32*);
typedef int (__stdcall *CpuSetDefaultsFn)(HANDLE,const u32*,u32);
typedef int (__stdcall *CpuGetGroupsFn)(HANDLE,unsigned short*,unsigned short*);
struct CpuAvoidApi {
    CpuGetInfoFn info;CpuGetDefaultsFn get;CpuSetDefaultsFn set;
    CpuGetGroupsFn groups;GetProcessAffinityMaskFn masks;
};
struct CpuAvoidTrace {
    u32 magic;volatile long once;volatile u32 status;u32 targetId;
    u32 excludedCount;u32 proposedCount;u32 readbackCount;u32 version;
};
static bool CpuIdsEqual(const u32* a,u32 na,const u32* b,u32 nb) {
    if(na!=nb)return false;
    for(u32 i=0;i<na;i++){u32 found=0;for(u32 j=0;j<nb;j++)if(a[i]==b[j])found++;if(found!=1)return false;}
    return true;
}
static u32 CpuAvoidRun(const CpuAvoidApi& api,HANDLE process,u8* buffer,u32 capacity,
                      CpuAvoidTrace& trace) {
    if(!api.info||!api.get||!api.set||!api.groups||!api.masks)return 3;
    unsigned short groupCount=1,group=0xffff;
    u32 processMask=0,systemMask=0;
    if(!api.groups(process,&groupCount,&group)||groupCount!=1||group!=0||
       !api.masks(process,&processMask,&systemMask)||!(processMask&2))return 5;
    u32 current[32],count=0;
    if(!api.get(process,current,32,&count)||count>32)return 6;
    // Respect launcher/administrator settings; never replace an existing default set.
    if(count)return 4;
    u32 bytes=0;
    if(!api.info(buffer,capacity,&bytes,process,0)||bytes>capacity)return 6;
    u32 offsets[32],rows=0;bool target=false;u8 core=0;
    for(u32 offset=0;offset<bytes;) {
        if(bytes-offset<8)return 7;
        const u32 size=*(u32*)(buffer+offset),type=*(u32*)(buffer+offset+4);
        if(size<8||size>bytes-offset)return 7;
        if(type==0) {
            if(size<32)return 7;
            const unsigned short g=*(unsigned short*)(buffer+offset+12);
            const u8 lp=buffer[offset+14];
            if(g==0&&lp<32&&(processMask&(1u<<lp))) {
                if(rows==32)return 7;
                for(u32 i=0;i<rows;i++)if(*(u32*)(buffer+offsets[i]+8)==*(u32*)(buffer+offset+8)||buffer[offsets[i]+14]==lp)return 7;
                offsets[rows++]=offset;
                if(lp==1){target=true;core=buffer[offset+15];trace.targetId=*(u32*)(buffer+offset+8);}
            }
        }
        offset+=size;
    }
    if(!target)return 5;
    u32 proposal[32],proposed=0;u8 cores[32];u32 coreCount=0;trace.excludedCount=0;
    for(u32 i=0;i<rows;i++) {
        const u32 offset=offsets[i];const u8 flags=buffer[offset+19];
        if(buffer[offset+15]==core){trace.excludedCount++;continue;}
        // Parked is transient; the scheduler can unpark it after initialization.
        if((flags&2)&&!(flags&4))continue;
        proposal[proposed++]=*(u32*)(buffer+offset+8);
        bool seen=false;for(u32 j=0;j<coreCount;j++)if(cores[j]==buffer[offset+15])seen=true;
        if(!seen)cores[coreCount++]=buffer[offset+15];
    }
    trace.proposedCount=proposed;
    if(coreCount<2)return 5;
    // Fresh read just before commit protects against already-visible external changes.
    if(!api.get(process,current,32,&count)||count>32)return 6;
    if(count)return 9;
    if(!api.set(process,proposal,proposed))return 6;
    if(!api.get(process,current,32,&count)||count>32)return 8;
    trace.readbackCount=count;
    // An unconfirmed/external result is retained for diagnosis; do not blindly clear it.
    return CpuIdsEqual(current,count,proposal,proposed)?2:8;
}
