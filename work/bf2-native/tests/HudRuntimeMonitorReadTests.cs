// Compiled with the real Reader and Controller. Only this test process is read.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using BF2Patcher;
using Microsoft.Win32.SafeHandles;

internal static class HudRuntimeMonitorReadTests {
 static int passed;
 static IntPtr module;
 static SafeProcessHandle process;
 static uint imageBase,rva1,rva2,rva3,pid;
 static ulong creation;
 static string build="ab"+new string('0',62);
 [StructLayout(LayoutKind.Sequential)] struct FileTime {public uint Low,High;}
 [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern IntPtr LoadLibraryW(string path);
 [DllImport("kernel32.dll",CharSet=CharSet.Ansi,SetLastError=true)] static extern IntPtr GetProcAddress(IntPtr module,string name);
 [DllImport("kernel32.dll")] static extern bool FreeLibrary(IntPtr module);
 [DllImport("kernel32.dll")] static extern uint GetCurrentProcessId();
 [DllImport("kernel32.dll",SetLastError=true)] static extern SafeProcessHandle OpenProcess(uint access,bool inherit,uint pid);
 [DllImport("kernel32.dll")] static extern bool GetProcessTimes(SafeProcessHandle process,out FileTime a,out FileTime b,out FileTime c,out FileTime d);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint Init(uint phase);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint Reject(uint kind,uint reason);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint Word(uint page,uint offset,uint value);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint Sequence(uint page,uint value);
 [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint NativeRead();
 static Init init;static Reject reject;static Word word;static Sequence sequence;static NativeRead nativeRead;
 static void Check(bool ok,string name){if(!ok)throw new Exception("FAIL "+name);++passed;Console.WriteLine("PASS "+name);}
 static Delegate Export(string name,Type type){IntPtr value=GetProcAddress(module,name);Check(value!=IntPtr.Zero,"fixture export "+name);return Marshal.GetDelegateForFunctionPointer(value,type);}
 static uint U32(byte[] b,int at){return BitConverter.ToUInt32(b,at);}
 static ushort U16(byte[] b,int at){return BitConverter.ToUInt16(b,at);}
 static ulong U64(byte[] b,int at){return BitConverter.ToUInt64(b,at);}
 static void Put32(byte[] b,int at,uint value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,b,at,4);}
 static object Inspect(byte[] image){
  try{return typeof(HudRuntimeMonitorController).GetMethod("InspectHelper",BindingFlags.Static|BindingFlags.NonPublic).Invoke(null,new object[]{image});}
  catch(TargetInvocationException e){throw e.InnerException;}
 }
 static uint Field(object image,string name){return (uint)image.GetType().GetField(name,BindingFlags.Instance|BindingFlags.NonPublic|BindingFlags.Public).GetValue(image);}
 static void BadExport(byte[] image,string name){bool failed=false;try{Inspect(image);}catch(InvalidDataException){failed=true;}Check(failed,name);}
 // Fixture-image locator used only to mutate export boundaries for the actual
 // production parser. It is not used to decide whether a mutated image passes.
 sealed class ExportLocation {internal int FunctionSlot,NameSlot,NameRaw;internal uint ExportRva,ImageSize;}
 static int Raw(byte[] b,uint rva){
  int nt=(int)U32(b,0x3c),opt=nt+24;uint headers=U32(b,opt+60);if(rva<headers)return (int)rva;
  int section=opt+U16(b,nt+20);for(int i=0;i<U16(b,nt+6);++i){int at=section+40*i;uint va=U32(b,at+12),size=U32(b,at+16);if(rva>=va&&rva-va<size)return (int)(U32(b,at+20)+rva-va);}
  throw new Exception("fixture RVA missing");
 }
 static ExportLocation Locate(byte[] b,string wanted){
  int opt=(int)U32(b,0x3c)+24;uint exp=U32(b,opt+96);int e=Raw(b,exp);
  int functions=Raw(b,U32(b,e+28)),names=Raw(b,U32(b,e+32)),ordinals=Raw(b,U32(b,e+36));
  for(int i=0;i<U32(b,e+24);++i){int at=Raw(b,U32(b,names+4*i)),end=at;while(b[end]!=0)++end;
   if(Encoding.ASCII.GetString(b,at,end-at)==wanted)return new ExportLocation{FunctionSlot=functions+4*U16(b,ordinals+2*i),NameSlot=names+4*i,NameRaw=at,ExportRva=exp,ImageSize=U32(b,opt+56)};
  }
  throw new Exception("fixture export missing "+wanted);
 }
 static bool Read(uint version,out HudRuntimeMonitorReader.Sample sample,out string reason){
  return HudRuntimeMonitorReader.TryRead(process,imageBase,rva1,version>=2?rva2:0,version>=3?rva3:0,pid,creation,build,out sample,out reason);
 }
 static HudRuntimeMonitorReader.Sample Good(uint version){HudRuntimeMonitorReader.Sample sample;string reason;Check(Read(version,out sample,out reason),"actual self RPM v"+version+" "+reason);return sample;}
 static void BadRead(uint version,string expected){HudRuntimeMonitorReader.Sample sample;string reason;bool ok=Read(version,out sample,out reason);Check(!ok&&sample==null&&reason==expected,"reject "+expected+" v"+version+" actual="+reason);}
 static void ControllerLogFixture(string directory){
  string path=Path.Combine(directory,"controller-session-fixture.log");if(File.Exists(path))File.Delete(path);
  var controller=new HudRuntimeMonitorController();string identity="pid=37 creationTicks=134374827373293069 session=37_134374827373293069 expectedBuild=fixture";
  var begin=typeof(HudRuntimeMonitorController).GetMethod("BeginSession",BindingFlags.Instance|BindingFlags.NonPublic);
  begin.Invoke(controller,new object[]{"fixture-session",path,identity});long bytes=new FileInfo(path).Length;
  begin.Invoke(controller,new object[]{"fixture-session",path,identity});Check(new FileInfo(path).Length==bytes,"same session does not repeat host bind log");
  typeof(HudRuntimeMonitorController).GetMethod("RecordUnavailable",BindingFlags.Instance|BindingFlags.NonPublic).Invoke(controller,new object[]{path,"fixture-helper-not-loaded",null,null});
  controller.EndCurrentSession("fixture-end-without-sample");string text=File.ReadAllText(path);
  Check(text.Contains("stage=host-bind "+identity),"host bind persists before first helper read");
  Check(text.Contains("stage=unavailable reason=fixture-helper-not-loaded "+identity),"unavailable helper retains process session identity");
  Check(text.Contains("stage=session-end reason=fixture-end-without-sample "+identity),"session without successful sample still records end");
 }
 static void Reset(uint phase){Check(init(phase)==0,"native production Monitor init "+phase);}
 static void SeedFailure(){Reset(1);Check(reject(1,3)==0,"native same-candidate rejection fixture");}
 static void Corrupt(uint page,uint at,uint value){Check(word(page,at,value)==0,"mutate own fixture page field "+at);}
 static string OwnExecutable(){
  using(var current=Process.GetCurrentProcess()){
   GameProcess.Target=new GameProcessEntry{Id=current.Id,StartTicks=current.StartTime.ToUniversalTime().Ticks};
   return current.MainModule.FileName;
  }
 }
 static object CachedImage(){
  object lazy=typeof(HudRuntimeMonitorController).GetField("EmbeddedImage",BindingFlags.Static|BindingFlags.NonPublic).GetValue(null);
  return lazy.GetType().GetProperty("Value").GetValue(lazy,null);
 }
 static void EmbeddedFailureFixture(string path,string mode){
  string executable=OwnExecutable(),log=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(path)),mode+".log");
  EmbeddedExternalPack.DllBytes=mode=="bad-export"?new byte[256]:File.ReadAllBytes(path);
  EmbeddedExternalPack.BadLoader=mode=="bad-loader";
  var controller=new HudRuntimeMonitorController(()=>log);
  for(int i=0;i<3;i++){
   string value=controller.Observe(executable,2,build);
   Check(value.Contains(mode=="bad-export"?"DOS header mismatch":"身份校验失败"),"cached component failure gives the same status");
   Check(!HudRuntimeMonitorController.EmbeddedReady,"bad embedded helper reported unavailable");
  }
  Check(EmbeddedExternalPack.DllReads==1&&EmbeddedExternalPack.LoaderReads==1,"bad loader or parser never repeats immutable resource reads");
  controller.Close();
 }
 static string PrepareHelperPath(string fixture){
  string path=Path.Combine(Path.GetDirectoryName(Path.GetFullPath(fixture)),HudBackendResources.Dll.Replace('/','\\'));
  Directory.CreateDirectory(Path.GetDirectoryName(path));File.Copy(fixture,path,true);return path;
 }
 static int RestartTarget(string helper,string ready,string stop){
  module=LoadLibraryW(helper);
  if(module==IntPtr.Zero)return 2;
  try{
   var initialize=(Init)Export("HudMonitorFixtureInit",typeof(Init));
   if(initialize(2)!=0)return 3;
   File.WriteAllText(ready,"ready");
   for(int i=0;i<600;i++){if(File.Exists(stop))return 0;Thread.Sleep(25);}
   return 4;
  }finally{FreeLibrary(module);}
 }
 static void ObserveNewTargetProcess(HudRuntimeMonitorController controller,string executable,string directory){
  string ready=Path.Combine(directory,"restart-target.ready"),stop=Path.Combine(directory,"restart-target.stop");
  foreach(string path in new[]{ready,stop})if(File.Exists(path))File.Delete(path);
  string helper=Path.Combine(directory,HudBackendResources.Dll.Replace('/','\\'));
  var start=new ProcessStartInfo(executable,"\""+helper+"\" restart-target \""+ready+"\" \""+stop+"\""){UseShellExecute=false,CreateNoWindow=true};
  using(var child=Process.Start(start)){
   try{
    for(int i=0;i<200&&!File.Exists(ready)&&!child.HasExited;i++)Thread.Sleep(25);
    Check(File.Exists(ready)&&!child.HasExited,"new owned fixture process loaded the audited module");
    GameProcess.Target=new GameProcessEntry{Id=child.Id,StartTicks=child.StartTime.ToUniversalTime().Ticks};
    Check(controller.Observe(executable,2,build).Contains("correction-submitted; visual-unverified"),"same cached exports read restarted process telemetry");
   }finally{
    File.WriteAllText(stop,"stop");
    if(!child.WaitForExit(5000)){child.Kill();child.WaitForExit();}
    foreach(string path in new[]{ready,stop})if(File.Exists(path))File.Delete(path);
   }
   Check(child.ExitCode==0,"owned restart target stopped normally");
  }
  GameProcess.Target=null;
  Check(controller.Observe(executable,2,build).Contains("等待 BF2 启动"),"restart target session ends on process exit");
 }
 static void EffectivePollFixture(string fixture,byte[] image){
  string executable=OwnExecutable(),directory=Path.GetDirectoryName(Path.GetFullPath(fixture)),log=Path.Combine(directory,"controller-poll.log");
  if(File.Exists(log))File.Delete(log);
  EmbeddedExternalPack.DllBytes=image;
  var controller=new HudRuntimeMonitorController(()=>log);
  Reset(2);
  object first=null;
  for(int i=0;i<10;i++){
   string value=controller.Observe(executable,2,build);
   Check(value.Contains("correction-submitted; visual-unverified"),"effective poll "+i+" reads real in-process native telemetry");
   object current=CachedImage();
   if(i==0)first=current;
   Check(Object.ReferenceEquals(first,current),"poll "+i+" reuses the one parsed export result");
  }
  Check(EmbeddedExternalPack.DllReads==1&&EmbeddedExternalPack.LoaderReads==1,"ten valid polls validate embedded DLL and loader once each");
  Check(GameProcess.Inspections==10,"all ten valid polls still inspect the target");
  Corrupt(3,88,unchecked((uint)Environment.TickCount-6000));
  Check(controller.Observe(executable,2,build).Contains("render-sample-stale"),"cached exports do not cache sample freshness");
  var original=GameProcess.Target;GameProcess.Target=null;
  Check(controller.Observe(executable,2,build).Contains("等待 BF2 启动"),"stopped target closes the current session");
  GameProcess.Target=new GameProcessEntry{Id=original.Id,StartTicks=original.StartTicks+TimeSpan.TicksPerSecond};
  Check(controller.Observe(executable,2,build).Contains("已拒绝读取"),"changed creation time is rejected independently of cached metadata");
  ObserveNewTargetProcess(controller,executable,directory);
  GameProcess.Target=original;Reset(2);
  Check(controller.Observe(executable,2,build).Contains("correction-submitted; visual-unverified"),"new observation after process loss rebinds and reads");
  int binds=0;foreach(string line in File.ReadAllLines(log))if(line.Contains("stage=host-bind"))binds++;
  Check(binds==3,"each process identity receives one independent binding");
  Check(FreeLibrary(module),"unload the matching fixture helper");
  module=IntPtr.Zero;
  string wrong=Path.Combine(directory,"different-location","HudCorrective.dll");
  Directory.CreateDirectory(Path.GetDirectoryName(wrong));File.Copy(fixture,wrong,true);module=LoadLibraryW(wrong);
  Check(module!=IntPtr.Zero,"load a same-name helper from the wrong owned directory");
  Check(controller.Observe(executable,2,build).Contains("路径与本次安装不符"),"live module path is checked after the cached export lookup");
  Check(EmbeddedExternalPack.DllReads==1&&EmbeddedExternalPack.LoaderReads==1,"process, module, and sample transitions keep the verified component metadata");
  controller.Close();
  Check(controller.Observe(executable,2,build)==null,"closed monitor cannot create a late session");
 }
 public static int Main(string[] args){
  if(args.Length==4&&args[1]=="restart-target")return RestartTarget(args[0],args[2],args[3]);
  if(args.Length==2){EmbeddedFailureFixture(args[0],args[1]);return 0;}
  if(args.Length!=1)throw new ArgumentException("one isolated native fixture DLL path required");
  Check(IntPtr.Size==4,"x86 test process");byte[] image=File.ReadAllBytes(args[0]);object parsed=Inspect(image);
  rva1=Field(parsed,"MonitorRva");rva2=Field(parsed,"MonitorV2Rva");rva3=Field(parsed,"MonitorV3Rva");
  Check(rva1!=0&&rva2!=0&&rva3!=0,"production export parser resolves V1 V2 V3 DATA");
  var v3=Locate(image,"HudMonitorPageV3");var v2=Locate(image,"HudMonitorPageV2");var v1=Locate(image,"HudMonitorPageV1");
  var mutated=(byte[])image.Clone();Put32(mutated,v3.FunctionSlot,v3.ImageSize-1);BadExport(mutated,"V3 page range outside image rejects");
  mutated=(byte[])image.Clone();Put32(mutated,v3.FunctionSlot,v3.ExportRva+1);BadExport(mutated,"V3 forwarded export rejects");
  mutated=(byte[])image.Clone();Put32(mutated,v2.NameSlot,U32(image,v3.NameSlot));BadExport(mutated,"duplicate V3 name rejects");
  mutated=(byte[])image.Clone();mutated[v3.NameRaw]=(byte)'X';Check(Field(Inspect(mutated),"MonitorV3Rva")==0,"absent V3 permits explicit legacy fallback");
  mutated=(byte[])image.Clone();mutated[v1.NameRaw]=(byte)'X';BadExport(mutated,"missing required V1 export rejects");
  module=LoadLibraryW(PrepareHelperPath(args[0]));Check(module!=IntPtr.Zero,"load own fixture DLL");
  try {
   imageBase=unchecked((uint)module.ToInt32());
   Check(unchecked((uint)GetProcAddress(module,"HudMonitorPageV3").ToInt32())==imageBase+rva3,"parsed V3 RVA equals actual data export");
   init=(Init)Export("HudMonitorFixtureInit",typeof(Init));reject=(Reject)Export("HudMonitorFixtureReject",typeof(Reject));
   word=(Word)Export("HudMonitorFixtureWord",typeof(Word));sequence=(Sequence)Export("HudMonitorFixtureSequence",typeof(Sequence));nativeRead=(NativeRead)Export("HudMonitorFixtureNativeRead",typeof(NativeRead));
   pid=GetCurrentProcessId();process=OpenProcess(0x1010,false,pid);Check(process!=null&&!process.IsInvalid,"open only self VM_READ");
   FileTime a,b,c,d;Check(GetProcessTimes(process,out a,out b,out c,out d),"read own creation identity");creation=((ulong)a.High<<32)|a.Low;
   Reset(0);var sample=Good(3);Check(sample.State=="installed; no-draw-observed","native installed does not imply draw");
   Check(sample.V3Data.Length==1888&&sample.V2Data.Length==1344&&sample.Data.Length==976,"native-host exact versioned lengths");
   Check(sample.ShaderDetailSummary().Contains("shaderDetail=v3")&&sample.ShaderReasonMask==0,"known empty V3 shader detail");
   Check(Good(2).ShaderDetailSummary()=="shaderDetail=unknown-v2","actual V2 fallback has unknown shader detail");
   Check(Good(1).ShaderDetailSummary()=="shaderDetail=unknown-v1","actual V1 fallback has unknown shader detail");
   Check(word(0,4,3)==0,"fixture transaction v3");Good(3);
   Check(word(0,4,4)==0,"fixture unknown transaction version");BadRead(3,"transaction-version-mismatch");
   Reset(1);Check(Good(3).State=="draw-observed; no-correction-submitted","native draw does not imply correction");
   Reset(2);Check(Good(3).State=="correction-submitted; visual-unverified","native submission remains visually unverified");
   string[] mapPolicies={"map-height-preserving","map-fullscreen-preserved","map-receipt-preserved"};
   for(uint decision=12;decision<=14;++decision){Reset(decision);sample=Good(3);
    Check(sample.MapData!=null&&sample.MapSummary().Contains("policy="+mapPolicies[decision-12])&&sample.MapSummary().Contains("fast6=1 slow3=1"),"actual native map receipt decodes decision "+decision);
   }
   ControllerLogFixture(Path.GetDirectoryName(Path.GetFullPath(args[0])));
   SeedFailure();sample=Good(3);
   Check(sample.ShaderDetailSummary().Contains("only_vs_1_1_or_3_0_supported")&&sample.ShaderDetailSummary().Contains("version0xfffe0200"),"real inspect error reaches Host log formatter");
   Check(U64(sample.V3Data,1512+8)==0x100000007UL&&U32(sample.V3Data,1512+20)==3&&U32(sample.V3Data,1512+52)==5,"same candidate generation reason and finite snippet");
   Check(nativeRead()==1,"native seqlock reader sees same real page");
   Check(reject(1,5)==0,"second shader rejection reason");sample=Good(3);
   Check(U64(sample.V3Data,1352+8*3)==1&&U64(sample.V3Data,1352+8*5)==1&&U32(sample.V3Data,1512+20)==3&&U64(sample.V3Data,1512+8)==0x100000007UL,"first failure retained while histogram accumulates");
   Check(reject(2,3)==0,"canvas reason independent");sample=Good(3);Check(U32(sample.V3Data,1512+188+184)==1,"canvas first failure independently recorded");
   Reset(0);Corrupt(3,1344,1884);BadRead(3,"v3-schema-mismatch");
   Reset(0);Corrupt(3,1348,4);BadRead(3,"v3-schema-mismatch");Check(nativeRead()==0,"native rejects unknown V3 schema");
   Reset(0);Corrupt(3,980,3);BadRead(3,"v2-schema-mismatch");
   Reset(0);Corrupt(3,12,7);BadRead(3,"protocol-mismatch");
   Reset(0);Corrupt(3,16,pid+1);BadRead(3,"process-identity-mismatch");
   Reset(0);Corrupt(3,20,a.Low^1);BadRead(3,"process-identity-mismatch");
   Reset(0);Corrupt(3,48,0xac);BadRead(3,"build-mismatch");
   Reset(0);Check(sequence(3,1)==0,"odd self sequence");BadRead(3,"publication-in-progress");Check(nativeRead()==0,"native odd sequence rejects");
   SeedFailure();Corrupt(3,1512+52,9);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();Corrupt(3,1512+48,6);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();Corrupt(3,1512+44,5);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();Corrupt(3,1512+28,4097);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();Corrupt(3,1512+184,0);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();Corrupt(3,1512+88,0x0a646162);BadRead(3,"v3-shader-detail-invalid");
   SeedFailure();for(uint i=0;i<96;i+=4)Corrupt(3,1512+88+i,0x61616161);BadRead(3,"v3-shader-detail-invalid");
   Reset(0);Corrupt(3,1352,1);BadRead(3,"v3-shader-detail-invalid");
   Reset(0);Corrupt(2,980,3);BadRead(2,"v2-schema-mismatch");
   Reset(0);Check(sequence(1,1)==0,"odd legacy sequence");BadRead(1,"publication-in-progress");
   EffectivePollFixture(args[0],image);
   MonitorObservationTests.Run();
   Console.WriteLine("HUD_MONITOR_NATIVE_HOST_SELF_READ_TESTS="+passed);return 0;
  } finally {if(process!=null)process.Dispose();if(module!=IntPtr.Zero)FreeLibrary(module);}
 }
}

