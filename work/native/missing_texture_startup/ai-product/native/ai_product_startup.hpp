#pragma once
// Include ONLY inside bf2oe_missing_texture_startup after diagnostic() and
// immediately before initialize(). Uses the existing resolved main-image APIs.
// Concrete installed layout confirmed by AiServiceResources/packaging producer:
// BF2OE/AIService/runtime/python/python.exe and source/candidates/... controller.
static WCHAR aiProductExe[32768],aiProductScript[32768],aiProductRoot[32768];
static WCHAR aiProductSessionRoot[32768],aiProductCommand[32768];
static WCHAR aiProductEventPipe[240],aiProductCommandPipe[240];
struct AiWideWriter {
    WCHAR* p;DWORD capacity,used;bool okay;
    AiWideWriter(WCHAR* value,DWORD bytes,DWORD start=0):p(value),capacity(bytes),used(start),okay(start<bytes){if(okay)p[start]=0;}
    void character(WCHAR ch){if(used+1>=capacity){okay=false;return;}p[used++]=ch;p[used]=0;}
    void text(const WCHAR* value){while(*value)character(*value++);}
    void decimal(bf2oe_ai_session::Id value){
        WCHAR digits[20];DWORD count=0;
        do{bf2oe_ai_session::Id quotient{};DWORD remainder=0;
            for(int bit=63;bit>=0;--bit){const DWORD one=bit>=32?((value.high>>(bit-32))&1u):((value.low>>bit)&1u);
                remainder=(remainder<<1)|one;
                if(remainder>=10){remainder-=10;if(bit>=32)quotient.high|=DWORD(1)<<(bit-32);else quotient.low|=DWORD(1)<<bit;}}
            digits[count++]=WCHAR(L'0'+remainder);value=quotient;
        }while(!bf2oe_ai_session::zero(value));
        while(count)character(digits[--count]);
    }
    void quoted(const WCHAR* value){character(L'"');text(value);character(L'"');}
};
static bool aiSafePath(const WCHAR* value){
    if(!value||!value[0])return false;
    const bool absolute=(value[0]&&value[1]==L':'&&(value[2]==L'\\'||value[2]==L'/'))||(value[0]==L'\\'&&value[1]==L'\\');
    if(!absolute)return false;
    for(DWORD i=0;value[i];++i)if(value[i]==L'"'||value[i]<32)return false;
    return true;
}
static void __cdecl aiProductLog(const char* stage,bf2oe_ai_session::Word error){diagnostic(stage,error);}
static void __cdecl clearAiProductRoute(bf2oe_ai_session::Word module){
    // Runtime releases its owner gate BEFORE this callback. Keep lock order:
    // select_and_load already holds aiRouteLock when it calls bind_verified.
    context.platform.AcquireSRWLockExclusive(&aiRouteLock);
    if(reinterpret_cast<ULONG_PTR>(context.aiState.acceptedModule)==module){
        context.aiState.acceptedModule=nullptr;
        BYTE* file=reinterpret_cast<BYTE*>(&context.aiState.acceptedFile);
        for(DWORD i=0;i<sizeof(context.aiState.acceptedFile);++i)file[i]=0;
        context.aiState.configuration.configured=false;
        context.aiState.configuration.value.budgetPermille=0;
        context.aiState.configuration.value.follow=false;
    }
    context.platform.ReleaseSRWLockExclusive(&aiRouteLock);
}
static void __cdecl aiProductFaultNotice(bf2oe_ai_session::Word stage,bf2oe_ai_session::Word module,bf2oe_ai_session::Word error){
    (void)module;
    diagnostic(stage==bf2oe_ai_receipts::CleanupAdmission?
        "AI UNSUPPORTED DIRECT CLEANUP PATH: terminating before UAF; not a successful map transition":
        "AI native lifecycle identity/unload proof failure: terminating before unsafe continuation",error);
    context.platform.MessageBoxW(nullptr,
        stage==bf2oe_ai_receipts::CleanupAdmission?
        L"检测到不支持的直接 AI 清理路径，且正常地图退出许可尚未成立。为避免异步线程访问已释放对象（UAF），游戏将终止。此结果不是换图成功。请查看 BF2OE/logs/BF2OE.NativeStartup.log。普通菜单换图、自动轮换和正常退出不应触发此保护；控制台/admin 强制卸载暂不支持。":
        L"AI 原生模块身份或卸载完成证据不一致。为避免访问已释放对象，游戏将终止；这不是成功换图。请查看 BF2OE/logs/BF2OE.NativeStartup.log。",
        L"BF2OE AI 生命周期保护",MB_OK|MB_ICONERROR|MB_SETFOREGROUND|MB_TOPMOST);
    // The receipt adapter invokes __fastfail after this notice returns; never
    // return to stock destruction as if this were a successful cleanup.
}
static bool prepareAiProduct(HMODULE kernel){
    using GetEnvironmentFn=decltype(&::GetEnvironmentVariableW);
    using GetTimesFn=decltype(&::GetProcessTimes);
    auto environment=reinterpret_cast<GetEnvironmentFn>(context.procedure(kernel,"GetEnvironmentVariableW"));
    auto times=reinterpret_cast<GetTimesFn>(context.procedure(kernel,"GetProcessTimes"));
    if(!environment||!times)return false;
    DWORD length=context.platform.GetModuleFileNameW(context.mainModule,aiProductRoot,32768);
    if(!length||length>=32768||!aiSafePath(aiProductRoot))return false;
    DWORD directory=length;while(directory&&aiProductRoot[directory-1]!=L'\\'&&aiProductRoot[directory-1]!=L'/')--directory;
    if(!directory)return false;aiProductRoot[directory]=0;
    AiWideWriter root(aiProductExe,32768);root.text(aiProductRoot);root.text(L"BF2OE\\AIService");
    if(!root.okay)return false;
    // Keep the root without trailing separator; every quoted path ends in a
    // non-backslash so CreateProcessW cannot consume a closing quote as escape.
    for(DWORD i=0;i<=root.used;++i)aiProductRoot[i]=aiProductExe[i];
    AiWideWriter exe(aiProductExe,32768);exe.text(aiProductRoot);exe.text(L"\\runtime\\python\\python.exe");
    AiWideWriter script(aiProductScript,32768);script.text(aiProductRoot);script.text(L"\\source\\candidates\\ai-joint-cancel-race-20261024\\product_controller.py");
    if(!exe.okay||!script.okay)return false;
    const WCHAR* requiredFiles[2]={aiProductExe,aiProductScript};
    for(DWORD i=0;i<2;++i) {
        const DWORD attributes=context.getFileAttributesW(requiredFiles[i]);
        if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY))return false;
    }
    length=environment(L"LOCALAPPDATA",aiProductSessionRoot,32768);
    if(!length||length>=32768||!aiSafePath(aiProductSessionRoot))return false;
    while(length&&(aiProductSessionRoot[length-1]==L'\\'||aiProductSessionRoot[length-1]==L'/'))aiProductSessionRoot[--length]=0;
    FILETIME created{},exit{},kernelTime{},userTime{};
    if(!times(context.platform.GetCurrentProcess(),&created,&exit,&kernelTime,&userTime))return false;
    const bf2oe_ai_session::Id ticks{created.dwLowDateTime,created.dwHighDateTime};
    const bf2oe_ai_session::Id pid{context.platform.GetCurrentProcessId(),0};
    // Append in-place without requiring a CRT string implementation.
    AiWideWriter session(aiProductSessionRoot,32768,length);
    session.text(L"\\BF2OE\\AIServiceSessions\\");session.decimal(pid);session.character(L'_');session.decimal(ticks);
    AiWideWriter event(aiProductEventPipe,240);event.text(L"\\\\.\\pipe\\BF2OE_AI_");event.decimal(pid);event.character(L'_');event.decimal(ticks);
    AiWideWriter commands(aiProductCommandPipe,240);commands.text(aiProductEventPipe);commands.text(L"_Commands");
    AiWideWriter cmd(aiProductCommand,32768);cmd.quoted(aiProductExe);cmd.text(L" -X utf8 -B ");cmd.quoted(aiProductScript);
    cmd.text(L" watch --pid ");cmd.decimal(pid);cmd.text(L" --creation-ticks ");cmd.decimal(ticks);
    cmd.text(L" --session-root ");cmd.quoted(aiProductSessionRoot);cmd.text(L" --service-root ");cmd.quoted(aiProductRoot);
    cmd.text(L" --pipe-name ");cmd.quoted(aiProductEventPipe);
    if(!session.okay||!event.okay||!commands.okay||!cmd.okay)return false;
    const bf2oe_ai_product::LaunchConfig launch={aiProductExe,aiProductCommand,aiProductRoot,aiProductEventPipe,
        aiProductCommandPipe,aiProductLog,clearAiProductRoute,aiProductFaultNotice};
    return bf2oe_ai_product::prepare_runtime(context.mainModule,kernel,context.procedure,launch);
}
