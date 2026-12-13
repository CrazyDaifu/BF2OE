using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    public sealed class FullscreenErrorNotice {
        public string Title,Body,ReportPath,Kind;
        public int ProcessId;
        public long OriginalDialogHandle;
    }
    public static class FullscreenErrorPolicy {
        public static BF2DialogSnapshot.WindowInfo SelectGameWindow(BF2DialogSnapshot.WindowInfo[] windows) {
            if(windows==null) return null;
            // Rendering drivers create large hidden dummy windows. They are not the game surface.
            var candidates=windows.Where(x=>x!=null&&x.Visible&&!x.DialogClass&&x.Owner=="0x0"&&
                (x.ExtendedStyle&0x80)==0&&x.Width>=320&&x.Height>=200);
            return candidates.OrderByDescending(x=>
                (x.Class??"").StartsWith("BF2 (",StringComparison.OrdinalIgnoreCase)||
                (x.Title??"").StartsWith("BF2 (",StringComparison.OrdinalIgnoreCase))
                .ThenByDescending(x=>(long)x.Width*x.Height).FirstOrDefault();
        }
        public static string Recognize(BF2DialogSnapshot.WindowInfo window) {
            if(window==null || !window.DialogClass || !window.Visible || window.Minimized) return null;
            if(String.Equals(window.Title,"BF2 Error",StringComparison.OrdinalIgnoreCase)) return "bf2-error-dialog";
            if(String.Equals(window.Title,"Microsoft Visual C++ Runtime Library",StringComparison.OrdinalIgnoreCase)) return "runtime-error-dialog";
            string text=String.Join("\n",(window.Controls??new BF2DialogSnapshot.ControlInfo[0]).Where(x=>!x.TextTimedOut).Select(x=>x.Text??""));
            bool effectTitle=(window.Title??"").EndsWith(".fx",StringComparison.OrdinalIgnoreCase)||(window.Title??"").EndsWith(".cfx",StringComparison.OrdinalIgnoreCase);
            bool compilerError=text.IndexOf("error X",StringComparison.OrdinalIgnoreCase)>=0 || text.IndexOf("ID3DXEffectCompiler",StringComparison.OrdinalIgnoreCase)>=0;
            if(effectTitle && compilerError) return "effect-compiler-error-dialog";
            return null;
        }
        public static string ExitKind(int code,bool alreadyReported) {
            if(alreadyReported || code==0) return null;
            switch(unchecked((uint)code)) {
                case 0xC0000005: case 0xC000001D: case 0xC0000094: case 0xC0000096:
                case 0xC00000FD: case 0xC0000374: case 0xC0000409: case 0x80000003: case 0xE06D7363:
                    return "exception-code-exit";
                default: return "unclassified-nonzero-exit";
            }
        }
    }
    public sealed class FullscreenErrorController : IDisposable {
        sealed class Session : IDisposable {
            public Process Process; public int Pid; public long Started; public bool Reported;
            public HashSet<string> Seen=new HashSet<string>();
            public void Dispose(){Process.Dispose();}
        }
        public sealed class ActionResult {
            public string GameWindow,DialogWindow,Owner; public bool MinimizeIssued,Minimized,DialogShowIssued,ForegroundAccepted;
            public string Note;
        }
        readonly string exePath,logDirectory;
        readonly ManualResetEvent stop=new ManualResetEvent(false);
        readonly object gate=new object(),logGate=new object();
        readonly TaskCompletionSource<bool> closeCompletion=new TaskCompletionSource<bool>();
        Thread worker; bool disposed; int reportNumber;
        public event Action<string> Status;
        public event Action<FullscreenErrorNotice> Notice;
        public string TargetPath {get{return exePath;}}
        public string LogDirectory {get{return logDirectory;}}
        public bool IsRunning {get{lock(gate)return worker!=null;}}
        [DllImport("user32.dll")] static extern bool IsWindow(IntPtr hwnd);
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hwnd,out uint pid);
        [DllImport("user32.dll")] static extern bool IsIconic(IntPtr hwnd);
        [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr hwnd,int command);
        [DllImport("user32.dll")] static extern bool ShowWindowAsync(IntPtr hwnd,int command);
        [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr hwnd);
        [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr hwnd,IntPtr insert,int x,int y,int w,int h,uint flags);
        public FullscreenErrorController(string path,string outputRoot) {
            if(String.IsNullOrWhiteSpace(path))throw new ArgumentException("请先选择实际游戏 EXE。");
            exePath=Path.GetFullPath(path);
            if(!File.Exists(exePath))throw new FileNotFoundException("目标 EXE 不存在。",exePath);
            logDirectory=Path.Combine(Path.GetFullPath(outputRoot),DateTime.Now.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,8));
        }
        public void Start() {
            lock(gate) {
                if(disposed)throw new ObjectDisposedException("FullscreenErrorController");
                if(worker!=null)return;
                Directory.CreateDirectory(logDirectory);stop.Reset();
                Record("monitor_start",new {Exe=exePath,GameFilesModified=false,DialogActions="recognized errors only"});
                worker=new Thread(Run){IsBackground=true,Name="BF2OE fullscreen error monitor"};
                try{worker.Start();}
                catch{worker=null;throw;}
            }
        }
        public void Stop(){lock(gate){if(!disposed&&worker!=null)stop.Set();}}
        // A live worker keeps its wait handle through session cleanup and the final log write.
        internal Task CloseAsync(){
            bool complete=false;
            lock(gate){
                if(!disposed){
                    disposed=true;
                    if(worker==null){stop.Dispose();complete=true;}
                    else stop.Set();
                }
            }
            if(complete)closeCompletion.TrySetResult(true);
            return closeCompletion.Task;
        }
        public void Dispose(){CloseAsync();}
        void Say(string text){var callback=Status;if(callback!=null)callback(text);}
        void Record(string kind,object data) {
            var row=new {Utc=DateTime.UtcNow.ToString("o"),Kind=kind,Data=data};
            lock(logGate)File.AppendAllText(Path.Combine(logDirectory,"events.jsonl"),new JavaScriptSerializer().Serialize(row)+"\r\n",new UTF8Encoding(false));
        }
        static IntPtr Handle(string value){return new IntPtr(Int64.Parse(value.Substring(2),NumberStyles.HexNumber,CultureInfo.InvariantCulture));}
        bool Current(Session s) {
            if(s.Process.HasExited)return false;
            return s.Process.StartTime.ToUniversalTime().Ticks==s.Started && String.Equals(Path.GetFullPath(s.Process.MainModule.FileName),exePath,StringComparison.OrdinalIgnoreCase);
        }
        static bool Belongs(IntPtr hwnd,int pid){uint owner;return hwnd!=IntPtr.Zero&&IsWindow(hwnd)&&GetWindowThreadProcessId(hwnd,out owner)!=0&&owner==(uint)pid;}
        void Run() {
            var sessions=new Dictionary<string,Session>();bool waiting=true;
            try {
                Say("正在监视；等待所选 EXE 的游戏进程。保持修改器运行。");
                while(!stop.WaitOne(0)) {
                    foreach(var process in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(exePath))) {
                        bool keep=false;
                        try {
                            if(process.HasExited||!String.Equals(Path.GetFullPath(process.MainModule.FileName),exePath,StringComparison.OrdinalIgnoreCase))continue;
                            long started=process.StartTime.ToUniversalTime().Ticks;string key=process.Id+":"+started;
                            if(sessions.ContainsKey(key))continue;
                            IntPtr pinned=process.Handle;
                            var session=new Session{Process=process,Pid=process.Id,Started=started};sessions.Add(key,session);keep=true;
                            Record("process_observed",new {Pid=session.Pid,StartTicks=started,Exe=exePath});Say("正在监视 PID "+session.Pid+"；发现已识别错误时自动让出画面。");waiting=false;
                        } catch(Exception ex) {Record("process_identity_failed",new {Pid=process.Id,Error=ex.Message});Say("读取进程身份失败："+ex.Message);}
                        finally{if(!keep)process.Dispose();}
                    }
                    foreach(var item in sessions.ToArray()) {
                        Session s=item.Value;
                        if(s.Process.HasExited) {
                            int exit=s.Process.ExitCode;string kind=FullscreenErrorPolicy.ExitKind(exit,s.Reported);
                            Record("process_exit",new {Pid=s.Pid,StartTicks=s.Started,ExitCode="0x"+unchecked((uint)exit).ToString("X8"),Classification=kind??"no new error report"});
                            if(kind!=null)Publish(s,null,kind,"游戏退出信息","游戏进程已退出，退出码：0x"+unchecked((uint)exit).ToString("X8")+"。\r\n"+(kind=="exception-code-exit"?"该值符合常见 Windows 异常码；具体故障模块仍需日志或转储确认。":"尚未确认退出原因；非零退出码本身不证明崩溃。"),null);
                            s.Dispose();sessions.Remove(item.Key);continue;
                        }
                        if(!Current(s))throw new InvalidOperationException("游戏进程身份发生变化，已停止监视。");
                        var windows=BF2DialogSnapshot.Capture((uint)s.Pid);
                        foreach(var dialog in windows.Where(x=>FullscreenErrorPolicy.Recognize(x)!=null)) {
                            string content=String.Join("\r\n",dialog.Controls.Where(x=>x.Class!="Button").Select(x=>x.TextTimedOut?"[该控件读取超时]":(x.Text??"")+(x.TextTruncated?"\r\n[正文可能已截断，已保留前32767字符]":"")));
                            string key=dialog.Handle+"|"+dialog.Title+"|"+content;
                            if(s.Seen.Contains(key))continue;
                            IntPtr error=Handle(dialog.Handle);if(!Belongs(error,s.Pid)||!Current(s))continue;
                            // Preserve evidence before any change to window visibility.
                            Record("error_dialog_observed",new {Pid=s.Pid,StartTicks=s.Started,Dialog=dialog,Windows=windows});
                            s.Seen.Add(key);s.Reported=true;
                            var action=Expose(s,dialog,windows);
                            Publish(s,dialog,FullscreenErrorPolicy.Recognize(dialog),dialog.Title,String.IsNullOrWhiteSpace(content)?"原生错误窗口已识别，但正文尚未取得。原窗口按钮仍由游戏处理。":content,action);
                        }
                    }
                    if(sessions.Count==0&&!waiting){Say("游戏已退出；继续等待下一次启动。监视仍开启。");waiting=true;}
                    stop.WaitOne(500);
                }
            } catch(Exception ex) {
                try { Record("monitor_failed",new {Error=ex.ToString()}); }
                catch(Exception logError) { Say("错误记录写入失败："+logError.Message); }
                Say("监视停止："+ex.Message);
            }
            finally {
                try {
                    foreach(var s in sessions.Values)s.Dispose();
                    try { Record("monitor_stop",new {Stopped=true}); }
                    catch(Exception logError) { Say("停止记录写入失败："+logError.Message); }
                    Say("监视已停止。");
                }
                finally {
                    bool complete;
                    lock(gate){
                        worker=null;
                        complete=disposed;
                        if(complete)stop.Dispose();
                    }
                    if(complete)closeCompletion.TrySetResult(true);
                }
            }
        }
        ActionResult Expose(Session s,BF2DialogSnapshot.WindowInfo dialog,BF2DialogSnapshot.WindowInfo[] windows) {
            var result=new ActionResult{DialogWindow=dialog.Handle,Owner=dialog.Owner};
            var game=FullscreenErrorPolicy.SelectGameWindow(windows);
            if(game!=null) {
                IntPtr hwnd=Handle(game.Handle);result.GameWindow=game.Handle;
                if(Belongs(hwnd,s.Pid)&&Current(s)) {
                    result.MinimizeIssued=true;ShowWindow(hwnd,11); // Cross-thread force-minimize; no termination or D3D reset.
                    for(int i=0;i<10&&!IsIconic(hwnd)&&!stop.WaitOne(50);i++){}
                    result.Minimized=Belongs(hwnd,s.Pid)&&IsIconic(hwnd);
                }
            }
            IntPtr original=Handle(dialog.Handle);
            if(Belongs(original,s.Pid)&&Current(s)&&dialog.Owner=="0x0") {
                result.DialogShowIssued=ShowWindowAsync(original,5);
                // Native dialog remains intact. No button messages or owner changes.
                SetWindowPos(original,new IntPtr(-1),0,0,0,0,0x1|0x2|0x10|0x4000);
                result.ForegroundAccepted=SetForegroundWindow(original);
            }
            result.Note=dialog.Owner=="0x0"?"原错误框无owner；尝试显示原框，同时提供独立错误资料窗。":"原框有owner；最小化可能隐藏原框，独立资料窗显示事先保存的正文。";
            Record("error_window_action",new {Pid=s.Pid,Result=result});return result;
        }
        void Publish(Session s,BF2DialogSnapshot.WindowInfo dialog,string kind,string title,string body,ActionResult action) {
            string path=Path.Combine(logDirectory,"error-"+(++reportNumber).ToString("D3")+".json");
            File.WriteAllText(path,new JavaScriptSerializer().Serialize(new {Utc=DateTime.UtcNow.ToString("o"),Exe=exePath,Pid=s.Pid,StartTicks=s.Started,Kind=kind,Title=title,Body=body,Dialog=dialog,Action=action}),new UTF8Encoding(false));
            string note=action==null?"": "\r\n\r\n游戏最小化确认："+action.Minimized+"\r\n"+action.Note;
            var callback=Notice;if(callback!=null)callback(new FullscreenErrorNotice{Title=title,Body=body+note,ReportPath=path,Kind=kind,ProcessId=s.Pid,OriginalDialogHandle=dialog==null?0:Handle(dialog.Handle).ToInt64()});
            Say("已记录错误资料："+path);
        }
    }
}