// Only the fixture's own process and owned resources are returned. The actual
// controller still opens and verifies the process, its module, and telemetry.
namespace BF2Patcher {
 internal static class TargetPath {internal static string Resolve(string p){return Path.GetFullPath(p);}internal static bool Same(string a,string b){return String.Equals(a,b,StringComparison.OrdinalIgnoreCase);}}
 internal sealed class GameProcessEntry {internal int Id;internal long StartTicks;}
 internal sealed class GameProcessState {internal List<int> Unknown=new List<int>();internal List<GameProcessEntry> Matches=new List<GameProcessEntry>();}
 internal static class GameProcess {
  internal static GameProcessEntry Target;
  internal static int Inspections;
  internal static GameProcessState Inspect(string path){
   if(!TargetPath.Same(path,Assembly.GetExecutingAssembly().Location))throw new InvalidOperationException("only the fixture process may be observed");
   Inspections++;var result=new GameProcessState();if(Target!=null)result.Matches.Add(Target);return result;
  }
 }
 internal static class HudBackendResources {internal const string Dll="BF2OE/bin/hud/HudCorrective.dll";}
 internal static class EmbeddedExternalPack {
  internal static int DllReads,LoaderReads;
  internal static byte[] DllBytes;
  internal static bool BadLoader;
  internal static byte[] Read(string name,string hash,int length){
   if(name=="BF2OE.HudCorrective.dll"&&hash==HudProductComponentInfo.DllSHA256&&length==HudProductComponentInfo.DllLength){DllReads++;return DllBytes;}
   if(name=="BF2OE.HudCorrectiveLoader.exe"&&hash==HudProductComponentInfo.LoaderSHA256&&length==HudProductComponentInfo.LoaderLength){
    LoaderReads++;if(BadLoader)throw new InvalidDataException("test loader identity mismatch");return new byte[]{0};
   }
   throw new InvalidOperationException("unexpected test resource identity");
  }
 }
 internal static class HudProductComponentInfo {
  internal const string DllSHA256="fixture-dll",LoaderSHA256="fixture-loader";
  internal const int DllLength=10,LoaderLength=20;
 }
}
