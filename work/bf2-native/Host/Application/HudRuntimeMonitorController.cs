using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace BF2Patcher {
 internal sealed class HudRuntimeMonitorController {
  const uint ProcessVmRead=0x0010,ProcessQueryLimitedInformation=0x1000,ProcessSynchronize=0x00100000;
  const uint SnapshotModule=0x00000008,SnapshotModule32=0x00000010;
  const long MaxMonitorLogBytes=1024*1024;
  readonly object gate=new object();
  readonly object observeGate=new object();
  readonly Func<string> monitorLogPath;
  bool closed;
  string sessionKey,sessionIdentity,lastStatus="HUD 实时状态尚未读取。",lastDiagnosticLine;
  HudMonitorLogGate logGate;
  string sessionLogPath;
  HudRuntimeMonitorReader.Sample lastSample;
  readonly Queue<string> boundedLog=new Queue<string>();
  [StructLayout(LayoutKind.Sequential)] struct FileTime { internal uint Low,High; }
  [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct ModuleEntry {
   internal uint Size,ModuleId,ProcessId,GlobalUsage,ProcessUsage;
   internal IntPtr BaseAddress; internal uint BaseSize; internal IntPtr Module;
   [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] internal string ModuleName;
   [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] internal string ExePath;
  }
  [DllImport("kernel32.dll",SetLastError=true)] static extern SafeProcessHandle OpenProcess(uint access,bool inherit,int pid);
  [DllImport("kernel32.dll",SetLastError=true)] static extern uint GetProcessId(SafeProcessHandle process);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetProcessTimes(SafeProcessHandle process,out FileTime creation,out FileTime exit,out FileTime kernel,out FileTime user);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool QueryFullProcessImageName(SafeProcessHandle process,uint flags,StringBuilder image,ref uint size);
  [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr CreateToolhelp32Snapshot(uint flags,uint pid);
  [DllImport("kernel32.dll",EntryPoint="Module32FirstW",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool Module32First(IntPtr snapshot,ref ModuleEntry entry);
  [DllImport("kernel32.dll",EntryPoint="Module32NextW",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool Module32Next(IntPtr snapshot,ref ModuleEntry entry);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);

  static uint U32(byte[] b,int p){return BitConverter.ToUInt32(b,p);}
  static ushort U16(byte[] b,int p){return BitConverter.ToUInt16(b,p);}
  static void Range(byte[] b,uint p,uint n){if(p>b.Length||n>b.Length-p)throw new InvalidDataException("HUD helper PE range is invalid.");}
  sealed class HelperImage {
   internal readonly uint ImageSize,MonitorRva,MonitorV2Rva,MonitorV3Rva;
   internal HelperImage(uint size,uint v1,uint v2,uint v3){ImageSize=size;MonitorRva=v1;MonitorV2Rva=v2;MonitorV3Rva=v3;}
  }
  // These bytes belong to this Host assembly and cannot change between polls.
  // Cache the validated metadata only; deployment still reads its payloads.
  static readonly Lazy<HelperImage> EmbeddedImage=new Lazy<HelperImage>(ReadEmbeddedImage);
  static HelperImage ReadEmbeddedImage(){
   byte[] helper;
   try{
    helper=EmbeddedExternalPack.Read("BF2OE.HudCorrective.dll",HudProductComponentInfo.DllSHA256,HudProductComponentInfo.DllLength);
    EmbeddedExternalPack.Read("BF2OE.HudCorrectiveLoader.exe",HudProductComponentInfo.LoaderSHA256,HudProductComponentInfo.LoaderLength);
   }catch(InvalidDataException){return null;}
   return InspectHelper(helper);
  }
  internal static bool EmbeddedReady {get{try{return EmbeddedImage.Value!=null;}catch(InvalidDataException){return false;}}}
  internal HudRuntimeMonitorController(Func<string> logPath=null){monitorLogPath=logPath??MonitorLogPath;}
  static uint RawOffset(byte[] b,uint rva,uint length,uint headers,uint sectionsAt,ushort sections){
   if(rva<=headers&&length<=headers-rva){Range(b,rva,length);return rva;}
   for(int i=0;i<sections;++i){uint s=sectionsAt+(uint)i*40;Range(b,s,40);uint va=U32(b,(int)s+12),rawSize=U32(b,(int)s+16),raw=U32(b,(int)s+20);
    if(rva>=va&&rva-va<=rawSize&&length<=rawSize-(rva-va)){uint offset=checked(raw+rva-va);Range(b,offset,length);return offset;}
   }
   throw new InvalidDataException("HUD helper export is not file-backed.");
  }
  static HelperImage InspectHelper(byte[] b){
   if(b==null||b.Length<256||U16(b,0)!=0x5a4d)throw new InvalidDataException("HUD helper DOS header mismatch.");
   uint nt=U32(b,0x3c);Range(b,nt,24);if(U32(b,(int)nt)!=0x00004550)throw new InvalidDataException("HUD helper PE signature mismatch.");
   ushort sections=U16(b,(int)nt+6),optionalBytes=U16(b,(int)nt+20);uint optional=nt+24;Range(b,optional,optionalBytes);
   if(sections==0||sections>96||U16(b,(int)optional)!=0x10b||optionalBytes<104)throw new InvalidDataException("HUD helper must be bounded PE32.");
   uint imageSize=U32(b,(int)optional+56),headers=U32(b,(int)optional+60),exportRva=U32(b,(int)optional+96),exportSize=U32(b,(int)optional+100);
   if(imageSize==0||headers==0||exportRva==0||exportSize<40||(ulong)exportRva+exportSize>imageSize)throw new InvalidDataException("HUD helper export directory bounds mismatch.");
   uint exp=RawOffset(b,exportRva,40,headers,optional+optionalBytes,sections);
   uint functions=U32(b,(int)exp+20),names=U32(b,(int)exp+24),funcRva=U32(b,(int)exp+28),nameRva=U32(b,(int)exp+32),ordinalRva=U32(b,(int)exp+36);
   if(functions==0||functions>4096||names==0||names>4096)throw new InvalidDataException("HUD helper export count exceeds bounds.");
   uint funcOff=RawOffset(b,funcRva,functions*4,headers,optional+optionalBytes,sections),nameOff=RawOffset(b,nameRva,names*4,headers,optional+optionalBytes,sections),ordOff=RawOffset(b,ordinalRva,names*2,headers,optional+optionalBytes,sections);
   uint monitor=0,monitorV2=0,monitorV3=0;int v1Hits=0,v2Hits=0,v3Hits=0;
   for(uint i=0;i<names;++i){uint name=U32(b,(int)(nameOff+i*4));uint no=RawOffset(b,name,1,headers,optional+optionalBytes,sections);int end=(int)no;while(end<b.Length&&b[end]!=0&&end-(int)no<=128)end++;if(end>=b.Length||end-(int)no>128)throw new InvalidDataException("HUD helper export name is unbounded.");
    string exported=Encoding.ASCII.GetString(b,(int)no,end-(int)no);
    if(exported!="HudMonitorPageV1"&&exported!="HudMonitorPageV2"&&exported!="HudMonitorPageV3")continue;
    ushort ordinal=U16(b,(int)(ordOff+i*2));if(ordinal>=functions)throw new InvalidDataException("HUD helper export ordinal is invalid.");uint rva=U32(b,(int)(funcOff+ordinal*4));
    if(exported=="HudMonitorPageV1"){monitor=rva;++v1Hits;}else if(exported=="HudMonitorPageV2"){monitorV2=rva;++v2Hits;}else{monitorV3=rva;++v3Hits;}
   }
   if(v1Hits!=1||monitor==0||(ulong)monitor+1028>imageSize||(monitor>=exportRva&&(ulong)monitor<(ulong)exportRva+exportSize))throw new InvalidDataException("HUD monitor V1 DATA export is absent or ambiguous.");
   if(v2Hits>1||(v2Hits==1&&(monitorV2==0||(ulong)monitorV2+1540>imageSize||(monitorV2>=exportRva&&(ulong)monitorV2<(ulong)exportRva+exportSize))))throw new InvalidDataException("HUD monitor V2 DATA export is ambiguous or outside the verified image.");
   if(v3Hits>1||(v3Hits==1&&(monitorV3==0||(ulong)monitorV3+2052>imageSize||(monitorV3>=exportRva&&(ulong)monitorV3<(ulong)exportRva+exportSize))))throw new InvalidDataException("HUD monitor V3 DATA export is ambiguous or outside the verified image.");
   return new HelperImage(imageSize,monitor,monitorV2,monitorV3);
  }
  static string ImagePath(SafeProcessHandle process){var b=new StringBuilder(32768);uint n=(uint)b.Capacity;if(!QueryFullProcessImageName(process,0,b,ref n))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());return b.ToString();}
  static ulong Creation(SafeProcessHandle process){FileTime a,b,c,d;if(!GetProcessTimes(process,out a,out b,out c,out d))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());return ((ulong)a.High<<32)|a.Low;}
  static bool IsGraphicsDiagnosticModule(string name){
   return String.Equals(name,"RendDX9.dll",StringComparison.OrdinalIgnoreCase)||
    String.Equals(name,"d3d9.dll",StringComparison.OrdinalIgnoreCase)||
    String.Equals(name,"dxgi.dll",StringComparison.OrdinalIgnoreCase)||
    String.Equals(name,"d3d11.dll",StringComparison.OrdinalIgnoreCase)||
    String.Equals(name,"vulkan-1.dll",StringComparison.OrdinalIgnoreCase)||
    name.StartsWith("reshade",StringComparison.OrdinalIgnoreCase)||name.StartsWith("dxvk",StringComparison.OrdinalIgnoreCase);
  }
  static ModuleEntry FindHelper(uint pid,string expectedPath,uint expectedImageSize,out string graphicsChain){
   graphicsChain="none-observed";
   IntPtr snap=CreateToolhelp32Snapshot(SnapshotModule|SnapshotModule32,pid);if(snap==new IntPtr(-1))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
   try{var e=new ModuleEntry();e.Size=(uint)Marshal.SizeOf(typeof(ModuleEntry));if(!Module32First(snap,ref e))throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());ModuleEntry found=new ModuleEntry();int hits=0;var chain=new StringBuilder();
    do{if(IsGraphicsDiagnosticModule(e.ModuleName)){if(chain.Length!=0)chain.Append(';');chain.Append(e.ModuleName).Append('@').Append(e.ExePath);}if(String.Equals(e.ModuleName,"HudCorrective.dll",StringComparison.OrdinalIgnoreCase)){if(!TargetPath.Same(TargetPath.Resolve(e.ExePath),expectedPath))throw new InvalidDataException("加载的 HUD helper 路径与本次安装不符。");found=e;hits++;}}while(Module32Next(snap,ref e));
    if(chain.Length!=0)graphicsChain=chain.ToString();
    if(hits!=1)throw new FileNotFoundException(hits==0?"当前进程尚未加载 HUD helper。":"当前进程存在多个 HUD helper 映像。");
    if(found.BaseAddress==IntPtr.Zero||found.BaseAddress.ToInt64()<0||found.BaseAddress.ToInt64()>UInt32.MaxValue||found.BaseSize!=expectedImageSize)throw new InvalidDataException("加载的 HUD helper 映像大小/基址不符。");return found;
   }finally{CloseHandle(snap);}
  }
  void Log(string line){string path;lock(gate)path=sessionLogPath;RecordUnavailable(path,line,null);}
  static string MonitorLogPath(){string root=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);if(!String.IsNullOrWhiteSpace(root)&&Path.IsPathRooted(root))return Path.Combine(root,"BF2OE","Diagnostics","HudRuntimeMonitor.log");return FallbackMonitorLogPath();}
  string Persist(string path,string line,out string savedPath){
   savedPath=null;if(String.IsNullOrEmpty(line))return null;
   string primaryError=PersistOne(path,line);if(primaryError==null){savedPath=path;return null;}
   string fallback=null,fallbackPathError=null;try{fallback=FallbackMonitorLogPath();}catch(Exception ex){fallbackPathError=ex.GetType().Name+": "+ex.Message;}
   if(!String.IsNullOrWhiteSpace(fallback)&&!String.Equals(path,fallback,StringComparison.OrdinalIgnoreCase)){
    string fallbackError=PersistOne(fallback,line);if(fallbackError==null){savedPath=fallback;return "primary log write failed; fallback used: "+primaryError;}
    return "primary="+primaryError+"; fallback="+fallbackError;
   }
   return "primary="+primaryError+"; fallback-path="+(fallbackPathError??"same-as-primary");
  }
  string PersistOne(string path,string line){
   if(String.IsNullOrWhiteSpace(path))return "log path unavailable";
   try{
    Directory.CreateDirectory(Path.GetDirectoryName(path));var info=new FileInfo(path);
    if(info.Exists&&info.Length>=MaxMonitorLogBytes){string rotated=path+"."+DateTime.UtcNow.ToString("yyyyMMdd'T'HHmmssfff'Z'",CultureInfo.InvariantCulture)+".previous";File.Move(path,rotated);}
    using(var stream=new FileStream(path,FileMode.Append,FileAccess.Write,FileShare.ReadWrite|FileShare.Delete))
    using(var writer=new StreamWriter(stream,new UTF8Encoding(false))){writer.Write(DateTime.UtcNow.ToString("o",CultureInfo.InvariantCulture));writer.Write(' ');writer.WriteLine(line);}
    return null;
   }catch(Exception ex){return ex.GetType().Name+": "+ex.Message;}
  }
  static string FallbackMonitorLogPath(){string root=Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);if(String.IsNullOrWhiteSpace(root)||!Path.IsPathRooted(root))throw new IOException("User Documents path is unavailable.");return Path.Combine(root,"BF2OE","Diagnostics","HudRuntimeMonitor.log");}
  void LogToPath(string path,string line){
   if(String.IsNullOrEmpty(line))return;string savedPath;string writeError=Persist(path,line,out savedPath);
   lock(gate){boundedLog.Enqueue(line);while(boundedLog.Count>128)boundedLog.Dequeue();lastDiagnosticLine=line;
    string prefix=writeError==null?"HUD monitor log: ":(savedPath==null?"HUD monitor log failed: ":"HUD monitor fallback log: ");
    lastStatus=prefix+(savedPath??path)+(writeError==null?String.Empty:"; "+writeError)+"\r\n"+line;}
  }
  void EndSessionCore(string reason){
   string path,line;lock(gate){path=sessionLogPath;line=logGate==null?null:logGate.LogEnd(lastSample,reason);
    if(line==null&&logGate!=null)line="hudmon/v3 stage=session-end reason="+reason+" "+sessionIdentity;
    sessionKey=null;sessionIdentity=null;sessionLogPath=null;lastSample=null;logGate=null;}
   if(!String.IsNullOrEmpty(line))LogToPath(path,line);
  }
  void BeginSession(string key,string path,string identity){
   bool replace;lock(gate)replace=!String.Equals(sessionKey,key,StringComparison.Ordinal);
   if(replace){EndSessionCore("new-process-session");lock(gate){sessionKey=key;sessionIdentity=identity;sessionLogPath=path;logGate=new HudMonitorLogGate();lastSample=null;}
    LogToPath(path,"hudmon/v3 stage=host-bind "+identity+" helperStatus=not-yet-read");}
  }
  string RecordUnavailable(string path,string reason,Exception ex,string context=null){
   HudMonitorLogGate current;string identity;lock(gate){current=logGate;identity=sessionIdentity;}
   uint now=unchecked((uint)Environment.TickCount);string line=current!=null&&current.Due(now)?current.LogUnavailable(reason):null;
   if(line!=null&&!String.IsNullOrEmpty(identity))line+=" "+identity;
   if(line!=null&&!String.IsNullOrEmpty(context))line+=" "+context;
   if(line!=null&&ex!=null)line+=" exception="+ex.GetType().FullName+":"+ex.Message+"\r\n"+ex.StackTrace;
   LogToPath(path,line);return line;
  }
  internal void EndCurrentSession(string reason){lock(observeGate)EndSessionCore(String.IsNullOrWhiteSpace(reason)?"host-session-end":reason);}
  internal void Close(){lock(observeGate){closed=true;EndSessionCore("modifier-disposed");}}
  internal bool HasCurrentSession {get{lock(gate)return sessionKey!=null;}}
  internal string StatusText {get{lock(gate)return lastStatus;}}
  internal string LastDiagnosticLine {get{lock(gate)return lastDiagnosticLine;}}
  internal string Observe(string gamePath,int persistedMode,string verifiedRuntimeBuildHex){
   lock(observeGate)return closed?null:ObserveCore(gamePath,persistedMode,verifiedRuntimeBuildHex);
  }
  string ObserveCore(string gamePath,int persistedMode,string verifiedRuntimeBuildHex){
   string candidateLogPath=null;bool bound=false;
   try{
    if(persistedMode!=2){
     EndSessionCore("mode-not-corrective");
     return persistedMode==0?"HUD 已关闭；运行状态未观测。":"HUD 模式值无效；未读取实时数据。";
    }
    if(String.IsNullOrWhiteSpace(gamePath)||!File.Exists(gamePath))return "请先选择有效的 BF2 程序路径。";
    candidateLogPath=monitorLogPath();
    string targetPath=TargetPath.Resolve(gamePath);var targets=GameProcess.Inspect(targetPath);
    if(targets.Unknown.Count!=0)return "BF2 进程身份无法核验；HUD 状态未知。";
    if(targets.Matches.Count==0)EndSessionCore("process-not-running");
    if(targets.Matches.Count==0)return "HUD 统一纠正设置已应用；等待 BF2 启动。";
    if(targets.Matches.Count!=1)return "发现多个匹配的 BF2 进程；HUD 状态未绑定到唯一实例。";
    var target=targets.Matches[0];ulong expectedCreation=checked((ulong)new DateTime(target.StartTicks,DateTimeKind.Utc).ToFileTimeUtc());
    using(var process=OpenProcess(ProcessVmRead|ProcessQueryLimitedInformation|ProcessSynchronize,false,target.Id)){
     if(process==null||process.IsInvalid)throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
     if(GetProcessId(process)!=(uint)target.Id||Creation(process)!=expectedCreation||!TargetPath.Same(TargetPath.Resolve(ImagePath(process)),targetPath))return "BF2 PID/创建时间或程序路径发生变化；已拒绝读取。";
     string helperPath=Path.Combine(Path.GetDirectoryName(targetPath),HudBackendResources.Dll.Replace('/','\\'));
     string key=target.Id.ToString()+"_"+expectedCreation.ToString()+"_"+(verifiedRuntimeBuildHex??"unknown");
     BeginSession(key,candidateLogPath,"pid="+target.Id.ToString(CultureInfo.InvariantCulture)+" creationTicks="+expectedCreation.ToString(CultureInfo.InvariantCulture)+
      " session="+target.Id.ToString(CultureInfo.InvariantCulture)+"_"+expectedCreation.ToString(CultureInfo.InvariantCulture)+" expectedBuild="+(verifiedRuntimeBuildHex??"unknown")+
      " helperSHA256="+HudProductComponentInfo.DllSHA256);
     bound=true;
     HelperImage image=EmbeddedImage.Value;
     if(image==null){RecordUnavailable(candidateLogPath,"embedded-helper-identity-mismatch",null);return "内置 HUD helper 身份校验失败；未读取 helper 遥测。\r\n"+StatusText;}
     string graphicsChain;ModuleEntry module=FindHelper((uint)target.Id,TargetPath.Resolve(helperPath),image.ImageSize,out graphicsChain);
     HudRuntimeMonitorReader.Sample sample;string reason;
     if(!HudRuntimeMonitorReader.TryRead(process,unchecked((uint)module.BaseAddress.ToInt32()),image.MonitorRva,image.MonitorV2Rva,image.MonitorV3Rva,(uint)target.Id,expectedCreation,verifiedRuntimeBuildHex,out sample,out reason)){
      string line=RecordUnavailable(candidateLogPath,reason,null,"moduleChain="+graphicsChain);
       if(line==null)line="monitorLog="+candidateLogPath;else line+=" monitorLog="+candidateLogPath;
      return "HUD 实时遥测暂不可用（"+reason+"）。\r\n助手尚未报告可匹配的本机版本身份；不把配置勾选当作已运行。"+(line==null?String.Empty:"\r\n"+line);
     }
     string summary=sample.State=="correction-submitted; visual-unverified"?"已观察到纠正绘制提交；画面效果仍未验证。":
       sample.State=="draw-observed; no-correction-submitted"?"已观察到绘制，尚无纠正提交。":
       sample.State=="installed; no-draw-observed"?"后端已安装，尚未观察到绘制。":
       sample.State=="installed; render-sample-stale"?"后端已安装，但最近绘制样本已过期。":
       sample.State=="quarantined"?"后端已隔离；请查看首个故障。":
       "HUD 状态："+sample.State+"。";
     lastSample=sample;HudMonitorLogGate activeGate=logGate;uint now=unchecked((uint)Environment.TickCount);string changed=activeGate.Due(now)?activeGate.LogChanged(sample,now):null;
     if(changed!=null)LogToPath(candidateLogPath,changed+" moduleChain="+graphicsChain);
      return summary+"\r\n"+sample.LogLine()+"\r\n"+StatusText;
    }
    }catch(Exception ex){string summary="HUD 实时状态读取失败："+ex.GetType().Name+"："+ex.Message;Log("hudmon/v1 exception="+ex.GetType().FullName+": "+ex.Message+"\r\n"+ex.StackTrace);return bound?summary+"\r\n"+StatusText:summary;}
  }
 }
}
