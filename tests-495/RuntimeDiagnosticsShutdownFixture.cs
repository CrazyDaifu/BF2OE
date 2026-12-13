using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32.SafeHandles;

namespace BF2Patcher {
    public static class RuntimeDiagnosticsShutdownFixture {
        const BindingFlags PrivateInstance=BindingFlags.Instance|BindingFlags.NonPublic;
        static FieldInfo Field(object instance,string name){
            return instance.GetType().GetField(name,PrivateInstance);
        }
        static T Read<T>(object instance,string name){return (T)Field(instance,name).GetValue(instance);}
        static void Set(object instance,string name,object value){Field(instance,name).SetValue(instance,value);}
        static void Require(bool passed,string message){if(!passed)throw new Exception("Runtime diagnostics shutdown: "+message);}
        static Thread Start(ThreadStart run){
            var thread=new Thread(run){IsBackground=true};thread.Start();return thread;
        }
        static void PumpUntil(Func<bool> ready,string step){
            var clock=Stopwatch.StartNew();
            while(!ready()&&clock.ElapsedMilliseconds<6000){Application.DoEvents();Thread.Sleep(5);}
            Require(ready(),step);
        }
        static void PumpFor(int milliseconds){
            var clock=Stopwatch.StartNew();
            while(clock.ElapsedMilliseconds<milliseconds){Application.DoEvents();Thread.Sleep(5);}
        }
        static object Scenario(string directory,string action){
            Directory.CreateDirectory(directory);
            var path=Path.Combine(directory,"BF2.exe");
            File.WriteAllBytes(path,new byte[]{0});
            string exitReport=Path.Combine(directory,"exit-final.json"),
                inputReport=Path.Combine(directory,"input-final.json");
            using(var dialog=new RuntimeDiagnosticsDialog(path,directory))
            using(var releaseSamplers=new ManualResetEvent(false))
            using(var releaseExport=new ManualResetEvent(false))
            using(var exitObserved=new ManualResetEvent(false))
            using(var inputObserved=new ManualResetEvent(false))
            using(var exporterObserved=new ManualResetEvent(false))
            using(var heartbeat=new System.Windows.Forms.Timer{Interval=25}){
                dialog.ShowInTaskbar=false;dialog.Opacity=0;dialog.StartPosition=FormStartPosition.Manual;dialog.Location=Point.Empty;
                var exit=Read<ExitDiagnosticsController>(dialog,"exitController");
                var input=Read<InputFocusDiagnosticsController>(dialog,"inputController");
                var exitStop=Read<ManualResetEvent>(exit,"stop");
                var inputStop=Read<ManualResetEvent>(input,"stop");
                SafeWaitHandle exitHandle=exitStop.SafeWaitHandle,inputHandle=inputStop.SafeWaitHandle;
                bool closed=false,completedOnClose=false;int heartbeats=0;
                long lastTick=0,maxGap=0;
                var clock=Stopwatch.StartNew();
                heartbeat.Tick+=(sender,args)=>{
                    long now=clock.ElapsedMilliseconds;
                    maxGap=Math.Max(maxGap,now-lastTick);lastTick=now;heartbeats++;
                };
                dialog.FormClosed+=(sender,args)=>{
                    completedOnClose=File.Exists(exitReport)&&File.Exists(inputReport)&&exitHandle.IsClosed&&inputHandle.IsClosed;
                    closed=true;
                };
                dialog.Show();Application.DoEvents();
                var exitSampler=Start(()=>{
                    exitStop.WaitOne();exitObserved.Set();
                    if(releaseSamplers.WaitOne(6000))File.WriteAllText(exitReport,"exit stopped");
                });
                var inputSampler=Start(()=>{
                    inputStop.WaitOne();inputObserved.Set();
                    if(!releaseSamplers.WaitOne(6000))return;
                    lock(Read<object>(input,"exportGate")){
                        var exporter=Start(()=>{
                            exporterObserved.Set();
                            if(releaseExport.WaitOne(6000))File.WriteAllText(inputReport,"input stopped");
                        });
                        Set(input,"exportWorker",exporter);
                    }
                });
                Set(exit,"worker",exitSampler);Set(input,"worker",inputSampler);
                long returned;
                try{
                    lastTick=clock.ElapsedMilliseconds;heartbeat.Start();
                    long started=clock.ElapsedMilliseconds;
                    if(action=="direct-dispose")dialog.Dispose();
                    else if(action=="close")dialog.Close();
                    else dialog.StopMonitoring();
                    returned=clock.ElapsedMilliseconds-started;
                    Require(returned<500,"the UI did not return while workers were blocked");
                    PumpUntil(()=>exitObserved.WaitOne(0)&&inputObserved.WaitOne(0),"both stop signals");
                    PumpFor(200);
                    Require(heartbeats>=2,"the UI heartbeat stopped while samplers were blocked");
                    if(action!="direct-dispose")Require(!closed&&!dialog.IsDisposed,"the form closed before samplers finished");
                    releaseSamplers.Set();
                    PumpUntil(()=>exporterObserved.WaitOne(0)&&!dialog.IsMonitoring,"the delayed final exporter was queued");
                    if(action=="stop-then-close"){
                        dialog.StartMonitoring();
                        Require(Object.ReferenceEquals(Read<Thread>(input,"worker"),inputSampler),"a second session started before the final export");
                        dialog.Close();
                    }
                    PumpFor(200);
                    Require(File.Exists(exitReport)&&!File.Exists(inputReport),"the fixture did not isolate the final write");
                    if(action!="direct-dispose"){
                        Require(!closed&&Read<object>(dialog,"stopTask")!=null,"shutdown ended before the exporter");
                        Require(!Read<Button>(dialog,"start").Enabled,"the start button became active during the final export");
                    }
                    releaseExport.Set();
                    if(action=="stop-only"){
                        PumpUntil(()=>Read<object>(dialog,"stopTask")==null&&Read<Button>(dialog,"start").Enabled,"ordinary stop restored controls");
                        Require(!closed&&!dialog.IsMonitoring&&!exitHandle.IsClosed&&!inputHandle.IsClosed,"ordinary stop disposed controllers");
                        dialog.Close();
                    }
                    if(action!="direct-dispose"){
                        PumpUntil(()=>closed,"FormClosed after both reports");
                        Require(completedOnClose,"FormClosed preceded the final report or stop handle cleanup");
                    }
                    PumpUntil(()=>File.Exists(inputReport)&&exitHandle.IsClosed&&inputHandle.IsClosed,"final write and stop handle release");
                }finally{
                    heartbeat.Stop();releaseSamplers.Set();releaseExport.Set();
                    exitSampler.Join(1000);inputSampler.Join(1000);
                    var exporter=Read<Thread>(input,"exportWorker");if(exporter!=null)exporter.Join(1000);
                }
                return new{action,returnedMs=returned,maximumUiGapMs=maxGap,heartbeats,closed,reportsCompleted=true};
            }
        }
        public static string Run(string root){
            var results=new List<object>();
            foreach(string action in new[]{"stop-only","stop-then-close","close","direct-dispose"})
                results.Add(Scenario(Path.Combine(root,action),action));
            return PatchEngine.Serializer().Serialize(results);
        }
    }
}
