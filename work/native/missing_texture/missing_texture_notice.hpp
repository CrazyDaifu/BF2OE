#pragma once

// Only called after the original wrapper commit has completed. No retained name
// queue: the caller's original bytes are appended before its frame can disappear.
namespace bf2oe_notice {
struct RecordResult {
    bool completed,pathAvailable,listIncomplete;
    DWORD error, rollbackError, unlockError;
};
static SRWLOCK recordLock=SRWLOCK_INIT;
static HANDLE recordFile=INVALID_HANDLE_VALUE;
static wchar_t recordPath[32768];
static bool sessionWritten=false,previousIncomplete=false;
static bool pendingFailureMarker=false,listIncompleteEver=false;
static LONG noticeClaim=0,recordFailureCount=0,noticeFailureCount=0;


static DWORD LastErrorOr(DWORD fallback) {
    const DWORD value=platform.GetLastError();return value?value:fallback;
}
static void Diagnostic(const char* stage,DWORD error,DWORD rollback=0) {
    char text[256];
    TextBuilder<char> message(text,sizeof(text));message.Append("N1 missing-texture notice/list ");message.Append(stage);message.Append(": error=");message.Decimal(error);message.Append(" rollbackError=");message.Decimal(rollback);message.Append("; successful fallback is retained");
    Log(text);
}
static DWORD MakeRecordPath() {
    if(recordPath[0])return ERROR_SUCCESS;
    static wchar_t modulePath[32768]; // Serialized scratch, no large stack or CRT probe.
    const DWORD length=platform.GetModuleFileNameW(selfModule,modulePath,32768);
    if(!length)return LastErrorOr(ERROR_MOD_NOT_FOUND);
    if(length>=32768)return ERROR_FILENAME_EXCED_RANGE;
    wchar_t* slash=LastSlash(modulePath);if(!slash)return ERROR_BAD_PATHNAME;
    *(slash+1)=0;
    const wchar_t filename[]=L"BF2OE\\logs\\BF2OE.MissingTexture.missing.txt";
    const size_t directoryLength=WideLength(modulePath);
    const bool extended=WideStarts(modulePath,L"\\\\?\\");
    const bool unc=!extended&&WideStarts(modulePath,L"\\\\");
    const size_t prefix=extended?0:(unc?8:4);
    const size_t skip=unc?2:0;
    const size_t total=prefix+directoryLength-skip+WideLength(filename);
    if(total>=32768)return ERROR_FILENAME_EXCED_RANGE;
    if(prefix)WideCopy(recordPath,unc?L"\\\\?\\UNC\\":L"\\\\?\\");
    if(WideCat(recordPath,modulePath+skip)||WideCat(recordPath,filename)){
        recordPath[0]=0;return ERROR_FILENAME_EXCED_RANGE;
    }
    return ERROR_SUCCESS;
}
static DWORD WriteAll(const void* bytes,size_t length) {
    const BYTE* next=static_cast<const BYTE*>(bytes);
    while(length){
        const DWORD requested=static_cast<DWORD>(length>65536?65536:length);
        DWORD written=0;
        if(!platform.WriteFile(recordFile,next,requested,&written,nullptr))return LastErrorOr(ERROR_WRITE_FAULT);
        if(!written||written>requested)return ERROR_WRITE_FAULT;
        next+=written;length-=written;
    }
    return ERROR_SUCCESS;
}
static void CloseRecordFile() {
    if(recordFile!=INVALID_HANDLE_VALUE){
        const HANDLE value=recordFile;recordFile=INVALID_HANDLE_VALUE;
        if(!platform.CloseHandle(value))Diagnostic("close list handle",LastErrorOr(ERROR_INVALID_HANDLE));
    }
}
static RecordResult AppendRequest(const char* name) {
    RecordResult result={false,false,false,ERROR_SUCCESS,ERROR_SUCCESS,ERROR_SUCCESS};
    platform.AcquireSRWLockExclusive(&recordLock);
    result.error=MakeRecordPath();
    if(!result.error&&recordFile==INVALID_HANDLE_VALUE){
        recordFile=platform.CreateFileW(recordPath,GENERIC_WRITE|GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                               nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(recordFile==INVALID_HANDLE_VALUE)result.error=LastErrorOr(ERROR_ACCESS_DENIED);
    }
    OVERLAPPED range={};bool locked=false;LARGE_INTEGER originalEnd={};
    if(!result.error){
        locked=platform.LockFileEx(recordFile,LOCKFILE_EXCLUSIVE_LOCK|LOCKFILE_FAIL_IMMEDIATELY,0,MAXDWORD,MAXDWORD,&range)!=FALSE;
        if(!locked)result.error=LastErrorOr(ERROR_LOCK_FAILED);
    }
    bool positioned=false;
    if(!result.error){
        LARGE_INTEGER zero={};
        positioned=platform.SetFilePointerEx(recordFile,zero,&originalEnd,FILE_END)!=FALSE;
        if(!positioned)result.error=LastErrorOr(ERROR_SEEK);
    }
    if(!result.error){
        char prefix[224];
        if(pendingFailureMarker){
            const char marker[]="\r\n[N1 WARNING: successful fallback request(s) were not recorded; repair list may be incomplete; see BF2OE.MissingTexture.log]\r\n";
            result.error=WriteAll(marker,sizeof(marker)-1);
        }
        if(!result.error&&previousIncomplete){
            const char marker[]="\r\n[N1 WARNING: previous record was incomplete and could not be truncated]\r\n";
            result.error=WriteAll(marker,sizeof(marker)-1);
        }
        if(!result.error&&!sessionWritten){
            TextBuilder<char> text(prefix,sizeof(prefix));text.Append("[N1 startup PID=");text.Decimal(platform.GetCurrentProcessId());text.Append("] Successful missing-texture fallback requests follow; original engine names may have no extension.\r\n");
            result.error=text.good?WriteAll(prefix,text.used):ERROR_INVALID_DATA;
        }
        if(!result.error){
            TextBuilder<char> text(prefix,sizeof(prefix));text.Append("PID=");text.Decimal(platform.GetCurrentProcessId());text.Append("\t");
            result.error=text.good?WriteAll(prefix,text.used):ERROR_INVALID_DATA;
        }
        if(!result.error){
            const char* value=name?name:"<original request name unavailable>";
            result.error=WriteAll(value,ByteLength(value));
        }
        if(!result.error)result.error=WriteAll("\r\n",2);
        if(!result.error){result.completed=true;sessionWritten=true;previousIncomplete=false;pendingFailureMarker=false;}
    }
    if(result.error&&positioned){
        if(!platform.SetFilePointerEx(recordFile,originalEnd,nullptr,FILE_BEGIN)||!platform.SetEndOfFile(recordFile)){
            result.rollbackError=LastErrorOr(ERROR_WRITE_FAULT);previousIncomplete=true;
        }
    }
    if(locked&&!platform.UnlockFileEx(recordFile,0,MAXDWORD,MAXDWORD,&range))result.unlockError=LastErrorOr(ERROR_LOCK_FAILED);
    if(result.error||result.unlockError)CloseRecordFile(); // Also releases any surviving file lock.
    if(result.error){pendingFailureMarker=true;listIncompleteEver=true;}
    result.pathAvailable=recordPath[0]!=0; // A published path is immutable thereafter.
    result.listIncomplete=listIncompleteEver;
    platform.ReleaseSRWLockExclusive(&recordLock);
    if(result.error){_InterlockedIncrement(&recordFailureCount);Diagnostic("append request failed; repair list may be incomplete",result.error,result.rollbackError);}
    if(result.unlockError)Diagnostic("unlock list",result.unlockError);
    return result;
}

struct NoticeContext { wchar_t* text; };
static DWORD WINAPI ShowNotice(void* parameter) {
    NoticeContext* context=static_cast<NoticeContext*>(parameter);
    if(!platform.MessageBoxW(nullptr,context->text,L"BF2OE 缺失贴图提醒",MB_OK|MB_ICONWARNING|MB_SETFOREGROUND|MB_TOPMOST)){
        _InterlockedIncrement(&noticeFailureCount);Diagnostic("MessageBoxW failed",LastErrorOr(ERROR_GEN_FAILURE));
    }
    platform.HeapFree(platform.GetProcessHeap(),0,context->text);platform.HeapFree(platform.GetProcessHeap(),0,context);
    return 0;
}
static void StartNoticeOnce(const char* name,const RecordResult& record) {
    if(_InterlockedCompareExchange(&noticeClaim,1,0)!=0)return;
    const char* request=name?name:"<original request name unavailable>";
    UINT codepage=CP_UTF8;
    int nameCount=platform.MultiByteToWideChar(codepage,MB_ERR_INVALID_CHARS,request,-1,nullptr,0);
    if(!nameCount){codepage=CP_ACP;nameCount=platform.MultiByteToWideChar(codepage,0,request,-1,nullptr,0);}
    DWORD error=0;
    NoticeContext* context=nullptr;wchar_t* wideName=nullptr;
    if(!nameCount)error=LastErrorOr(ERROR_NO_UNICODE_TRANSLATION);
    if(!error){
        const wchar_t* path=record.pathAvailable?recordPath:L"（无法确定清单路径）";
        const size_t capacity=static_cast<size_t>(nameCount)+WideLength(path)+768;
        if(capacity>(static_cast<size_t>(-1)/sizeof(wchar_t)))error=ERROR_NOT_ENOUGH_MEMORY;
        else {
            context=static_cast<NoticeContext*>(platform.HeapAlloc(platform.GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(NoticeContext)));
            wideName=static_cast<wchar_t*>(platform.HeapAlloc(platform.GetProcessHeap(),0,static_cast<size_t>(nameCount)*sizeof(wchar_t)));
            if(context)context->text=static_cast<wchar_t*>(platform.HeapAlloc(platform.GetProcessHeap(),0,capacity*sizeof(wchar_t)));
            if(!context||!wideName||!context->text)error=ERROR_NOT_ENOUGH_MEMORY;
            else if(!platform.MultiByteToWideChar(codepage,codepage==CP_UTF8?MB_ERR_INVALID_CHARS:0,request,-1,wideName,nameCount))error=LastErrorOr(ERROR_NO_UNICODE_TRANSLATION);
            else {
                TextBuilder<wchar_t> message(context->text,capacity);
                message.Append(L"BF2OE 检测到缺失贴图，已用紫黑方格占位，游戏可以继续运行。\r\n\r\n请修复或补齐模组/地图的贴图。\r\n");
                if(record.completed)message.Append(record.listIncomplete?L"缺失清单（记录曾失败，清单可能不完整）：\r\n":L"缺失清单：\r\n");
                else {message.Append(L"清单写入失败（错误码 ");message.Decimal(record.error);message.Append(L"，截断回退错误码 ");message.Decimal(record.rollbackError);message.Append(L"），文件可能不存在或不完整。\r\n目标清单：\r\n");}
                message.Append(path);message.Append(L"\r\n\r\n首个成功容错的原请求：\r\n");message.Append(wideName);
                message.Append(L"\r\n\r\n引擎请求可能没有扩展名，清单不推测 DDS/TGA 后缀。\r\n本提醒每次游戏进程只显示一次。");
                if(!message.good)error=ERROR_INVALID_DATA;
            }
        }
    }
    if(wideName)platform.HeapFree(platform.GetProcessHeap(),0,wideName);
    if(!error){
        HANDLE thread=platform.CreateThread(nullptr,0,ShowNotice,context,0,nullptr);
        if(thread){if(!platform.CloseHandle(thread))Diagnostic("close notice thread handle",LastErrorOr(ERROR_INVALID_HANDLE));return;}
        error=LastErrorOr(ERROR_NOT_ENOUGH_MEMORY);
    }
    if(context){if(context->text)platform.HeapFree(platform.GetProcessHeap(),0,context->text);platform.HeapFree(platform.GetProcessHeap(),0,context);}
    _InterlockedIncrement(&noticeFailureCount);Diagnostic("start first notice failed",error);
}
static void AfterSuccessfulCommit(const char* name) {
    const RecordResult record=AppendRequest(name);
    StartNoticeOnce(name,record);
}
}
