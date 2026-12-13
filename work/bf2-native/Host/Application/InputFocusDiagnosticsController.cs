using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    // Opt-in observer of an already integrated native diagnostic ring. No injection,
    // DLL loading, configuration changes, input synthesis, or game file writes.
    public sealed class InputFocusDiagnosticsController : IDisposable {
        const int HeaderBytes=64, RowBytes=188, Capacity=4096, TraceBytes=770112;
        const int HistoryCapacity=16384, DrainMilliseconds=100, MaximumExports=2;
        const uint Magic=0x31444649, Version=1;
        const uint QueryAccess=0x00101000; // SYNCHRONIZE | QUERY_LIMITED_INFORMATION
        const uint TraceAccess=QueryAccess|0x10|0x20|0x08; // VM_READ | VM_WRITE | VM_OPERATION
        const uint WaitTimeout=258;
        sealed class Layout {
            internal int Rva,RawOffset,ImageSize; internal byte[] Headers;
            internal string Sha256;
        }
        sealed class Session {
            internal readonly object IoGate=new object();
            internal IntPtr Handle,BaseAddress,TraceAddress; internal Mutex TraceLease; internal bool LeaseOwned;
            internal int Pid; internal long CreationTime; internal string ImagePath;
            internal DateTime AttachedUtc; internal readonly Stopwatch Clock=Stopwatch.StartNew();
            internal bool OwnsEnabled,TraceStarted,Exited,DisableConfirmed,DisableAttempted;
            internal string Error,DisableError,CleanupError;
            internal string ProcessState="not_observed",ProcessStateSource,DisableOutcome="not_attempted";
            internal DateTime ProcessStateObservedUtc; internal uint? ProcessWaitResult; internal int? ProcessWaitError;
            internal readonly byte[] ReadBuffer=new byte[TraceBytes];
            internal readonly byte[] History=new byte[HistoryCapacity*RowBytes];
            internal readonly long[] SeenUtcTicks=new long[HistoryCapacity],ElapsedMs=new long[HistoryCapacity];
            internal readonly Queue<string> Notes=new Queue<string>();
            internal int Count,Next; internal long Accepted,Evicted,Missed,InvalidRows,UnstableReads,SequenceResets;
            internal uint Cursor,InitialSequence,NativeOverwritten,NativeDropped,InitialDropped,NativeCalls;
            internal DateTime LastReadUtc; internal uint? FirstNativeTick;
        }
        sealed class Snapshot {
            internal int Pid,Count; internal long CreationTime,Accepted,Evicted,Missed,InvalidRows,UnstableReads,SequenceResets;
            internal string Label,Error,DisableError,CleanupError,ExeSha256,ProcessState,ProcessStateSource,DisableOutcome;
            internal DateTime ProcessStateObservedUtc; internal uint? ProcessWaitResult; internal int? ProcessWaitError;
            internal int Rva; internal bool Exited,DisableConfirmed; internal object AmmoSnapshot;
            internal DateTime AttachedUtc,CollectedUtc,LastReadUtc;
            internal uint InitialSequence,LastSequence,NativeOverwritten,NativeDropped,InitialDropped,NativeCalls;
            internal uint? FirstNativeTick;
            internal byte[] Rows; internal long[] SeenUtcTicks,ElapsedMs; internal string[] Notes;
        }
        [StructLayout(LayoutKind.Sequential)] struct FileTime {internal uint Low,High;}
        [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct ModuleEntry {
            internal uint Size,ModuleId,ProcessId,GlobalUsage,ProcessUsage;
            internal IntPtr BaseAddress; internal uint BaseSize; internal IntPtr Module;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] internal string ModuleName;
            [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] internal string ExePath;
        }
        [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool CloseHandle(IntPtr handle);
        [DllImport("kernel32.dll",SetLastError=true)] static extern uint GetProcessId(IntPtr handle);
        [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr handle,uint milliseconds);
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool QueryFullProcessImageName(IntPtr handle,uint flags,StringBuilder name,ref uint size);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetProcessTimes(IntPtr handle,out FileTime creation,out FileTime exit,out FileTime kernel,out FileTime user);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool ReadProcessMemory(IntPtr handle,IntPtr address,byte[] buffer,UIntPtr size,out UIntPtr read);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool WriteProcessMemory(IntPtr handle,IntPtr address,byte[] buffer,UIntPtr size,out UIntPtr written);
        [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr CreateToolhelp32Snapshot(uint flags,uint pid);
        [DllImport("kernel32.dll",EntryPoint="Module32FirstW",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool Module32First(IntPtr snapshot,ref ModuleEntry entry);
        readonly string path,directory;
        readonly object gate=new object(),exportGate=new object();
        readonly ManualResetEvent stop=new ManualResetEvent(false);
        readonly Queue<string> requests=new Queue<string>();
        readonly Queue<Snapshot> exports=new Queue<Snapshot>();
        Thread worker,exportWorker; Session active; Layout layout;
        bool disposed,stopDisposed; int number;
        public event Action<string> Status;
        public event Action<string> ReportReady;
        public string LogDirectory {get{return directory;}}
        public bool IsRunning {get{lock(gate)return worker!=null&&worker.IsAlive;}}
        public InputFocusDiagnosticsController(string exePath,string outputRoot) {
            if(String.IsNullOrWhiteSpace(exePath))throw new ArgumentException("请先选择实际游戏 EXE。");
            path=TargetPath.Resolve(exePath);
            if(String.IsNullOrWhiteSpace(outputRoot))throw new ArgumentException("请提供所选游戏的 BF2OE/logs/state-monitor 会话目录。","outputRoot");
            string root=Path.GetFullPath(outputRoot);
            directory=Path.Combine(root,"input-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss",CultureInfo.InvariantCulture)+"-"+Guid.NewGuid().ToString("N").Substring(0,8));
        }
        public void Start() {
            lock(gate) {
                if(disposed)throw new ObjectDisposedException("InputFocusDiagnosticsController");
                if(worker!=null&&worker.IsAlive)return;
                layout=ReadLayout(path);Directory.CreateDirectory(directory);requests.Clear();stop.Reset();
                worker=new Thread(Run){IsBackground=true,Name="BF2OE input diagnostics"};worker.Start();
            }
        }
        public void Stop() {
            Session current;
            lock(gate){if(stopDisposed)return;stop.Set();current=active;}
            // Disable synchronously; no export, disk IO, or seqlock retry on this path.
            if(current!=null)Disable(current);
        }
        internal void WaitForStop() {
            Thread ending;
            lock(gate){ending=worker;}
            if(ending==Thread.CurrentThread)return;
            if(ending!=null)ending.Join();
            // The sampler is the only producer, including its final snapshot.
            lock(exportGate){ending=exportWorker;}
            if(ending!=null&&ending!=Thread.CurrentThread)ending.Join();
        }
        public void ExportNow(string label) {
            bool accepted=false;
            lock(gate){if(!disposed&&worker!=null&&worker.IsAlive&&requests.Count<4){requests.Enqueue(CleanLabel(label));accepted=true;}}
            if(!accepted)Say("输入诊断尚未运行，或导出请求已满；未新增导出。");
        }
        public void Dispose() {
            Thread ending;
            lock(gate){if(disposed)return;disposed=true;ending=worker;}
            Stop();
            if(ending!=null&&ending!=Thread.CurrentThread)ending.Join(1500);
            lock(gate){if(ending==null||!ending.IsAlive)CloseStop();}
        }
        void CloseStop(){if(!stopDisposed){stopDisposed=true;stop.Dispose();}}
        void Say(string text){var callback=Status;if(callback!=null)try{callback(text);}catch{} }
        static string Utc(DateTime value){return value.ToUniversalTime().ToString("o",CultureInfo.InvariantCulture);}
        static string CleanLabel(string label) {
            if(String.IsNullOrWhiteSpace(label))return "manual_snapshot";
            var result=new StringBuilder();foreach(char c in label){if(result.Length>=80)break;if(!Char.IsControl(c))result.Append(c);}
            return result.Length==0?"manual_snapshot":result.ToString();
        }
        static uint Word(byte[] bytes,int offset){return BitConverter.ToUInt32(bytes,offset);}
        static Win32Exception LastError(){return new Win32Exception(Marshal.GetLastWin32Error());}
        static IntPtr Add(IntPtr address,int offset) {
            ulong start=unchecked((ulong)address.ToInt64());
            // Native BF2 is x86; preserve unsigned addresses with a 32-bit Host.
            if(IntPtr.Size==4)start=unchecked((uint)address.ToInt32());
            ulong sum=start+(uint)offset;if(offset<0||sum>UInt32.MaxValue)throw new InvalidDataException("诊断地址超出 x86 范围。");
            return IntPtr.Size==4?new IntPtr(unchecked((int)(uint)sum)):new IntPtr((long)sum);
        }
        static bool Same(byte[] left,byte[] right){if(left.Length!=right.Length)return false;for(int i=0;i<left.Length;i++)if(left[i]!=right[i])return false;return true;}
        static void Header(byte[] bytes) {
            if(bytes.Length<HeaderBytes||Word(bytes,0)!=Magic||Word(bytes,4)!=Version||Word(bytes,8)!=HeaderBytes||Word(bytes,12)!=RowBytes||Word(bytes,16)!=Capacity||Word(bytes,20)>1)
                throw new InvalidDataException("原生输入诊断 ABI 不匹配；未写入运行时状态。");
        }
        static Layout ReadLayout(string file) {
            byte[] bytes;
            using(var stream=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.Read)) {
                if(stream.Length>128*1024*1024||stream.Length<256)throw new InvalidDataException("目标 EXE 大小无效。");
                bytes=new byte[(int)stream.Length];int used=0;while(used<bytes.Length){int n=stream.Read(bytes,used,bytes.Length-used);if(n==0)throw new EndOfStreamException();used+=n;}
            }
            var pe=PeDiskMap.Read(bytes);int p=(int)Word(bytes,60),optional=p+24;
            int table=optional+BitConverter.ToUInt16(bytes,p+20),sections=BitConverter.ToUInt16(bytes,p+6);
            int rva=InputFocusDiagnosticInfo.Rva,raw=-1,matches=0;
            for(int i=0;i<sections;i++) {
                int at=table+i*40;uint va=Word(bytes,at+12),size=Word(bytes,at+16),flags=Word(bytes,at+36);
                if(rva>=va&&(long)rva+TraceBytes<=(long)va+size) {
                    if((flags&0xC0000000u)!=0xC0000000u||(flags&0x20000000u)!=0)throw new InvalidDataException("输入诊断区段不是可读写非执行数据。");
                    raw=checked((int)((long)Word(bytes,at+20)+rva-va));matches++;
                }
            }
            if(matches!=1||raw!=InputFocusDiagnosticInfo.RawOffset||!pe.ContainsRaw(raw,TraceBytes)||Word(bytes,optional+56)!=(uint)InputFocusDiagnosticInfo.ImageSize)
                throw new InvalidDataException("所选 EXE 不含本构建的输入诊断布局；请使用本构建正常应用后重试。");
            // Independently validate the optional fixed block, without changing
            // the input ring ABI or reading arbitrary process memory.
            int ammoRva=AmmoDiagnosticInfo.Rva,ammoRaw=-1,ammoMatches=0;
            for(int i=0;i<sections;i++){
                int at=table+i*40;uint va=Word(bytes,at+12),size=Word(bytes,at+16),flags=Word(bytes,at+36);
                if(ammoRva>=va&&(long)ammoRva+AmmoSnapshotDecoder.Bytes<=(long)va+size){
                    if((flags&0xE0000000u)!=0xC0000000u)throw new InvalidDataException("弹药诊断区段必须可读写且不可执行。");
                    ammoRaw=checked((int)((long)Word(bytes,at+20)+ammoRva-va));ammoMatches++;
                }
            }
            if(ammoMatches!=1||ammoRaw!=AmmoDiagnosticInfo.RawOffset||AmmoDiagnosticInfo.Bytes!=AmmoSnapshotDecoder.Bytes||!pe.ContainsRaw(ammoRaw,AmmoSnapshotDecoder.Bytes))throw new InvalidDataException("本构建弹药诊断布局不匹配。");
            var ammoInitial=new byte[AmmoSnapshotDecoder.Bytes];Buffer.BlockCopy(bytes,ammoRaw,ammoInitial,0,ammoInitial.Length);AmmoSnapshotDecoder.Header(ammoInitial);
            for(int i=12;i<ammoInitial.Length;i++)if(ammoInitial[i]!=0)throw new InvalidDataException("磁盘弹药诊断初值异常。");
            var initial=new byte[HeaderBytes];Buffer.BlockCopy(bytes,raw,initial,0,HeaderBytes);Header(initial);
            for(int j=20;j<HeaderBytes;j++)if(initial[j]!=0)throw new InvalidDataException("磁盘输入诊断初始状态异常。");
            int headerSize=checked((int)Word(bytes,optional+60));if(headerSize>65536)throw new InvalidDataException("PE 头空间过大。");
            var headers=new byte[headerSize];Buffer.BlockCopy(bytes,0,headers,0,headers.Length);
            return new Layout{Rva=rva,RawOffset=raw,ImageSize=(int)Word(bytes,optional+56),Headers=headers,Sha256=PatchEngine.Hash(bytes)};
        }
        static string ImagePath(IntPtr handle) {
            var text=new StringBuilder(32768);uint length=(uint)text.Capacity;
            if(!QueryFullProcessImageName(handle,0,text,ref length))throw LastError();return Path.GetFullPath(text.ToString());
        }
        static long Creation(IntPtr handle) {
            FileTime creation,exit,kernel,user;if(!GetProcessTimes(handle,out creation,out exit,out kernel,out user))throw LastError();
            return unchecked((long)(((ulong)creation.High<<32)|creation.Low));
        }
        static bool Alive(IntPtr handle) {
            uint result=WaitForSingleObject(handle,0);int error=result==UInt32.MaxValue?Marshal.GetLastWin32Error():0;
            if(result==0)return false;if(result==WaitTimeout)return true;
            if(result==UInt32.MaxValue)throw new Win32Exception(error,"WaitForSingleObject failed (Win32="+error+").");
            throw new IOException("Unexpected process wait result: "+result+".");
        }
        // Kernel signaled state belongs to this pinned handle, not a new PID lookup.
        // No polling delay, access re-open, memory read, or memory write occurs here.
        static void RecordProcessState(Session session,uint result,int error,string source) {
            session.ProcessStateObservedUtc=DateTime.UtcNow;session.ProcessStateSource=source;
            session.ProcessWaitResult=result;session.ProcessWaitError=result==UInt32.MaxValue?(int?)error:null;
            if(result==0) {
                session.Exited=true;session.OwnsEnabled=false;session.DisableConfirmed=false;
                session.ProcessState="terminated";session.DisableOutcome="not_applicable_process_ended";
            } else if(!session.Exited)session.ProcessState=result==WaitTimeout?"running":"unknown";
        }
        static void ObserveProcessState(Session session,string source) {
            lock(session.IoGate) {
                if(session.Handle==IntPtr.Zero) {
                    if(!session.Exited)session.ProcessState="unknown";
                    session.ProcessStateSource=source+": no pinned handle";session.ProcessStateObservedUtc=DateTime.UtcNow;
                    session.ProcessWaitResult=null;session.ProcessWaitError=null;return;
                }
                uint result=WaitForSingleObject(session.Handle,0);int error=result==UInt32.MaxValue?Marshal.GetLastWin32Error():0;
                RecordProcessState(session,result,error,source);
            }
        }
        static Exception TransferFailure(string operation,bool succeeded,ulong expected,ulong actual,int error) {
            if(!succeeded)return new Win32Exception(error,operation+" failed (Win32="+error+", transferred="+actual+", expected="+expected+").");
            if(actual!=expected)return new IOException(operation+" returned success with short byte count (transferred="+actual+", expected="+expected+"); no Win32 error was read.");
            return null;
        }
        static void RecordFailure(Session session,Exception error,string phase,bool cleanup) {
            string detail=error.GetType().Name+": "+error.Message;
            if(session.Error==null)session.Error=detail;
            if(cleanup&&session.CleanupError==null)session.CleanupError=detail;
            AddNote(session,phase+": "+detail);
        }
        static bool RequestedCancellation(Exception error,bool stopRequested) {return stopRequested&&error is OperationCanceledException;}
        static string FinalLabel(Session session) {
            return session.Exited?"process_exited_last_host_history":(session.Error!=null||session.DisableError!=null||session.CleanupError!=null)?"monitor_error_last_host_history":"monitor_stopped";
        }
        static void Identity(Session session) {
            if(session.Handle==IntPtr.Zero||!Alive(session.Handle))throw new InvalidOperationException("目标游戏进程已结束。");
            if(GetProcessId(session.Handle)!=(uint)session.Pid||Creation(session.Handle)!=session.CreationTime||!TargetPath.Same(ImagePath(session.Handle),session.ImagePath))
                throw new InvalidOperationException("目标路径、PID 或启动身份改变；已拒绝内存访问。");
        }
        static void Read(Session session,IntPtr address,byte[] buffer) {
            UIntPtr count;bool succeeded=ReadProcessMemory(session.Handle,address,buffer,(UIntPtr)(uint)buffer.Length,out count);
            int error=succeeded?0:Marshal.GetLastWin32Error();
            Exception failure=TransferFailure("ReadProcessMemory",succeeded,(ulong)buffer.Length,count.ToUInt64(),error);
            if(failure!=null){ObserveProcessState(session,"read_failure");throw failure;}
        }
        static byte[] ReadHeader(Session session){var bytes=new byte[HeaderBytes];Read(session,session.TraceAddress,bytes);Header(bytes);return bytes;}
        Session Find() {
            Session found=null;int matches=0,unknown=0;
            foreach(var process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(path)))using(process) {
                IntPtr handle=IntPtr.Zero;
                try {
                    handle=OpenProcess(QueryAccess,false,process.Id);if(handle==IntPtr.Zero)throw LastError();
                    if(!Alive(handle))continue;
                    string image=ImagePath(handle);if(!TargetPath.Same(TargetPath.Resolve(image),path))continue;
                    long created=Creation(handle);if(!Alive(handle))continue;
                    matches++;if(found==null)found=new Session{Pid=process.Id,CreationTime=created,ImagePath=image,AttachedUtc=DateTime.UtcNow};
                }catch(Win32Exception ex){unknown++;Say("无法核对同名进程身份："+ex.Message);}
                catch(InvalidOperationException){}
                finally{if(handle!=IntPtr.Zero)CloseHandle(handle);}
            }
            if(unknown!=0){Say("有同名进程身份无法核对；本次不附加。");return null;}
            if(matches>1){Say("发现多个同路径游戏进程；输入诊断等待唯一实例。");return null;}
            return found;
        }
        void Attach(Session session) {
            lock(session.IoGate) {
                if(stop.WaitOne(0))throw new OperationCanceledException("输入诊断已请求停止。");
                session.TraceLease=new Mutex(false,"Local\\BF2OE.InputFocusTrace."+session.Pid+"."+session.CreationTime);
                try{session.LeaseOwned=session.TraceLease.WaitOne(0);}catch(AbandonedMutexException){session.LeaseOwned=true;}
                if(!session.LeaseOwned)throw new InvalidOperationException("另一个修改器会话正在记录该进程的输入状态。");
                session.Handle=OpenProcess(TraceAccess,false,session.Pid);if(session.Handle==IntPtr.Zero)throw LastError();Identity(session);
                IntPtr snapshot=CreateToolhelp32Snapshot(0x08|0x10,(uint)session.Pid);
                if(snapshot==new IntPtr(-1))throw LastError();
                try {
                    var entry=new ModuleEntry();entry.Size=(uint)Marshal.SizeOf(typeof(ModuleEntry));
                    if(!Module32First(snapshot,ref entry))throw LastError();
                    if(!TargetPath.Same(TargetPath.Resolve(entry.ExePath),path)||entry.BaseSize!=(uint)layout.ImageSize)throw new InvalidDataException("加载的主模块与所选 EXE 不匹配。");
                    session.BaseAddress=entry.BaseAddress;session.TraceAddress=Add(entry.BaseAddress,layout.Rva);Add(session.TraceAddress,TraceBytes-1);
                }finally{CloseHandle(snapshot);}
                Identity(session);
                var headers=new byte[layout.Headers.Length];Read(session,session.BaseAddress,headers);
                if(!Same(headers,layout.Headers)||ReadLayout(path).Sha256!=layout.Sha256)throw new InvalidDataException("内存主模块头或所选 EXE 已改变；未开启诊断。");
                byte[] ringHeader=ReadHeader(session);
                if(Word(ringHeader,20)!=0)throw new InvalidOperationException("该游戏输入诊断已由其它会话开启；本次未接管。");
                session.Cursor=session.InitialSequence=Word(ringHeader,28);session.NativeDropped=session.InitialDropped=Word(ringHeader,36);session.NativeOverwritten=Word(ringHeader,32);session.NativeCalls=Word(ringHeader,40);
                // Ownership is recorded before the only write so failures still attempt cleanup.
                if(stop.WaitOne(0))throw new OperationCanceledException("输入诊断已请求停止。");
                session.OwnsEnabled=true;SetEnabled(session,1);session.TraceStarted=true;session.AttachedUtc=DateTime.UtcNow;session.Clock.Restart();
                AddNote(session,"enabled_after_path_pid_creation_header_validation");
            }
        }
        static void SetEnabled(Session session,uint value) {
            if(value>1)throw new ArgumentOutOfRangeException("value");
            Identity(session);ReadHeader(session);
            byte[] bytes=BitConverter.GetBytes(value);UIntPtr written;
            // Sole remote write in this controller. Never write revision, rows, config, or hooks.
            bool succeeded=WriteProcessMemory(session.Handle,Add(session.TraceAddress,20),bytes,(UIntPtr)4u,out written);
            int error=succeeded?0:Marshal.GetLastWin32Error();
            Exception failure=TransferFailure("WriteProcessMemory(enabled="+value+")",succeeded,4,written.ToUInt64(),error);
            if(failure!=null){ObserveProcessState(session,"write_failure");throw failure;}
            Identity(session);if(Word(ReadHeader(session),20)!=value)throw new IOException("输入诊断开关读回不符。");
        }
        void Disable(Session session) {
            string failure=null,state=null;
            lock(session.IoGate) {
                ObserveProcessState(session,"before_disable");
                if(session.Exited||!session.OwnsEnabled||session.Handle==IntPtr.Zero||session.DisableAttempted)return;
                // Stop/Dispose/finally may all arrive here. Never retry a failed write.
                session.DisableAttempted=true;
                try {
                    SetEnabled(session,0);session.DisableConfirmed=true;session.OwnsEnabled=false;session.DisableOutcome="readback_confirmed";
                }catch(Exception ex) {
                    if(session.DisableError==null)session.DisableError=ex.GetType().Name+": "+ex.Message;
                    AddNote(session,"disable_failure: "+session.DisableError);ObserveProcessState(session,"disable_failure");
                    if(!session.Exited){session.DisableOutcome=session.ProcessState=="running"?"unconfirmed_process_running":"unconfirmed_process_state_unknown";failure=session.DisableError;state=session.ProcessState;}
                }
            }
            if(failure!=null)Say("未能确认关闭原生输入记录（"+(state=="running"?"该次检查时进程仍运行":"进程状态未确认")+"）："+failure+"。此结果不证明永久权限故障；不会重试写入。");
        }
        static void AddNote(Session session,string note) {session.Notes.Enqueue(Utc(DateTime.UtcNow)+" "+note);while(session.Notes.Count>128)session.Notes.Dequeue();}
        static bool Stable(Session session) {
            var revision=new byte[4];
            for(int attempt=0;attempt<3;attempt++) {
                Read(session,Add(session.TraceAddress,24),revision);uint before=Word(revision,0);if((before&1)!=0)continue;
                Read(session,session.TraceAddress,session.ReadBuffer);Header(session.ReadBuffer);
                Read(session,Add(session.TraceAddress,24),revision);uint after=Word(revision,0);
                if(before==after&&(after&1)==0&&Word(session.ReadBuffer,24)==after)return true;
            }
            session.UnstableReads++;return false;
        }
        static void Drain(Session session) {
            lock(session.IoGate) {
                Identity(session);if(!Stable(session))return;Identity(session);
                ConsumeStable(session);
            }
        }
        // Pure bounded decoder; caller must already have completed the seqlock read.
        static void ConsumeStable(Session session) {
                byte[] bytes=session.ReadBuffer;uint latest=Word(bytes,28);
                session.LastReadUtc=DateTime.UtcNow;session.NativeOverwritten=Word(bytes,32);session.NativeDropped=Word(bytes,36);session.NativeCalls=Word(bytes,40);
                uint previous=session.Cursor;
                if(latest<previous) {
                    // Native u32 sequence skips zero. Old-cycle tail cannot be indexed as
                    // a continuous range after wrap; preserve a labelled discontinuity.
                    session.SequenceResets++;previous=0;AddNote(session,"native_sequence_wrapped_or_reset; previous-cycle unread rows are not quantifiable");
                }
                uint available=latest-previous;int take=(int)Math.Min((uint)Capacity,available);
                if(available>(uint)take)session.Missed+=available-(uint)take;
                uint first=take==0?0:latest-(uint)take+1;long utc=session.LastReadUtc.Ticks,elapsed=session.Clock.ElapsedMilliseconds;
                for(int i=0;i<take;i++) {
                    uint expected=first+(uint)i;int offset=HeaderBytes+(int)((expected-1)&(Capacity-1))*RowBytes;
                    if(Word(bytes,offset)!=expected){session.InvalidRows++;session.Missed++;continue;}
                    if(!session.FirstNativeTick.HasValue)session.FirstNativeTick=Word(bytes,offset+16);
                    Buffer.BlockCopy(bytes,offset,session.History,session.Next*RowBytes,RowBytes);session.SeenUtcTicks[session.Next]=utc;session.ElapsedMs[session.Next]=elapsed;
                    session.Next=(session.Next+1)%HistoryCapacity;session.Accepted++;
                    if(session.Count<HistoryCapacity)session.Count++;else session.Evicted++;
                }
                session.Cursor=latest;
        }

        object ReadAmmoSnapshot(Session session){
            // Attach can fail after OpenProcess but before module identity or
            // diagnostic ownership is established. Never read that session.
            if(!session.TraceStarted||session.BaseAddress==IntPtr.Zero)return new{Status="Unavailable",Reason="NotAttachedOrNotStarted"};
            if(session.Exited||session.Handle==IntPtr.Zero)return new{Status="Unavailable",Reason="ProcessEndedOrNoHandle"};
            try{
                Identity(session);IntPtr address=Add(session.BaseAddress,AmmoDiagnosticInfo.Rva);
                for(int attempt=0;attempt<3;attempt++){
                    var before=new byte[AmmoSnapshotDecoder.Bytes];var after=new byte[AmmoSnapshotDecoder.Bytes];
                    Read(session,address,before);AmmoSnapshotDecoder.Header(before);if((Word(before,12)&1)!=0)continue;
                    Read(session,address,after);AmmoSnapshotDecoder.Header(after);
                    if(Word(before,12)==Word(after,12)&&(Word(after,12)&1)==0&&Same(before,after))return AmmoSnapshotDecoder.Decode(after);
                }
                return new{Status="Unavailable",Reason="SnapshotUnstableAfterThreeAttempts"};
            }catch(Exception ex){return new{Status="Unavailable",Reason=ex.GetType().Name+": "+ex.Message};}
        }
        Snapshot Copy(Session session,string label) {
            lock(session.IoGate) {
                var copy=new Snapshot{Pid=session.Pid,CreationTime=session.CreationTime,AttachedUtc=session.AttachedUtc,CollectedUtc=DateTime.UtcNow,LastReadUtc=session.LastReadUtc,Label=label,
                    Count=session.Count,Accepted=session.Accepted,Evicted=session.Evicted,Missed=session.Missed,InvalidRows=session.InvalidRows,UnstableReads=session.UnstableReads,SequenceResets=session.SequenceResets,
                    InitialSequence=session.InitialSequence,LastSequence=session.Cursor,NativeOverwritten=session.NativeOverwritten,NativeDropped=session.NativeDropped,InitialDropped=session.InitialDropped,NativeCalls=session.NativeCalls,
                    FirstNativeTick=session.FirstNativeTick,ExeSha256=layout.Sha256,Rva=layout.Rva,Exited=session.Exited,DisableConfirmed=session.DisableConfirmed,Error=session.Error,DisableError=session.DisableError,CleanupError=session.CleanupError,
                    ProcessState=session.ProcessState,ProcessStateSource=session.ProcessStateSource,ProcessStateObservedUtc=session.ProcessStateObservedUtc,ProcessWaitResult=session.ProcessWaitResult,ProcessWaitError=session.ProcessWaitError,DisableOutcome=session.DisableOutcome,
                    Rows=new byte[session.Count*RowBytes],SeenUtcTicks=new long[session.Count],ElapsedMs=new long[session.Count],Notes=session.Notes.ToArray()};
                copy.AmmoSnapshot=ReadAmmoSnapshot(session);
                int oldest=(session.Next-session.Count+HistoryCapacity)%HistoryCapacity;
                for(int i=0;i<session.Count;i++){int index=(oldest+i)%HistoryCapacity;Buffer.BlockCopy(session.History,index*RowBytes,copy.Rows,i*RowBytes,RowBytes);copy.SeenUtcTicks[i]=session.SeenUtcTicks[index];copy.ElapsedMs[i]=session.ElapsedMs[index];}
                return copy;
            }
        }
        void QueueExport(Session session,string label,bool final) {
            lock(exportGate) {
                if(exports.Count>=MaximumExports){if(!final){Say("输入诊断导出队列已满；继续采样，请稍后再导出。");return;}exports.Dequeue();}
                exports.Enqueue(Copy(session,label));
                if(exportWorker==null||!exportWorker.IsAlive){exportWorker=new Thread(WriteExports){IsBackground=true,Name="BF2OE input trace export"};exportWorker.Start();}
            }
        }
        void WriteExports() {
            while(true){Snapshot snapshot;lock(exportGate){if(exports.Count==0){exportWorker=null;return;}snapshot=exports.Dequeue();}WriteExport(snapshot);}
        }
        void WriteExport(Snapshot snapshot) {
            try {
                var rows=new object[snapshot.Count];
                for(int i=0;i<rows.Length;i++){var words=new uint[RowBytes/4];for(int j=0;j<words.Length;j++)words[j]=Word(snapshot.Rows,i*RowBytes+j*4);rows[i]=new{HostReadUtc=Utc(new DateTime(snapshot.SeenUtcTicks[i],DateTimeKind.Utc)),HostElapsedMs=snapshot.ElapsedMs[i],Words=words};}
                var report=new{Schema=1,Kind="BF2OE_InputFocusTrace",Label=snapshot.Label,CollectedUtc=Utc(snapshot.CollectedUtc),SelectedExe=path,SelectedExeSha256=snapshot.ExeSha256,Pid=snapshot.Pid,
                    ProcessStartUtc=Utc(DateTime.FromFileTimeUtc(snapshot.CreationTime)),ProcessCreationFileTime=snapshot.CreationTime,AttachedUtc=Utc(snapshot.AttachedUtc),LastStableReadUtc=snapshot.LastReadUtc==DateTime.MinValue?null:Utc(snapshot.LastReadUtc),
                    Scope="Explicit opt-in; bounded rolling Host history sampled for the entire attached session. No full memory dump. No OS focus inference. Labels are user observations, not proven causes.",
                    Timing="HostReadUtc is the UTC time a stable batch was read, not native event UTC; HostElapsedMs is monotonic time since attachment. Words[4] is native clock_ms() unsigned 32-bit milliseconds; elapsed is unchecked modulo 2^32, not wall time. Native timer and sequence can wrap.",
                    Abi=new{Magic="0x31444649",Version=Version,HeaderBytes=HeaderBytes,RowBytes=RowBytes,Capacity=Capacity,Rva=snapshot.Rva},
                    WordOrder=new[]{"sequence","call","stage","reasons","nativeTickMs","ring","packet","serial","block","filters","actor","lastActor","validLow","validHigh","strafeBits","forwardBits","fireBits","jumpBits","sprintBits","aimBits","proneBits","crouchBits","aimDown","aimLatched","aimWasLatched","aimStarted","sprintDown","sprintLatched","sprintWasLatched","sprintStarted","crouchDown","crouchLatched","crouchWasLatched","crouchStarted","aimHeld","lastZoom","currentStance","requestedStance","quickMask","haveInput","rawAim","dedupMatch","aimMode","sprintMode","crouchMode","aimMs","sprintMs"},
                    Stages=new{Entry=1,Duplicate=2,Exit=3,ZoomReset=4},Reasons=new{NoPacket=1,NoActor=2,Blocked=4,ActorChanged=8,AimRunCancel=16,SprintNoMovement=32,SprintAim=64,SprintProne=128,SprintCrouch=256,SprintFire=512,JumpSuppressed=1024,QuickConflict=2048,NonHybrid=4096,ZoomChanged=8192,CrouchCancel=16384},
                    Limits=new{DrainMilliseconds=DrainMilliseconds,HostRowCapacity=HistoryCapacity,HostRawHistoryBytes=HistoryCapacity*RowBytes,RetainedRows=snapshot.Count,ExportQueueCapacity=MaximumExports},
                    Counts=new{AcceptedRows=snapshot.Accepted,HostEvictedRows=snapshot.Evicted,NativeRowsMissed=snapshot.Missed,InvalidRowSequences=snapshot.InvalidRows,UnstableSnapshotAttempts=snapshot.UnstableReads,SequenceDiscontinuities=snapshot.SequenceResets,
                        InitialSequence=snapshot.InitialSequence,LastSequence=snapshot.LastSequence,NativeOverwrittenLifetime=snapshot.NativeOverwritten,NativeDroppedAtAttach=snapshot.InitialDropped,NativeDroppedLatest=snapshot.NativeDropped,NativeDroppedDelta=unchecked(snapshot.NativeDropped-snapshot.InitialDropped),NativeCallsLifetime=snapshot.NativeCalls},
                    CounterNotes="Native overwritten is a lifetime ring overwrite count, not Host loss. dropped is an advisory concurrent-writer count and may change outside seqlock. NativeRowsMissed excludes unquantifiable previous-cycle loss at sequence wrap and records row-sequence rejection. Host evictions intentionally bound history.",
                    RetainedWindow=new{OldestHostReadUtc=snapshot.Count==0?null:Utc(new DateTime(snapshot.SeenUtcTicks[0],DateTimeKind.Utc)),NewestHostReadUtc=snapshot.Count==0?null:Utc(new DateTime(snapshot.SeenUtcTicks[snapshot.Count-1],DateTimeKind.Utc)),
                        HostReadDurationMs=snapshot.Count==0?0L:snapshot.ElapsedMs[snapshot.Count-1]-snapshot.ElapsedMs[0],
                        OldestNativeTickMs=snapshot.Count==0?(uint?)null:Word(snapshot.Rows,16),NewestNativeTickMs=snapshot.Count==0?(uint?)null:Word(snapshot.Rows,(snapshot.Count-1)*RowBytes+16),
                        NativeDurationModuloMs=snapshot.Count==0?(uint?)null:unchecked(Word(snapshot.Rows,(snapshot.Count-1)*RowBytes+16)-Word(snapshot.Rows,16)),
                        Note="Retention duration varies with event rate; UTC endpoints are batch-read times. Native modulo duration is ambiguous across full timer cycles or discontinuities. Export a fault marker promptly, then a recovery marker after Alt-Tab."},
                    FirstNativeTickMs=snapshot.FirstNativeTick,ProcessExited=snapshot.Exited,ProcessState=snapshot.ProcessState,
                    ProcessStateObservation=new{Utc=snapshot.ProcessStateObservedUtc==DateTime.MinValue?null:Utc(snapshot.ProcessStateObservedUtc),Source=snapshot.ProcessStateSource,WaitResult=snapshot.ProcessWaitResult,Win32Error=snapshot.ProcessWaitError},
                    DisableOutcome=snapshot.DisableOutcome,DisabledReadbackConfirmed=snapshot.DisableConfirmed,Error=snapshot.Error,DisableError=snapshot.DisableError,CleanupError=snapshot.CleanupError,
                    ErrorInterpretation="ProcessExited is confirmed only by the pinned kernel process handle becoming signaled. An operation failure during termination is retained as evidence, not proof of a permanent permission problem or the cause of game failure. Disable is not applicable after confirmed process termination.",
                    AmmoSnapshot=snapshot.AmmoSnapshot,Notes=snapshot.Notes,Rows=rows};
                var serializer=new JavaScriptSerializer{MaxJsonLength=24*1024*1024};string body=serializer.Serialize(report);
                string file=Path.Combine(directory,"pid"+snapshot.Pid+"-"+Interlocked.Increment(ref number).ToString("D4",CultureInfo.InvariantCulture)+"-input.json");
                File.WriteAllText(file,body,new UTF8Encoding(false));Say("输入诊断已导出："+file);var callback=ReportReady;if(callback!=null)try{callback(file);}catch{}
            }catch(Exception ex){Say("输入诊断导出失败："+ex.Message);}
        }
        void Release(Session session) {
            lock(session.IoGate) {
                if(session.Handle!=IntPtr.Zero){CloseHandle(session.Handle);session.Handle=IntPtr.Zero;}
                // The worker acquires and releases the named mutex on the same thread.
                if(session.TraceLease!=null){if(session.LeaseOwned){session.TraceLease.ReleaseMutex();session.LeaseOwned=false;}session.TraceLease.Dispose();session.TraceLease=null;}
            }
            lock(gate){if(active==session)active=null;}
        }
        void Run() {
            Session current=null;long nextFind=0;var searchClock=Stopwatch.StartNew();
            try {
                Say("输入诊断已开启；等待所选 EXE。每100毫秒排空原生环，保留最近16384行。");
                while(!stop.WaitOne(0)) {
                    if(current==null&&searchClock.ElapsedMilliseconds>=nextFind) {
                        nextFind=searchClock.ElapsedMilliseconds+1000;Session candidate=Find();
                        if(candidate!=null){current=candidate;lock(gate)active=current;if(stop.WaitOne(0))break;Attach(current);Say("正在记录输入状态，PID "+current.Pid+"；可导出故障与恢复标记。");}
                    }
                    if(current!=null) {
                        ObserveProcessState(current,"poll");
                        if(current.Exited){QueueExport(current,"process_exited_last_host_history",true);Release(current);current=null;Say("游戏已退出；最后一次主机历史已排队导出，等待下一次启动。");}
                        else if(current.ProcessState=="running")Drain(current);
                        else throw new IOException("无法确认固定进程句柄状态；未继续读取输入环。");
                    }
                    string label=null;lock(gate){if(requests.Count>0)label=requests.Dequeue();}
                    if(label!=null){if(current!=null)QueueExport(current,label,false);else Say("尚未附加到所选游戏，未导出输入历史。");}
                    stop.WaitOne(DrainMilliseconds);
                }
            }catch(Exception ex) {
                bool cancelled=RequestedCancellation(ex,stop.WaitOne(0));
                if(current!=null){lock(current.IoGate){if(cancelled)AddNote(current,"requested_stop_during_attach");else RecordFailure(current,ex,"monitor_failure",false);ObserveProcessState(current,cancelled?"requested_stop":"monitor_failure");}}
                Say(cancelled?"输入诊断已按请求停止。":current!=null&&current.Exited?"已确认游戏进程结束；结束期间的读取错误已保留，关闭原生记录不再适用。":"输入诊断停止："+ex.Message);
            }
            finally {
                if(current!=null) {
                    Disable(current);
                    try {
                        ObserveProcessState(current,"before_final_drain");
                        if(current.TraceStarted&&current.DisableConfirmed&&current.ProcessState=="running")Drain(current);
                    }catch(Exception ex){lock(current.IoGate){RecordFailure(current,ex,"final_drain_failure",true);ObserveProcessState(current,"final_drain_failure");}}
                    ObserveProcessState(current,"before_final_export");
                    try{QueueExport(current,FinalLabel(current),true);}catch(Exception ex){Say("输入诊断停止导出失败："+ex.Message);}finally{Release(current);}
                }
                lock(gate){if(disposed)CloseStop();}
                Say("输入诊断采样已停止。停止开关失败会单独报告；已排队的导出仍在完成。");
            }
        }
    }
}
