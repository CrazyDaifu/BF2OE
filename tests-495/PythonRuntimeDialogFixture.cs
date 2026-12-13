using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class PythonRuntimeDialogFixture {
        const BindingFlags PrivateInstance=BindingFlags.Instance|BindingFlags.NonPublic;
        delegate bool EnumWindow(IntPtr window,IntPtr parameter);
        [DllImport("user32.dll")]static extern bool EnumThreadWindows(uint thread,EnumWindow callback,IntPtr parameter);
        [DllImport("user32.dll")]static extern IntPtr GetWindow(IntPtr window,uint command);
        [DllImport("user32.dll",CharSet=CharSet.Unicode)]static extern int GetWindowText(IntPtr window,StringBuilder text,int capacity);
        [DllImport("user32.dll")]static extern bool PostMessage(IntPtr window,uint message,IntPtr wparam,IntPtr lparam);
        [DllImport("kernel32.dll")]static extern uint GetCurrentThreadId();

        static object RunOne(string root,string scenario,string originalRuntime=null){
            Directory.CreateDirectory(root);
            string path=Path.Combine(root,"BF2.exe");
            var stock=EmbeddedStock.Read();
            File.WriteAllBytes(path,stock);
            var engine=FeatureEngine.Embedded();
            var binding=InstallationBinding.Read(path);
            int confirmed=0,started=0,delayDone=0,workerThread=0,uiThread=Thread.CurrentThread.ManagedThreadId;
            Action delay=()=>{
                if(Volatile.Read(ref confirmed)==0||Interlocked.CompareExchange(ref started,1,0)!=0)return;
                workerThread=Thread.CurrentThread.ManagedThreadId;
                Thread.Sleep(2000);
                Volatile.Write(ref delayDone,1);
            };
            Func<byte[],byte[]> enable=current=>{
                delay();
                return engine.RebuildForPythonRoute(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
            };
            Func<byte[],byte[]> disable=current=>{delay();return engine.RebuildForPythonRoute(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current),null);};
            if(scenario=="disable"){
                foreach(string name in new[]{"dice_py.dll","pylib-2.3.4.zip"})
                    File.Copy(Path.Combine(originalRuntime,name),Path.Combine(root,name));
                PythonRuntimeUpgradeService.Install(path,true,EmbeddedStock.Sha256,enable);
            }
            string before=PatchEngine.Hash(File.ReadAllBytes(path));
            byte[] external=scenario=="install-drift"?engine.Configure(stock,new Settings{CustomKitBackgroundOpacity=49}):null;
            var watch=Stopwatch.StartNew();
            bool clicked=false,done=false,closeDeferred=false,controlsBusy=false,refreshed=false;
            long start=-1,lastTick=0,maxGap=0;
            string outcome=null;
            using(engine.Store)
            using(var dialog=new PythonRuntimeUpgradeDialog(path,disable,enable))
            using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                dialog.StartPosition=FormStartPosition.Manual;dialog.Location=Point.Empty;dialog.ShowInTaskbar=false;dialog.Opacity=0;
                var install=(Button)typeof(PythonRuntimeUpgradeDialog).GetField("install",PrivateInstance).GetValue(dialog);
                var restore=(Button)typeof(PythonRuntimeUpgradeDialog).GetField("restore",PrivateInstance).GetValue(dialog);
                var refresh=(Button)typeof(PythonRuntimeUpgradeDialog).GetField("refresh",PrivateInstance).GetValue(dialog);
                var cancel=(Button)typeof(PythonRuntimeUpgradeDialog).GetField("cancel",PrivateInstance).GetValue(dialog);
                var action=scenario=="disable"?restore:install;
                dialog.Shown+=(s,e)=>heartbeat.Start();
                heartbeat.Tick+=(s,e)=>{
                    long now=watch.ElapsedMilliseconds;
                    if(start>=0&&outcome==null)maxGap=Math.Max(maxGap,now-lastTick);
                    lastTick=now;
                    if(!clicked&&action.Enabled){clicked=true;dialog.BeginInvoke(new Action(()=>action.PerformClick()));}
                    if(Volatile.Read(ref started)!=0&&Volatile.Read(ref delayDone)==0){
                        controlsBusy=!install.Enabled&&!restore.Enabled&&!refresh.Enabled&&!cancel.Enabled;
                        if(scenario=="close-install"&&!closeDeferred){dialog.Close();closeDeferred=!dialog.IsDisposed&&dialog.UseWaitCursor;}
                    }
                    EnumThreadWindows(GetCurrentThreadId(),(window,ignored)=>{
                        if(GetWindow(window,4)!=dialog.Handle)return true;
                        var caption=new StringBuilder(100);GetWindowText(window,caption,caption.Capacity);
                        string title=caption.ToString();
                        if(start<0&&(title=="Confirm private game Python upgrade"||title=="Disable private Python route")){
                            if(external!=null)File.WriteAllBytes(path,external);
                            start=lastTick=watch.ElapsedMilliseconds;
                            if(scenario!="cancel-install")Volatile.Write(ref confirmed,1);
                            PostMessage(window,0x111,new IntPtr(scenario=="cancel-install"?7:6),IntPtr.Zero);
                        }else if(title=="CPython 2.7"||title=="Python runtime disabled"||title=="CPython upgrade not completed"||title=="Python restore not completed"){
                            outcome=title;Volatile.Write(ref confirmed,0);PostMessage(window,0x10,IntPtr.Zero,IntPtr.Zero);
                        }
                        return true;
                    },IntPtr.Zero);
                    if(start>=0&&!dialog.UseWaitCursor&&refresh.Enabled&&
                        (outcome!=null||scenario=="cancel-install"&&now-start>100)){
                        refreshed=outcome!=null;done=true;dialog.Close();
                    }else if(now>20000)dialog.Close();
                };
                Application.Run(dialog);
                if(dialog.WriteAttempted!=(scenario!="cancel-install"))
                    throw new Exception("The dialog reported the wrong write attempt to its owner.");
            }
            string after=PatchEngine.Hash(File.ReadAllBytes(path));
            bool routed=File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile));
            if(start<0||scenario!="close-install"&&!done)throw new Exception("Python dialog did not settle: "+scenario+" "+outcome);
            if(scenario=="install"&&(before==after||!routed||outcome!="CPython 2.7"||!refreshed))throw new Exception("Install did not finish and refresh.");
            if(scenario=="disable"&&(before==after||routed||outcome!="Python runtime disabled"||!refreshed))throw new Exception("Disable did not finish and refresh.");
            if(scenario=="cancel-install"&&(before!=after||routed||started!=0))throw new Exception("Cancelling changed the target.");
            if(scenario=="install-drift"&&(after!=PatchEngine.Hash(external)||routed||outcome!="CPython upgrade not completed"||started!=0))throw new Exception("Install accepted a different confirmed EXE.");
            if(scenario=="close-install"&&(!closeDeferred||!controlsBusy||!routed||outcome!=null||workerThread==uiThread))throw new Exception("Close interrupted the private runtime installation.");
            return new{scenario,maxUiIntervalMs=maxGap,totalMs=watch.ElapsedMilliseconds-start,workerOffUi=workerThread!=0&&workerThread!=uiThread,controlsBusy,outcome,closeDeferred};
        }
        public static string Measure(string root,string originalRuntime){
            HostOperationTiming.VerificationLogDirectory=root;
            return PatchEngine.Serializer().Serialize(new[]{RunOne(Path.Combine(root,"install"),"install"),RunOne(Path.Combine(root,"disable"),"disable",originalRuntime)});
        }
        public static string ExerciseBoundaries(string root){
            HostOperationTiming.VerificationLogDirectory=root;
            var results=new List<object>();
            foreach(string scenario in new[]{"cancel-install","close-install","install-drift"})results.Add(RunOne(Path.Combine(root,scenario),scenario));
            return PatchEngine.Serializer().Serialize(results);
        }
    }
}
