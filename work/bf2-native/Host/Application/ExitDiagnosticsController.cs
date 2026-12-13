using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Diagnostics.Eventing.Reader;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;
using System.Xml;

namespace BF2Patcher {
    // External, read-only observer. Window changes never imply a Quit request.
    public sealed class ExitDiagnosticsController : IDisposable {
        public sealed class Sample {
            public string Utc, Error;
            public long ElapsedMs, CpuMs, WorkingSet, PrivateBytes, Handles, Threads;
            public ulong ReadBytes, WriteBytes, OtherBytes;
            public bool IoAvailable, Foreground;
        }
        sealed class Session : IDisposable {
            public Process Process; public IntPtr WaitHandle; public int Pid; public DateTime Started, Attached, Ended,ObservedExit;
            public DateTime? RawExit; public bool ExitTimeValid; public string ExitTimeError,ExitCodeError,WaitError;
            public string MarkedUtc, ModulesError,ModulesCapturedUtc; public bool ModulesLimitReached; public int? ExitCode;
            public bool ModulesRead, EndedKnown;
            public readonly Queue<Sample> Samples=new Queue<Sample>();
            public readonly List<object> Modules=new List<object>();
            public readonly Stopwatch Clock=Stopwatch.StartNew();
            public void Dispose(){if(WaitHandle!=IntPtr.Zero){CloseHandle(WaitHandle);WaitHandle=IntPtr.Zero;}Process.Dispose();}
        }
        const uint WaitObject0=0,WaitTimeout=258,WaitFailed=0xffffffff;
        [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
        [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
        [DllImport("kernel32.dll",SetLastError=true)] static extern uint WaitForSingleObject(IntPtr handle,uint milliseconds);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetProcessTimes(IntPtr handle,out long creation,out long exit,out long kernel,out long user);
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetExitCodeProcess(IntPtr handle,out uint code);
        internal static bool CompletionSignaled(uint waitResult){return waitResult==WaitObject0;}
        internal static bool ValidExitTime(DateTime started,DateTime observed,DateTime? raw){return raw.HasValue&&raw.Value>=started&&raw.Value<=observed.AddSeconds(1);}
        internal static DateTime EffectiveExitTime(DateTime started,DateTime observed,DateTime? raw){return ValidExitTime(started,observed,raw)?raw.Value:observed;}
        internal static DateTime EventWindowEnd(DateTime started,DateTime observed){return (observed<started?started:observed).AddSeconds(15);}
        sealed class EventQueryInfo {
            public bool Queried,Cancelled,RecordLimitReached,CharacterLimitReached,WindowAdjusted;
            public string StartUtc,EndUtc,Error; public int Scanned,Matched,OversizedSkipped;
        }
        [StructLayout(LayoutKind.Sequential)] struct IoCounters {public ulong ReadOperations,WriteOperations,OtherOperations,ReadBytes,WriteBytes,OtherBytes;}
        [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetProcessIoCounters(IntPtr handle,out IoCounters counters);
        [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out uint pid);
        readonly string path, directory;
        readonly object gate=new object();
        readonly ManualResetEvent stop=new ManualResetEvent(false);
        Thread worker; bool disposed,stopDisposed,identityWarning; int number,tokenCounter,activeToken,exportToken,markToken; DateTime markTime;
        public event Action<string> Status;
        public event Action<string> ReportReady;
        public string LogDirectory {get{return directory;}}
        public bool IsRunning {get{lock(gate)return worker!=null&&worker.IsAlive;}}
        public ExitDiagnosticsController(string exePath,string outputRoot) {
            path=Path.GetFullPath(exePath);
            if(!File.Exists(path))throw new FileNotFoundException("游戏 EXE 不存在。",path);
            directory=Path.Combine(Path.GetFullPath(outputRoot),"exit-"+DateTime.UtcNow.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,8));
        }
        public void Start(){lock(gate){if(disposed)throw new ObjectDisposedException("ExitDiagnosticsController");if(worker!=null&&worker.IsAlive)return;Directory.CreateDirectory(directory);stop.Reset();worker=new Thread(Run){IsBackground=true,Name="BF2OE exit diagnostics"};worker.Start();}}
        public void Stop(){lock(gate){if(!disposed)stop.Set();}}
        internal void WaitForStop(){
            Thread ending;
            lock(gate){ending=worker;}
            if(ending!=null&&ending!=Thread.CurrentThread)ending.Join();
        }
        public void MarkExit(){int token;lock(gate){if(disposed)return;token=markToken=activeToken;markTime=DateTime.UtcNow;}if(token==0)Say("没有运行中的目标，未记录退出标记。");}
        public void ExportNow(){int token;lock(gate){if(disposed)return;token=exportToken=activeToken;}if(token==0)Say("尚无已识别的游戏会话可导出。");}
        public void Dispose(){Thread ending;lock(gate){if(disposed)return;disposed=true;stop.Set();ending=worker;}if(ending!=null&&ending!=Thread.CurrentThread)ending.Join(1500);lock(gate){if(ending==null||!ending.IsAlive)CloseStop();}}
        void CloseStop(){if(!stopDisposed){stopDisposed=true;stop.Dispose();}}
        void Say(string text){var callback=Status;if(callback!=null)try{callback(text);}catch{} }
        static string Utc(DateTime value){return value.ToUniversalTime().ToString("o",CultureInfo.InvariantCulture);}
        Session Find(){
            Session found=null;int count=0;
            foreach(var p in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(path))){bool keep=false;try{
                if(p.HasExited||!TargetPath.Same(TargetPath.Resolve(p.MainModule.FileName),TargetPath.Resolve(path)))continue;
                ++count;if(found==null){
                    IntPtr pinned=p.Handle;DateTime started=p.StartTime.ToUniversalTime();
                    // Explicit SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION; retained until confirmed completion/Stop.
                    IntPtr waiting=OpenProcess(0x00101000,false,p.Id);
                    if(waiting==IntPtr.Zero)throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                    try{long creation,exit,kernel,user;if(!GetProcessTimes(waiting,out creation,out exit,out kernel,out user))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
                        if(creation!=started.ToFileTimeUtc())throw new InvalidOperationException("进程身份在附加时发生变化。");
                        found=new Session{Process=p,WaitHandle=waiting,Pid=p.Id,Started=started,Attached=DateTime.UtcNow};keep=true;
                    }finally{if(!keep)CloseHandle(waiting);}
                }
            }catch(Exception ex){if(!identityWarning){identityWarning=true;Say("无法核验同名进程身份："+ex.Message+"；不会猜测目标。");}}finally{if(!keep)p.Dispose();}}
            if(count>1){if(found!=null)found.Dispose();Say("发现多个同路径游戏进程，暂不选择；请保留一个游戏实例。");return null;}return found;
        }
        void ReadModules(Session s){
            s.ModulesRead=true;s.ModulesCapturedUtc=Utc(DateTime.UtcNow);
            try{foreach(ProcessModule m in s.Process.Modules){if(s.Modules.Count>=256){s.ModulesLimitReached=true;break;}s.Modules.Add(new{Path=m.FileName,Base="0x"+unchecked((ulong)m.BaseAddress.ToInt64()).ToString("X"),Bytes=m.ModuleMemorySize});}}
            catch(Exception ex){s.ModulesError=ex.GetType().Name+": "+ex.Message;}
        }
        void Tick(Session s){
            var row=new Sample{Utc=Utc(DateTime.UtcNow),ElapsedMs=s.Clock.ElapsedMilliseconds};
            try{s.Process.Refresh();row.CpuMs=(long)s.Process.TotalProcessorTime.TotalMilliseconds;row.WorkingSet=s.Process.WorkingSet64;row.PrivateBytes=s.Process.PrivateMemorySize64;row.Handles=s.Process.HandleCount;row.Threads=s.Process.Threads.Count;IoCounters io;row.IoAvailable=GetProcessIoCounters(s.Process.Handle,out io);if(row.IoAvailable){row.ReadBytes=io.ReadBytes;row.WriteBytes=io.WriteBytes;row.OtherBytes=io.OtherBytes;}uint pid;GetWindowThreadProcessId(GetForegroundWindow(),out pid);row.Foreground=pid==(uint)s.Pid;}
            catch(Exception ex){row.Error=ex.GetType().Name+": "+ex.Message;}
            s.Samples.Enqueue(row);while(s.Samples.Count>120||(s.Samples.Count>0&&row.ElapsedMs-s.Samples.Peek().ElapsedMs>120000))s.Samples.Dequeue();
        }
        bool Completed(Session s){
            uint result=WaitForSingleObject(s.WaitHandle,0);
            if(CompletionSignaled(result))return true;
            if(result!=WaitTimeout){string error=result==WaitFailed?"WaitForSingleObject error="+Marshal.GetLastWin32Error():"Unexpected wait result="+result;
                if(s.WaitError!=error){s.WaitError=error;Say("无法确认游戏退出完成："+error+"；继续保留会话，不推断退出。");}}
            return false;
        }
        static void CaptureExit(Session s){
            s.EndedKnown=true;s.ObservedExit=DateTime.UtcNow;
            long creation,exit,kernel,user;
            if(GetProcessTimes(s.WaitHandle,out creation,out exit,out kernel,out user)){
                try{s.RawExit=DateTime.FromFileTimeUtc(exit);}catch(Exception ex){s.ExitTimeError=ex.Message;}
            }else s.ExitTimeError="GetProcessTimes error="+Marshal.GetLastWin32Error();
            s.ExitTimeValid=ValidExitTime(s.Started,s.ObservedExit,s.RawExit);
            if(!s.ExitTimeValid&&s.ExitTimeError==null)s.ExitTimeError="Raw exit time outside process-start/observed-exit bounds";
            s.Ended=EffectiveExitTime(s.Started,s.ObservedExit,s.RawExit);
            uint code;if(GetExitCodeProcess(s.WaitHandle,out code))s.ExitCode=unchecked((int)code);else s.ExitCodeError="GetExitCodeProcess error="+Marshal.GetLastWin32Error();
        }
        void Run(){Session current=null,pending=null;DateTime evidenceDue=DateTime.MinValue;var cadence=Stopwatch.StartNew();long nextTick=0;try{
            Say("退出诊断已开启：整场每秒采样，保留最近120条；关闭修改器即停止。");
            while(!stop.WaitOne(0)){
                if(current==null){current=Find();if(current!=null){lock(gate){activeToken=++tokenCounter;}Say("正在记录 PID "+current.Pid+"；退出意图仅由手动标记确认。");}}
                int requestedMark,requestedExport,token;DateTime requestedTime;
                lock(gate){requestedMark=markToken;markToken=0;requestedExport=exportToken;exportToken=0;requestedTime=markTime;token=activeToken;}
                if(requestedMark!=0){if(current!=null&&requestedMark==token){current.MarkedUtc=Utc(requestedTime);Say("已记录用户退出标记；不会代替游戏执行退出。");}else Say("目标会话已结束或改变，退出标记未转移到新实例。");}
                if(requestedExport!=0){if(current!=null&&requestedExport==token)Export(current,"manual_snapshot");else Say("目标会话已结束或改变，导出请求未转移到新实例。");}
                if(current!=null){
                    if(!current.EndedKnown){
                        if(Completed(current)){lock(gate){activeToken=0;}CaptureExit(current);current.Dispose();Export(current,"process_exited");Say("游戏进程已结束；等待10秒补充系统事件。退出码不代表延迟原因。");if(pending!=null){Export(pending,"post_exit_events_early_next_exit");pending.Dispose();}pending=current;current=null;evidenceDue=DateTime.UtcNow.AddSeconds(10);}
                        else{Tick(current);if(!current.ModulesRead&&current.Clock.ElapsedMilliseconds>=3000)ReadModules(current);}
                    }
                }
                if(pending!=null&&DateTime.UtcNow>=evidenceDue){Export(pending,"post_exit_events");pending.Dispose();pending=null;}
                nextTick+=1000;if(nextTick<=cadence.ElapsedMilliseconds)nextTick=cadence.ElapsedMilliseconds+1000;stop.WaitOne((int)Math.Max(0,nextTick-cadence.ElapsedMilliseconds));
            }
        }catch(Exception ex){Say("退出诊断停止："+ex.Message);}finally{lock(gate){activeToken=0;markToken=exportToken=0;}if(current!=null){current.Dispose();try{Export(current,"monitor_stopped",false);}catch{}}if(pending!=null){pending.Dispose();try{Export(pending,"monitor_stopped_post_exit",false);}catch{}}Say("退出诊断已停止；不会继续监测关闭后的游戏。");lock(gate){if(disposed)CloseStop();}}}
        static string Tail(string file){
            using(var stream=new FileStream(file,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete)){
                int count=(int)Math.Min(65536,stream.Length);stream.Seek(-count,SeekOrigin.End);byte[] bytes=new byte[count];int read=0,n;while(read<count&&(n=stream.Read(bytes,read,count-read))>0)read+=n;return Encoding.UTF8.GetString(bytes,0,read);
            }
        }
        List<object> Logs(){var result=new List<object>();string root=Path.GetDirectoryName(path);foreach(string relative in new[]{"ReShade.log","BF2OE/logs/BF2OE.LensMVP.log","BF2OE/logs/BF2OE.MissingTexture.log"}){
            if(stop.WaitOne(0))break;string file=Path.Combine(root,relative);try{if(File.Exists(file))result.Add(new{Path=relative,LastWriteUtc=Utc(File.GetLastWriteTimeUtc(file)),TailUtf8=Tail(file),Scope="last 64 KiB; may include older sessions"});}catch(Exception ex){result.Add(new{Path=relative,Error=ex.Message});}}
            return result;
        }
        static string Data(XmlDocument xml,string name){var node=xml.SelectSingleNode("//*[local-name()='Data'][@Name='"+name+"']");return node==null?null:node.InnerText;}
        static bool Number(string text,ulong expected){if(String.IsNullOrEmpty(text))return false;ulong value;bool hex=text.StartsWith("0x",StringComparison.OrdinalIgnoreCase);return UInt64.TryParse(hex?text.Substring(2):text,hex?NumberStyles.HexNumber:NumberStyles.Integer,CultureInfo.InvariantCulture,out value)&&value==expected;}
        List<object> Events(Session s,out EventQueryInfo info){var result=new List<object>();info=new EventQueryInfo();int remaining=262144;try{
            DateTime anchor=s.EndedKnown?s.ObservedExit:DateTime.UtcNow;
            DateTime until=EventWindowEnd(s.Started,anchor);info.StartUtc=Utc(s.Started);info.EndUtc=Utc(until);info.WindowAdjusted=anchor<s.Started;info.Queried=true;
            string query="*[System[(EventID=1000 or EventID=1001) and TimeCreated[@SystemTime >= '"+s.Started.ToString("yyyy-MM-ddTHH:mm:ss.fffZ",CultureInfo.InvariantCulture)+"' and @SystemTime <= '"+until.ToString("yyyy-MM-ddTHH:mm:ss.fffZ",CultureInfo.InvariantCulture)+"']]]";
            var q=new EventLogQuery("Application",PathType.LogName,query){ReverseDirection=true};
            using(var reader=new EventLogReader(q)){for(int i=0;i<64&&!stop.WaitOne(0);++i){using(var ev=reader.ReadEvent(TimeSpan.FromMilliseconds(100))){if(ev==null)break;++info.Scanned;string raw=ev.ToXml();if(raw.Length>65536){++info.OversizedSkipped;continue;}var xml=new XmlDocument();xml.XmlResolver=null;xml.LoadXml(raw);
                string image=Data(xml,"AppPath"),pid=Data(xml,"ProcessId"),created=Data(xml,"ProcessCreationTime");
                bool exact=ev.Id==1000&&String.Equals(image,path,StringComparison.OrdinalIgnoreCase)&&Number(pid,(ulong)s.Pid)&&Number(created,(ulong)s.Started.ToFileTimeUtc());
                // WER 1001 often lacks PID/start identity. Preserve only an explicitly labelled candidate.
                bool candidate=ev.Id==1001&&raw.IndexOf(Path.GetFileName(path),StringComparison.OrdinalIgnoreCase)>=0;
                bool partial=ev.Id==1000&&String.Equals(image,path,StringComparison.OrdinalIgnoreCase)&&Number(pid,(ulong)s.Pid)&&String.IsNullOrEmpty(created);
                if(exact||candidate||partial){if(raw.Length>remaining){info.CharacterLimitReached=true;result.Add(new{Truncated="event XML budget reached (256 KiB characters)"});break;}remaining-=raw.Length;++info.Matched;result.Add(new{Id=ev.Id,Utc=ev.TimeCreated.HasValue?Utc(ev.TimeCreated.Value):null,Correlation=exact?"path_pid_creation_match":partial?"path_pid_time_window_only":"WER_name_time_window_candidate_not_confirmed",Xml=raw});}
            }}}
            info.RecordLimitReached=info.Scanned>=64;info.Cancelled=stop.WaitOne(0);
        }catch(Exception ex){info.Error=ex.GetType().Name+": "+ex.Message;result.Add(new{Error=info.Error});}return result;}
        void Export(Session s,string reason,bool evidence=true){try{
            var logs=evidence&&!stop.WaitOne(0)?Logs():new List<object>();
            EventQueryInfo query=new EventQueryInfo();var events=evidence&&!stop.WaitOne(0)?Events(s,out query):new List<object>();
            var report=new{Schema=2,Reason=reason,CollectedUtc=Utc(DateTime.UtcNow),Exe=path,Pid=s.Pid,ProcessStartUtc=Utc(s.Started),AttachedUtc=Utc(s.Attached),UserExitMarkerUtc=s.MarkedUtc,ExitIntentKnown=s.MarkedUtc!=null,Ended=s.EndedKnown,ExitUtc=s.EndedKnown?Utc(s.Ended):null,ExitUtcRaw=s.RawExit.HasValue?Utc(s.RawExit.Value):null,ObservedExitUtc=s.EndedKnown?Utc(s.ObservedExit):null,ExitTimeValid=s.ExitTimeValid,ExitTimeSource=!s.EndedKnown?"not_exited":s.ExitTimeValid?"native_process_time":"observed_completion_fallback",ExitTimeError=s.ExitTimeError,CompletionEvidence=s.EndedKnown?"kernel_process_handle_signaled":null,ExitWaitError=s.WaitError,ExitCode=s.ExitCode,ExitCodeError=s.ExitCodeError,Notes="External read-only samples, not a root-cause diagnosis. Foreground changes do not prove Quit. Sampling target is 1 Hz; synchronous diagnostic export or OS queries may create observable gaps. No dump, injection, input, or termination. Application event scan limited to newest 64 matching IDs; absent evidence is not proof of no fault.",Samples=s.Samples.ToArray(),Modules=s.Modules.ToArray(),ModulesError=s.ModulesError,ModulesCapturedUtc=s.ModulesCapturedUtc,ModulesLimitReached=s.ModulesLimitReached,LogTails=logs,Events=events,EventQuery=query,EvidenceSkippedOnStop=!evidence};
            string output=Path.Combine(directory,"pid"+s.Pid+"-"+(++number).ToString("D4")+"-"+reason+".json");var serializer=new JavaScriptSerializer{MaxJsonLength=4*1024*1024};string body=serializer.Serialize(report);File.WriteAllText(output,body,new UTF8Encoding(false));Say("退出诊断已导出："+output);var callback=ReportReady;if(callback!=null)try{callback(output);}catch{}
        }catch(Exception ex){Say("退出诊断导出失败："+ex.Message);}}
    }
}
