using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

namespace BF2Patcher {
    public static class ResourceLayoutAvailabilityTests {
        const BindingFlags Fields=BindingFlags.NonPublic|BindingFlags.Instance;
        const string Idle="应用所有待修改项",Layout="整理 BF2OE 资源目录";
        static T Field<T>(object owner,string name){return (T)owner.GetType().GetField(name,Fields).GetValue(owner);}
        static void Invoke(MainForm form,string name){typeof(MainForm).GetMethod(name,Fields).Invoke(form,null);}
        static int PackBuilds(HostOperationTiming timing){
            int count;
            Field<Dictionary<string,int>>(timing,"counts").TryGetValue("custom-kit-pack-builds",out count);
            return count;
        }
        static int CountPacks(Action action){
            var timing=new HostOperationTiming("layout-fixture");
            using(timing.EnterWorker())action();
            return PackBuilds(timing);
        }
        static void PumpUntil(Func<bool> ready){
            var clock=Stopwatch.StartNew();
            while(!ready()&&clock.ElapsedMilliseconds<15000){Application.DoEvents();Thread.Sleep(5);}
            if(!ready())throw new TimeoutException("Resource layout fixture did not complete.");
        }
        static void WaitForTarget(MainForm form){
            Application.DoEvents();
            PumpUntil(()=>!Field<bool>(form,"targetReadBusy")&&!Field<bool>(form,"targetReadPending"));
            if(Field<FeatureInspection>(form,"inspection")==null)
                throw new InvalidOperationException(Field<Label>(form,"state").Text);
        }
        public static string Run(string emptyFixtureRoot){
            if(Directory.Exists(emptyFixtureRoot)&&Directory.EnumerateFileSystemEntries(emptyFixtureRoot).Any())
                throw new ArgumentException("Provide an empty, owned fixture directory.");
            string primary=Path.Combine(emptyFixtureRoot,"primary","BF2.exe");
            string alternate=Path.Combine(emptyFixtureRoot,"alternate","BF2.exe");
            Directory.CreateDirectory(Path.GetDirectoryName(primary));
            Directory.CreateDirectory(Path.GetDirectoryName(alternate));
            HostOperationTiming.VerificationLogDirectory=emptyFixtureRoot;
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string report=null;Exception error=null;
            using(var dispatcher=new Form{ShowInTaskbar=false,Opacity=0}){
                dispatcher.Shown+=(s,e)=>{
                    try{report=Verify(primary,alternate);}
                    catch(Exception ex){error=ex;}
                    finally{dispatcher.Close();}
                };
                Application.Run(dispatcher);
            }
            if(error!=null)throw error;
            return report;
        }
        static string Verify(string primary,string alternate){
            var passed=new List<string>();
            Action<bool,string> check=(ok,caseName)=>{
                if(!ok)throw new InvalidOperationException(caseName);
                passed.Add(caseName);
            };
            File.WriteAllBytes(primary,EmbeddedStock.Read());
            File.WriteAllBytes(alternate,EmbeddedStock.Read());
            var engine=FeatureEngine.Embedded();
            using(engine.Store){
                var initial=engine.InspectFile(primary);
                var installed=initial.Config.Clone();
                installed.CustomKitEnabled=true;
                installed.AiEnhancementEnabled=installed.AudioEnhancementEnabled=installed.SmokeEnabled=false;
                installed.HudWidescreenMode=0;
                engine.ChangeFileSettings(primary,installed,initial.SHA256);
                var alternateInitial=engine.InspectFile(alternate);
                engine.ChangeFileSettings(alternate,installed,alternateInitial.SHA256);
                File.Delete(Path.Combine(Path.GetDirectoryName(alternate),ResourcePlanner.CustomKitPack.Replace('/','\\')));
                string pack=Path.Combine(Path.GetDirectoryName(primary),ResourcePlanner.CustomKitPack.Replace('/','\\'));
                var firstPack=File.ReadAllBytes(pack);
                using(var form=new MainForm(engine,primary)){
                    Field<System.Windows.Forms.Timer>(form,"processTimer").Stop();
                    var button=Field<Button>(form,"apply");
                    var draft=Field<Settings>(form,"customKitDraft");
                    var actual=Field<FeatureInspection>(form,"inspection");
                    int x=draft.CustomKitPanelOffsetX;
                    check(!button.Enabled&&button.Text==Idle&&!ResourcePlanner.LayoutPending(actual.Snapshot,actual.Config),"current-pack-no-layout-action");
                    check(CountPacks(()=>{draft.CustomKitPanelOffsetX=x+17;Invoke(form,"UpdateApply");})==0&&
                          button.Enabled&&button.Text==Idle+"（1）","draft-edit-enables-apply-without-packing");
                    actual.Supported=false;
                    Invoke(form,"UpdateApply");
                    check(!button.Enabled,"unsupported-target-blocks-apply");
                    actual.Supported=true;
                    check(CountPacks(()=>{draft.CustomKitPanelOffsetX=x;Invoke(form,"UpdateApply");})==0&&
                          !button.Enabled&&button.Text==Idle,"revert-restores-committed-layout-without-packing");
                    check(CountPacks(()=>{actual.RequiresRebuild=true;Invoke(form,"UpdateApply");})==0&&
                          button.Enabled&&button.Text.StartsWith("升级当前实现"),"upgrade-overrides-layout-without-packing");
                    actual.RequiresRebuild=false;

                    var changed=actual.Config.Clone();
                    changed.CustomKitPanelOffsetX=x+17;
                    check(CountPacks(()=>engine.ChangeFileSettings(primary,changed,actual.SHA256))==1,"real-apply-packs-the-requested-draft-once");
                    var committedPack=File.ReadAllBytes(pack);
                    Invoke(form,"RefreshState");
                    actual=Field<FeatureInspection>(form,"inspection");
                    check(!committedPack.SequenceEqual(firstPack)&&actual.Config.CustomKitPanelOffsetX==x+17&&
                          !button.Enabled&&button.Text==Idle,"committed-image-and-package-read-back-as-current");

                    File.Delete(pack);
                    check(CountPacks(()=>Invoke(form,"RefreshState"))==0&&button.Enabled&&button.Text==Layout,"missing-custom-kit-detected-without-packing");
                    string archive=Path.Combine(Path.GetDirectoryName(primary),"BF2OE","resources","smoke","bf2.zip");
                    Directory.CreateDirectory(Path.GetDirectoryName(archive));
                    File.WriteAllBytes(archive,new byte[]{1});
                    Invoke(form,"ObserveSmokeResources");Invoke(form,"WaitForSmokeObservation");
                    check(button.Enabled&&button.Text==Idle+"（1）","dynamic-smoke-pending-takes-precedence");
                    File.Delete(archive);
                    Invoke(form,"ObserveSmokeResources");Invoke(form,"WaitForSmokeObservation");
                    check(button.Enabled&&button.Text==Layout,"dynamic-smoke-clears-to-observed-layout");

                    File.WriteAllBytes(pack,firstPack);
                    Invoke(form,"RefreshState");
                    check(button.Enabled&&button.Text==Layout,"existing-pack-for-old-settings-is-detected");
                    File.WriteAllBytes(pack,committedPack);
                    Invoke(form,"RefreshState");
                    check(!button.Enabled&&button.Text==Idle,"manual-refresh-clears-restored-layout");
                }
            }
            // Simulate the first read by a fresh host with no prepared CustomKit package.
            typeof(ResourcePlanner).GetField("preparedCustomKit",BindingFlags.Static|BindingFlags.NonPublic).SetValue(null,null);
            var startup=new HostOperationTiming("layout-fixture-startup");
            using(var form=new MainForm(primary,startup)){
                form.ShowInTaskbar=false;form.Opacity=0;form.Show();
                Field<System.Windows.Forms.Timer>(form,"processTimer").Stop();
                var target=Field<ComboBox>(form,"target");
                var button=Field<Button>(form,"apply");
                bool idle=Field<FeatureInspection>(form,"inspection")==null;
                WaitForTarget(form);
                check(idle&&PackBuilds(startup)==1&&!button.Enabled&&button.Text==Idle,"async-first-read-checks-cold-committed-layout");
                target.Text=alternate;Invoke(form,"RefreshState");
                check(!button.Enabled,"pending-target-does-not-use-old-layout-eligibility");
                WaitForTarget(form);
                check(button.Enabled&&button.Text==Layout,"alternate-target-publishes-its-missing-layout");
                target.Text=alternate;Invoke(form,"RefreshState");
                target.Text=primary;Invoke(form,"RefreshState");
                WaitForTarget(form);
                check(target.Text==primary&&!button.Enabled&&button.Text==Idle,"superseded-layout-cannot-overwrite-returned-target");
            }
            return PatchEngine.Serializer().Serialize(new{Passed=passed.Count,Cases=passed});
        }
    }
}
