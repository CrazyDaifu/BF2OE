using System;
using System.IO;
using System.Text;
using System.Linq;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Security.Principal;
using System.Threading;
namespace BF2Patcher {
    internal static class CpuSetsSupport {
        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Unicode)]
        static extern IntPtr GetModuleHandle(string name);
        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet=System.Runtime.InteropServices.CharSet.Ansi, ExactSpelling=true)]
        static extern IntPtr GetProcAddress(IntPtr module,string name);
        internal static bool HasRequiredApis(Func<string,bool> available,bool is64Bit) {
            return is64Bit && new[]{"GetSystemCpuSetInformation","GetProcessDefaultCpuSets","SetProcessDefaultCpuSets","GetThreadSelectedCpuSets"}.All(available);
        }
        internal static bool Available {
            get {IntPtr module=GetModuleHandle("kernel32.dll");return module!=IntPtr.Zero && HasRequiredApis(name=>GetProcAddress(module,name)!=IntPtr.Zero,Environment.Is64BitOperatingSystem);}
        }
        internal const string UnavailableMessage="AI 目标核避让需要 64 位 Windows 10 或更新系统提供的 CPU Sets API。当前系统不支持此可选功能；修改器其它功能可照常使用。";
    }
    internal interface ICpuSetsRunner {
        Dictionary<string,object> Run(string mode,string input,string receipt,string report);
    }
    internal sealed class CpuSetsRunner : ICpuSetsRunner {
        public const string ToolHash="d8ac9eb8aea9a2fbce2ea334bc79daf11c118673a66364d649ec71a4014c72a2";
        readonly string script;
        internal static void Extract(string resource,string path,string hash) {
            byte[] bytes;
            using(var stream=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream(resource)) {
                if(stream==null)throw new InvalidDataException("缺少内置 CPU Sets 文件："+resource);
                using(var output=new MemoryStream()){stream.CopyTo(output);bytes=output.ToArray();}
            }
            if(!TargetPath.Same(PatchEngine.Hash(bytes),hash))throw new InvalidDataException("内置 CPU Sets 文件哈希不匹配。");
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            if(!File.Exists(path))using(var file=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None)){file.Write(bytes,0,bytes.Length);file.Flush(true);}
            if(!TargetPath.Same(PatchEngine.Hash(File.ReadAllBytes(path)),hash))throw new InvalidDataException("CPU Sets 工具落盘文件已改变，停止调用："+path);
        }
        public CpuSetsRunner(string root) {
            script=Path.Combine(root,"tool/tools/bf2_default_cpu_sets.ps1");
            Extract("cpu-sets-tool",script,ToolHash);
            Extract("cpu-sets-evidence",Path.Combine(root,"tool/reports/a2/current-image-callsite-20260930-001.txt"),"b4924db1dd037df28e09d2dc5d74f510f2de77d014f4ba2cfb1626469b656f68");
        }
        static string Quote(string value){return "\""+value+"\"";}
        public Dictionary<string,object> Run(string mode,string input,string receipt,string report) {
            if(!CpuSetsSupport.Available)throw new PlatformNotSupportedException(CpuSetsSupport.UnavailableMessage);
            if(!TargetPath.Same(PatchEngine.Hash(File.ReadAllBytes(script)),ToolHash))throw new InvalidDataException("CPU Sets 工具被修改。");
            string windows=Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            string shell=Path.Combine(windows,Environment.Is64BitProcess?"System32":"Sysnative");
            shell=Path.Combine(shell,"WindowsPowerShell/v1.0/powershell.exe");
            if(!Environment.Is64BitOperatingSystem||!File.Exists(shell))throw new InvalidOperationException("CPU Sets 试用要求 64 位 Windows PowerShell。");
            string args="-NoLogo -NoProfile -ExecutionPolicy Bypass -File "+Quote(script)+" -Mode "+mode+" -ReportPath "+Quote(report);
            if(input!=null)args+=" -InputPath "+Quote(input);
            if(receipt!=null)args+=" -ReceiptPath "+Quote(receipt);
            if(mode=="Apply"||mode=="Restore")args+=" -Commit";
            bool admin=new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator);
            var start=new ProcessStartInfo(shell,args){UseShellExecute=true,WindowStyle=ProcessWindowStyle.Hidden};
            if(!admin)start.Verb="runas";
            using(var process=Process.Start(start)){if(process==null)throw new IOException("PowerShell 未启动。");process.WaitForExit();}
            if(!File.Exists(report))throw new IOException("工具没有生成报告，设置状态尚未确认。报告位置："+report);
            return CpuSetsController.Read(report);
        }
    }
    internal sealed class CpuSetsSession {
        public int Schema=1;
        public string ReceiptPath;
        public string ReportDirectory;
        public Dictionary<string,object> Identity;
        public uint[] OriginalIds;
        public uint[] AppliedIds;
        public string State;
    }
    internal sealed class CpuSetsController {
        public const string ExpectedPath=@"G:\BF2\BF2.exe";
        public const string ExpectedHash="B1838DBF2B7D346EE5FD8EB106EB713C01D86DAAADF02E247BDC4D89B7077D0F";
        readonly string root,selected,pointer;
        readonly ICpuSetsRunner runner;
        readonly Func<string,string> fileHash;
        CpuSetsSession session;
        Dictionary<string,object> snapshot;
        string inspectReport;
        public string State {get;private set;}
        public string Detail {get;private set;}
        public bool CanEnable {get;private set;}
        public bool CanRestore {get{return session!=null&&File.Exists(session.ReceiptPath);}}
        public string ReportRoot {get{return root;}}
        public bool HasSession {get{return session!=null;}}
        public CpuSetsController(string selectedPath):this(selectedPath,
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2NativeModifier/CPU-Sets-Trial-v1_9"),null,null){}
        internal CpuSetsController(string selectedPath,string storage,ICpuSetsRunner tool,Func<string,string> hash) {
            selected=Path.GetFullPath(selectedPath);root=Path.GetFullPath(storage);Directory.CreateDirectory(root);
            pointer=Path.Combine(root,"active-session.json");runner=tool??new CpuSetsRunner(root);
            fileHash=hash??(path=>PatchEngine.Hash(File.ReadAllBytes(path)));
            Load();State=session==null?"OFF":"UNKNOWN";
            Detail=session==null?"默认关闭。点击读取状态后，才可明确开启。":"存在未解决的会话收据；请读取状态核对，暂不自动写入。";
        }
        public static Dictionary<string,object> Read(string path){return PatchEngine.Serializer().Deserialize<Dictionary<string,object>>(File.ReadAllText(path,Encoding.UTF8));}
        internal static string S(Dictionary<string,object> d,string key){object v;return d!=null&&d.TryGetValue(key,out v)?Convert.ToString(v,System.Globalization.CultureInfo.InvariantCulture):"";}
        internal static Dictionary<string,object> D(Dictionary<string,object> d,string key){object v;return d!=null&&d.TryGetValue(key,out v)?v as Dictionary<string,object>:null;}
        internal static uint[] Ids(Dictionary<string,object> d,string key) {
            object v;if(d==null||!d.TryGetValue(key,out v)||v==null)throw new InvalidDataException("报告缺少集合："+key);
            var values=v as IEnumerable;if(values==null||v is string)throw new InvalidDataException("无效集合："+key);
            return values.Cast<object>().Select(Convert.ToUInt32).OrderBy(x=>x).ToArray();
        }
        static bool Eq(uint[] a,uint[] b){return a!=null&&b!=null&&a.OrderBy(x=>x).SequenceEqual(b.OrderBy(x=>x));}
        static bool Identity(Dictionary<string,object> a,Dictionary<string,object> b) {
            return a!=null&&b!=null&&new[]{"pid","creationTimeFileTime","imagePath","imageSha256"}.All(k=>!String.IsNullOrEmpty(S(a,k))&&TargetPath.Same(S(a,k),S(b,k)));
        }
        void Load() {
            session=null;if(!File.Exists(pointer))return;
            session=PatchEngine.Serializer().Deserialize<CpuSetsSession>(File.ReadAllText(pointer,Encoding.UTF8));
            string prefix=root.TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar;
            if(session==null||session.Schema!=1||String.IsNullOrEmpty(session.ReceiptPath)||
               !Path.GetFullPath(session.ReceiptPath).StartsWith(prefix,StringComparison.OrdinalIgnoreCase)||
               session.Identity==null||session.OriginalIds==null||session.AppliedIds==null)
                throw new InvalidDataException("活动会话记录无效；保留记录，不尝试修改进程。");
        }
        void Save() {
            string stage=pointer+"."+Guid.NewGuid().ToString("N")+".tmp";
            File.WriteAllText(stage,PatchEngine.Serializer().Serialize(session),new UTF8Encoding(false));
            if(File.Exists(pointer))File.Replace(stage,pointer,null);else File.Move(stage,pointer);
        }
        void Finish(string reason) {
            if(session!=null){session.State=reason;Save();File.Move(pointer,Path.Combine(root,"session-closed-"+Guid.NewGuid().ToString("N")+".json"));}
            session=null;
        }
        string Fresh(string mode) {
            string dir=Path.Combine(root,"reports",DateTime.UtcNow.ToString("yyyyMMddTHHmmssfffZ")+"-"+Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(dir);return Path.Combine(dir,mode+".json");
        }
        bool SelectionMatches() {
            string observed;
            try{observed=fileHash(selected);}catch(Exception ex){Detail="无法读取选择的游戏文件："+ex.Message;return false;}
            if(!TargetPath.Same(selected,ExpectedPath)||!TargetPath.Same(observed,ExpectedHash)) {
                Detail="此试用只支持已核验映像。\r\n期望路径："+ExpectedPath+"\r\n实际路径："+selected+
                    "\r\n期望 SHA-256："+ExpectedHash+"\r\n实际 SHA-256："+observed;return false;
            }
            return true;
        }
        void Locked(Action action) {
            using(var mutex=new Mutex(false,@"Local\BF2ModifierCpuSetsTrial")) {
                bool acquired=false;try {
                    try{acquired=mutex.WaitOne(0);}catch(AbandonedMutexException){acquired=true;}
                    if(!acquired)throw new IOException("另一修改器正在操作 CPU Sets。");
                    Load();action();
                }catch(Exception ex){CanEnable=false;State="UNKNOWN";Detail=ex.Message;throw;}
                finally{if(acquired)mutex.ReleaseMutex();}
            }
        }
        public void Inspect(){Locked(InspectCore);}
        bool OldSessionEnded(Dictionary<string,object> report) {
            if(session==null)return false;
            var observed=D(report,"process");
            if(!String.IsNullOrEmpty(S(observed,"pid"))&&!String.IsNullOrEmpty(S(observed,"creationTimeFileTime")))
                return S(observed,"pid")!=S(session.Identity,"pid")||S(observed,"creationTimeFileTime")!=S(session.Identity,"creationTimeFileTime");
            try {using(var process=Process.GetProcessById(Int32.Parse(S(session.Identity,"pid")))){
                return process.HasExited||process.StartTime.ToUniversalTime().ToFileTimeUtc().ToString()!=S(session.Identity,"creationTimeFileTime");
            }}catch(ArgumentException){return true;}catch(System.ComponentModel.Win32Exception){return false;}catch(InvalidOperationException){return true;}
        }
        void InspectCore() {
            CanEnable=false;inspectReport=Fresh("Inspect");snapshot=runner.Run("Inspect",null,null,inspectReport);
            string status=S(snapshot,"status");
            if(status!="INSPECT_PASS"&&status!="INSPECT_PASS_ALREADY_AVOIDING") {
                if(OldSessionEnded(snapshot))Finish("PROCESS_SESSION_ENDED");
                State=session==null?"UNAVAILABLE":"UNKNOWN";
                Detail=status+"\r\n"+S(snapshot,"error")+"\r\n"+PatchEngine.Serializer().Serialize(snapshot)+"\r\n报告："+inspectReport;return;
            }
            var identity=D(snapshot,"process");var target=D(snapshot,"target");
            if(!TargetPath.Same(S(identity,"imagePath"),ExpectedPath)||!TargetPath.Same(S(identity,"imageSha256"),ExpectedHash)||
                S(target,"status")!="MATCHED"||S(target,"group")!="0"||S(target,"logicalProcessorIndex")!="1"||
                !Eq(Ids(target,"targetCoreCpuSetIds"),new uint[]{257})||S(target,"callsiteBytes")!="E8 4D BF 74 00")
                throw new InvalidDataException("Inspect 的映像、调用点或目标 CPU Set 与支持契约不符。报告："+inspectReport);
            var current=Ids(snapshot,"originalDefaultCpuSetIds");
            if(session!=null) {
                if(!Identity(session.Identity,identity))Finish("PROCESS_SESSION_ENDED");
                else if(Eq(current,session.AppliedIds)&&File.Exists(session.ReceiptPath)) {
                    var receipt=Read(session.ReceiptPath);
                    if(S(receipt,"state")!="APPLIED"||!Identity(D(receipt,"identity"),identity)||
                        !Eq(Ids(receipt,"originalDefaultCpuSetIds"),session.OriginalIds)||!Eq(Ids(receipt,"appliedDefaultCpuSetIds"),session.AppliedIds))
                        throw new InvalidDataException("收据身份或应用集合与活动会话不符。");
                    State="ON";Detail="本会话已开启（已重新读回）；没有再次 Apply。\r\nPID："+S(identity,"pid")+"\r\nCPU Sets："+String.Join(",",current)+"\r\n收据："+session.ReceiptPath+"\r\n报告："+inspectReport;return;
                } else if(Eq(current,session.OriginalIds))Finish("ORIGINAL_READBACK_CONFIRMED");
                else {State="UNKNOWN";Detail="当前集合既不等于原集合，也不等于本会话应用集合；可能存在外部修改。保留收据，停止写入。\r\n"+inspectReport;return;}
            }
            State=status=="INSPECT_PASS_ALREADY_AVOIDING"?"NO_CHANGE":"OFF";
            Detail=State=="NO_CHANGE"?"当前进程已避让目标；本功能未执行 Apply，没有本会话收据，不会清空原设置。":"已识别当前 BF2 会话；默认关闭。PID："+S(identity,"pid");
            Detail+="\r\n当前 CPU Sets："+String.Join(",",current)+"\r\n报告："+inspectReport;
            if(SelectionMatches())CanEnable=State=="OFF";
        }
        public void Enable() {Locked(()=>{
            InspectCore();if(!CanEnable)return;
            var proposal=Ids(snapshot,"proposedDefaultCpuSetIds");
            if(proposal.Length==0||proposal.Contains(257u))throw new InvalidDataException("Inspect 产生空集合或未避让目标，不调用 Apply。");
            string report=Fresh("Apply"),dir=Path.GetDirectoryName(report);
            session=new CpuSetsSession{ReceiptPath=Path.Combine(dir,"receipt.json"),ReportDirectory=dir,Identity=D(snapshot,"process"),
                OriginalIds=Ids(snapshot,"originalDefaultCpuSetIds"),AppliedIds=Ids(snapshot,"proposedDefaultCpuSetIds"),State="APPLY_PENDING"};
            Save();CanEnable=false;
            var result=runner.Run("Apply",inspectReport,session.ReceiptPath,report);
            if(S(result,"status")!="APPLIED_READBACK_PASS"){State="UNKNOWN";Detail="开启未确认；保留活动会话记录。\r\n"+PatchEngine.Serializer().Serialize(result)+"\r\n报告："+report;return;}
            var receipt=Read(session.ReceiptPath);var readback=D(result,"result");
            if(S(receipt,"state")!="APPLIED"||!Identity(D(receipt,"identity"),session.Identity)||
                !Eq(Ids(receipt,"originalDefaultCpuSetIds"),session.OriginalIds)||!Eq(Ids(receipt,"appliedDefaultCpuSetIds"),session.AppliedIds)||
                !Identity(D(readback,"identity"),session.Identity)||!Eq(Ids(readback,"appliedDefaultCpuSetIds"),session.AppliedIds))
                throw new InvalidDataException("Apply 成功报告与收据不一致，状态 UNKNOWN。");
            session.State="APPLIED";Save();State="ON";
            Detail="本会话已开启，设置持续生效；关闭修改器窗口也不会自动撤销。\r\nPID："+S(session.Identity,"pid")+
                "\r\n应用 CPU Sets："+String.Join(",",session.AppliedIds)+"\r\n收据："+session.ReceiptPath+"\r\n报告："+report;
        });}
        public void Restore() {Locked(()=>{
            if(session==null){State="OFF";Detail="没有本功能的活动收据，不修改已有 CPU Sets。";return;}
            if(!File.Exists(session.ReceiptPath))throw new InvalidDataException("活动收据尚未生成；请读取状态确认，不盲目恢复。");
            string report=Fresh("Restore");var result=runner.Run("Restore",null,session.ReceiptPath,report);string status=S(result,"status");
            if(status=="RESTORED_READBACK_PASS"||status=="RESTORED_ALREADY_ORIGINAL_READBACK_PASS"||status=="PROCESS_ENDED_NO_LIVE_TARGET") {
                Finish(status);State="OFF";CanEnable=false;Detail=status+"\r\n原收据与报告已保留。新游戏进程默认关闭。\r\n报告："+report;
            } else {State="UNKNOWN";CanEnable=false;Detail="恢复未确认，保留活动收据。\r\n"+PatchEngine.Serializer().Serialize(result)+"\r\n报告："+report;}
        });}
    }
}
