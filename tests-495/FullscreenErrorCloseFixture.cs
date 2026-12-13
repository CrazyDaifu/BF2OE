using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32.SafeHandles;

namespace BF2Patcher {
    public static class FullscreenErrorCloseFixture {
        static T Field<T>(object owner,string name){
            return (T)owner.GetType().GetField(name,BindingFlags.Instance|BindingFlags.NonPublic).GetValue(owner);
        }
        static void Require(bool ok,string detail){if(!ok)throw new InvalidOperationException(detail);}
        static int Stops(string log){
            return File.Exists(log)?File.ReadAllLines(log).Count(line=>line.Contains("\"Kind\":\"monitor_stop\"")):0;
        }
        static object Exercise(string root,string scenario,bool baseline){
            Directory.CreateDirectory(root);
            string path=Path.Combine(root,"OwnedDiagnosticTarget"+Guid.NewGuid().ToString("N")+".exe");
            File.WriteAllBytes(path,new byte[]{1});
            bool isIdle=scenario=="idle",direct=scenario=="dispose",logFailure=scenario=="log-failure";
            int heartbeats=0;long dispatchMs=-1;
            bool requested=false,deferred=false,finalizedAtFormClosed=false,failedLogWrite=false;
            string log;
            SafeWaitHandle stopHandle;
            using(var occupied=new ManualResetEventSlim())
            using(var form=new FullscreenErrorForm(path,Path.Combine(root,"reports")))
            using(var timer=new System.Windows.Forms.Timer{Interval=25}){
                form.ShowInTaskbar=false;form.Opacity=0;form.StartPosition=FormStartPosition.Manual;form.Location=Point.Empty;
                var controller=Field<FullscreenErrorController>(form,"controller");
                log=Path.Combine(controller.LogDirectory,"events.jsonl");
                stopHandle=Field<ManualResetEvent>(controller,"stop").SafeWaitHandle;
                controller.Status+=text=>{
                    if(text.StartsWith("正在监视；",StringComparison.Ordinal)){
                        occupied.Set();
                        Thread.Sleep(2000);
                    }else if(text.StartsWith("停止记录写入失败",StringComparison.Ordinal))failedLogWrite=true;
                };
                form.FormClosed+=(s,e)=>finalizedAtFormClosed=stopHandle.IsClosed&&
                    (isIdle||logFailure&&failedLogWrite||Stops(log)==1);
                var watch=Stopwatch.StartNew();
                form.Shown+=(s,e)=>{if(!isIdle)form.StartMonitoring();timer.Start();};
                FileStream logInUse=null;
                try{
                    timer.Tick+=(s,e)=>{
                        if(watch.ElapsedMilliseconds>12000)throw new TimeoutException("Fullscreen monitor fixture did not close.");
                        if(requested){heartbeats++;return;}
                        if(!isIdle&&!occupied.IsSet)return;
                        requested=true;
                        if(logFailure)logInUse=new FileStream(log,FileMode.Open,FileAccess.ReadWrite,FileShare.None);
                        var request=Stopwatch.StartNew();
                        if(scenario=="stop-then-close")form.StopMonitoring();
                        if(direct)form.Dispose();else form.Close();
                        dispatchMs=request.ElapsedMilliseconds;
                        deferred=!form.IsDisposed;
                    };
                    Application.Run(form);
                }finally{if(logInUse!=null)logInUse.Dispose();}
                Require(dispatchMs>=0,"Fixture did not dispatch close.");
                if(baseline)Require(dispatchMs>=1400&&!deferred&&!finalizedAtFormClosed,"Expected legacy join timeout and premature form close.");
                else{
                    Require(dispatchMs<500,"Closing blocked the UI thread.");
                    if(direct)Require(!deferred,"Direct dispose should release the form immediately.");
                    else if(isIdle)Require(!deferred&&finalizedAtFormClosed,"An idle form should close immediately.");
                    else Require(deferred&&heartbeats>=10&&finalizedAtFormClosed,"The window closed before monitor finalization or blocked its message loop.");
                }
            }
            Require(SpinWait.SpinUntil(()=>stopHandle.IsClosed,5000),"Stop handle was not reclaimed.");
            Require(!logFailure&&Stops(log)==(isIdle?0:1)||logFailure&&failedLogWrite,"Unexpected final monitor log.");
            return new{scenario,dispatchMs,heartbeats,deferred,finalizedAtFormClosed};
        }
        static void Restart(string root){
            Directory.CreateDirectory(root);
            string path=Path.Combine(root,"OwnedDiagnosticRestart"+Guid.NewGuid().ToString("N")+".exe");
            File.WriteAllBytes(path,new byte[]{1});
            using(var controller=new FullscreenErrorController(path,Path.Combine(root,"reports"))){
                var stopHandle=Field<ManualResetEvent>(controller,"stop").SafeWaitHandle;
                string log=Path.Combine(controller.LogDirectory,"events.jsonl");
                controller.Start();controller.Stop();
                Require(SpinWait.SpinUntil(()=>!controller.IsRunning,5000)&&!stopHandle.IsClosed&&Stops(log)==1,"First stop did not leave a reusable controller.");
                controller.Start();controller.Stop();
                Require(SpinWait.SpinUntil(()=>!controller.IsRunning,5000)&&!stopHandle.IsClosed&&Stops(log)==2,"Restart did not append a second stop record.");
                controller.Dispose();controller.Dispose();
                Require(stopHandle.IsClosed&&Stops(log)==2,"Repeated dispose changed the completed sessions.");
            }
        }
        public static string Run(string root,bool baseline){
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var cases=new List<object>{Exercise(Path.Combine(root,"close"),"close",baseline)};
            if(!baseline){
                foreach(string scenario in new[]{"stop-then-close","idle","dispose","log-failure"})
                    cases.Add(Exercise(Path.Combine(root,scenario),scenario,false));
                Restart(Path.Combine(root,"restart"));
            }
            return PatchEngine.Serializer().Serialize(cases);
        }
    }
}
