using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class HudMonitorLifecycleFixture {
        const BindingFlags Private=BindingFlags.Instance|BindingFlags.NonPublic;
        static T Field<T>(object owner,string name){return (T)owner.GetType().GetField(name,Private).GetValue(owner);}
        static void Require(bool condition,string message){if(!condition)throw new InvalidOperationException(message);}

        static object Exercise(string directory, bool close, bool baseline,bool retargetDuringRead=false){
            Directory.CreateDirectory(directory);
            var oldLog=Path.Combine(directory,"old.log");var newLog=Path.Combine(directory,"new.log");
            var held=new ManualResetEventSlim();
            var finished=new ManualResetEventSlim();
            var engine=FeatureEngine.Embedded();
            string oldPath=Path.Combine(directory,"selected","BF2.exe"),newPath=Path.Combine(directory,"other","BF2.exe");
            Directory.CreateDirectory(Path.GetDirectoryName(oldPath));Directory.CreateDirectory(Path.GetDirectoryName(newPath));
            var stock=EmbeddedStock.Read();File.WriteAllBytes(oldPath,stock);File.WriteAllBytes(newPath,stock);
            long dispatchMs=-1;int callbacks=0;bool deferred=false,newBindProven=false;
            using(engine.Store)
            using(held)
            using(finished)
            using(var form=new MainForm(engine,oldPath))
            using(var timer=new System.Windows.Forms.Timer{Interval=25}){
                form.ShowInTaskbar=false;form.Opacity=0;form.StartPosition=FormStartPosition.Manual;form.Location=Point.Empty;
                var monitor=Field<HudRuntimeMonitorController>(form,"hudRuntimeMonitor");
                var observation=Field<MonitorObservation>(form,"hudObservation");
                var status=Field<Label>(form,"hudRuntimeStatus");
                var refresh=Field<Button>(form,"hudMonitorRefresh");
                var target=Field<ComboBox>(form,"target");
                var begin=typeof(HudRuntimeMonitorController).GetMethod("BeginSession",Private);
                var drain=typeof(MainForm).GetMethod("EndChangedHudSession",Private);
                var read=typeof(MainForm).GetMethod("ReadMonitor",Private);
                var gate=Field<object>(monitor,"observeGate");
                begin.Invoke(monitor,new object[]{"old",oldLog,"session=old"});
                Action stall=()=>{
                    lock(gate){
                        held.Set();
                        Thread.Sleep(2000);
                    }
                    finished.Set();
                };
                var watch=Stopwatch.StartNew();
                form.Shown+=(s,e)=>{
                    if(close||retargetDuringRead)read.Invoke(form,new object[]{observation,refresh,status,new Func<long,string>(_=>{stall();return "old observation";}),
                        new Func<Exception,string>(error=>error.Message),new Action(()=>drain.Invoke(form,null))});
                    else ThreadPool.QueueUserWorkItem(_=>stall());
                    timer.Start();
                };
                timer.Tick+=(s,e)=>{
                    if(dispatchMs<0&&held.IsSet){
                        var dispatch=Stopwatch.StartNew();
                        if(close){form.Close();deferred=!form.IsDisposed;}
                        else{
                            target.Text=newPath;
                            if(retargetDuringRead){target.Text=oldPath;target.Text=newPath;}
                        }
                        dispatchMs=dispatch.ElapsedMilliseconds;
                        return;
                    }
                    if(dispatchMs>=0&&!finished.IsSet)callbacks++;
                    if(!close&&!newBindProven&&finished.IsSet&&!observation.Busy&&File.ReadAllText(oldLog).Contains("stage=session-end")){
                        Require(!status.Text.Contains("old observation"),"old HUD state was published against the new owner");
                        begin.Invoke(monitor,new object[]{"new",newLog,"session=new"});
                        newBindProven=true;
                        form.Close();
                    }else if(watch.ElapsedMilliseconds>12000)throw new TimeoutException("HUD lifecycle fixture did not settle.");
                };
                Application.Run(form);
            }
            string[] lines=File.ReadAllLines(oldLog).Where(line=>line.Contains("stage=session-end")).ToArray();
            string reason=close?"modifier-disposed":"mode-or-target-changed";
            Require(lines.Length==1&&lines[0].Contains("reason="+reason)&&lines[0].Contains("session=old"),"old session end reason or identity changed");
            if(!close)Require(newBindProven&&File.ReadAllLines(newLog).Count(line=>line.Contains("stage=session-end")&&line.Contains("reason=modifier-disposed"))==1,
                "new session did not stay bound until form close");
            if(baseline)Require(dispatchMs>1500&&callbacks==0,"synchronous HUD baseline did not block");
            else Require(dispatchMs<500&&callbacks>=10&&(!close||deferred),"HUD lifecycle blocked or closed before its log settled");
            return new{scenario=close?"close":retargetDuringRead?"retarget-during-read":"retarget",dispatchMs,callbacks,deferred};
        }
        public static string Run(string root,bool baseline){
            HostOperationTiming.VerificationLogDirectory=root;
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var cases=new System.Collections.Generic.List<object>{
                Exercise(Path.Combine(root,"close"),true,baseline),
                Exercise(Path.Combine(root,"retarget"),false,baseline)
            };
            if(!baseline)cases.Add(Exercise(Path.Combine(root,"retarget-during-read"),false,false,true));
            return PatchEngine.Serializer().Serialize(cases);
        }
    }
}
