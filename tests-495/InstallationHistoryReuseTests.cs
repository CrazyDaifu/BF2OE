using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace BF2Patcher {
    public static class InstallationHistoryReuseTests {
        internal static int Passes, Descriptors, Events;

        static void Require(bool condition,string message) {
            if(!condition)throw new InvalidOperationException(message);
        }
        static string PathIn(string root,string relative) {
            return Path.Combine(root,relative.Replace('/',Path.DirectorySeparatorChar));
        }
        static void SeedHistory(string exe,int memberCount) {
            var binding=InstallationBinding.Read(exe);
            using(var held=new InstallationLock(binding)) {
                string id=Guid.NewGuid().ToString("N");
                const string transactions="BF2-Patcher-Backups/transactions";
                string relative=transactions+"/"+id;
                string directory=PathIn(binding.Root,relative);
                WindowsFileOps.EnsureDirectory(binding,relative);
                var original=WindowsFileOps.Read(exe,128*1024*1024);
                var saved=WindowsFileOps.WriteNew(Path.Combine(directory,"before-"+memberCount.ToString("D4")+".bin"),File.ReadAllBytes(exe),null,null,false);
                var participants=new List<ParticipantDescriptor>();
                for(int i=0;i<=memberCount;i++) {
                    bool isExe=i==memberCount;
                    string number=i.ToString("D4");
                    string parent=isExe?"":AiServiceResources.Root+"/";
                    participants.Add(new ParticipantDescriptor {
                        Id="p"+number, Role=isExe?"exe":"resource", Action="replace",
                        RelativePath=isExe?"BF2.exe":parent+"fixture-"+number+".bin",
                        BackupName=relative+"/before-"+number+".bin",
                        StageName=parent+".bf2nm-"+id+"-"+number+"-after.tmp",
                        Before=new FileSnapshot{Exists=false}, After=original,
                        Backup=isExe?saved:new FileSnapshot{Exists=false}, Retention="retain"
                    });
                }
                var descriptor=new TransactionDescriptor {
                    Schema=1, TransactionId=id, CreatedUtc=DateTime.UtcNow.ToString("o"), OutputKind="current",
                    Participants=participants.ToArray(), Binding=binding,
                    TransactionDirectoryIdentity=WindowsFileOps.DirectoryIdentity(directory),
                    Directories=new[]{"BF2-Patcher-Backups",transactions}.Select(p=>new DirectoryProof {
                        RelativePath=p,Identity=WindowsFileOps.DirectoryIdentity(PathIn(binding.Root,p))
                    }).ToArray()
                };
                var journal=TransactionJournal.Create(binding,relative,descriptor,null);
                journal.Append("PREPARED",TransactionJournal.Empty());
                foreach(var member in participants) {
                    journal.Append("INTENT",TransactionJournal.Payload(member.Id));
                    journal.Append("APPLIED",TransactionJournal.Payload(member.Id));
                }
                journal.Append("COMMITTED",TransactionJournal.Empty());
            }
        }

        public static void Seed(string root,int members) {
            Directory.CreateDirectory(root);
            string exe=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(exe,EmbeddedStock.Read());
            for(int i=0;i<AudioEnhancementComponents.Paths.Length;i++) {
                string file=PathIn(root,AudioEnhancementComponents.Paths[i]);
                Directory.CreateDirectory(Path.GetDirectoryName(file));
                File.WriteAllBytes(file,AudioEnhancementComponents.Read(i));
            }
            var source=FeatureEngine.Embedded();
            try {
                var engine=new FeatureEngine(source.Catalog,path=>{});
                var binding=InstallationBinding.Read(exe);
                PythonRuntimeUpgradeService.InstallForTests(exe,current=>engine.RebuildForPythonRoute(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                var inspection=engine.InspectFile(exe);
                Require(inspection.Supported&&!inspection.RequiresRebuild,"Python setup did not leave a current, supported EXE.");
            } finally {source.Store.Dispose();}
            SeedHistory(exe,members);
        }

        public static string Measure(string root,string mode) {
            string exe=Path.Combine(root,"BF2.exe");
            if(mode=="maintain")File.Delete(PathIn(root,PythonRuntimeContract.DiceFile));
            var source=FeatureEngine.Embedded();
            try {
                int guards=0;
                var engine=new FeatureEngine(source.Catalog,path=>guards++);
                var inspected=engine.InspectFile(exe);
                Require(inspected.Supported&&!inspected.RequiresRebuild,"Expected a current image before measurement.");
                var desired=inspected.Config.Clone();
                desired.CustomKitBackgroundOpacity=desired.CustomKitBackgroundOpacity==50?51:50;
                Passes=Descriptors=Events=0;
                var timer=Stopwatch.StartNew();
                var result=mode=="restore"?engine.RestoreOriginal(engine.PreviewOriginalRestore(exe)):engine.ChangeFileSettings(exe,desired,inspected.SHA256);
                timer.Stop();
                byte[] image=File.ReadAllBytes(exe);
                Require(result.AfterSHA256==PatchEngine.Hash(image),"Application result did not match the actual target.");
                Require(Passes==(mode=="maintain"?2:1),"History was parsed more than once per write epoch.");
                Require(guards>=5,"Process guards were not run for durable writes.");
                if(mode!="restore") {
                    Require(result.Note.Contains("已启用的 Python 2.7 已先通过独立事务维护")== (mode=="maintain"),"Python maintenance result did not match the fixture mode.");
                    if(mode=="maintain")Require(File.Exists(PathIn(root,PythonRuntimeContract.DiceFile)),"Independent maintenance did not restore the owned Python file.");
                    Require(SettingsRegistry.Equal(desired,SettingsRecord.Read(image).Copy()),"Applied settings differ from the expected configuration.");
                    Require(result.Backup==null,"An ordinary settings commit kept a new EXE backup.");
                    Require(AudioEnhancementComponents.Paths.All(path=>File.Exists(PathIn(root,path))),"The unowned audio group was removed.");
                } else {
                    Require(PatchEngine.Hash(image)==EmbeddedStock.Sha256,"Restore did not publish exact stock.");
                    Require(!File.Exists(PathIn(root,PythonRuntimeContract.ApplicationManifestFile)),"The owned Python sidecar was not removed.");
                }
                return String.Format(System.Globalization.CultureInfo.InvariantCulture,"{0} passes={1} descriptors={2} events={3} guards={4} elapsed_ms={5:F1}",mode,Passes,Descriptors,Events,guards,timer.Elapsed.TotalMilliseconds);
            } finally {source.Store.Dispose();}
        }

        static string SeedStock(string root) {
            Directory.CreateDirectory(root);
            string exe=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(exe,EmbeddedStock.Read());
            return exe;
        }
        static ParticipantRequest ReplaceExe(InstallationBinding binding) {
            return new ParticipantRequest("exe",binding.SelectedName,
                WindowsFileOps.Read(binding.Target,128*1024*1024),EmbeddedStock.Read(),null,null,false);
        }
        static void RequireRejected(Action action,string message) {
            try{action();}catch(InvalidOperationException){return;}
            throw new InvalidOperationException(message);
        }
        static void CheckPendingReclassified(string root) {
            var binding=InstallationBinding.Read(SeedStock(root));
            const string relative="BF2OE.resources.zip";
            string path=PathIn(root,relative);
            File.WriteAllText(path,"original resource");
            var before=WindowsFileOps.Read(path,256*1024*1024);
            bool armed=true;
            using(var held=new InstallationLock(binding)) {
                var coordinator=new TransactionCoordinator(held,point=>{
                    if(armed&&point=="after-replace:p0000")throw new TransactionTestCrash(point);
                },target=>{});
                bool crashed=false;
                var request=new ParticipantRequest("resource",relative,before,new byte[]{3,2,1},null,null,false);
                try{coordinator.Execute(binding,new[]{request,ReplaceExe(binding)},"current",null,null,null);}
                catch(TransactionTestCrash){crashed=true;}
                Require(crashed,"The resource replacement interruption did not happen.");
                armed=false;
                File.Move(path,path+".fixture-after");
                File.WriteAllText(path,"external user change");
                Passes=0;
                Require(coordinator.RecoverPending(binding).Count==0&&File.ReadAllText(path)=="external user change","Recovery overwrote a third-party change.");
                File.Move(path,path+".fixture-third");
                File.Move(path+".fixture-after",path);
                var changed=coordinator.RecoverPending(binding);
                Require(Passes==1&&changed.ContainsKey(relative),"The session did not reclassify an unresolved transaction against live files.");
                Require(before.Same(WindowsFileOps.Read(path,256*1024*1024),false),"Pending resource recovery failed to restore its original state.");
            }
        }
        public static string CheckFaults(string root) {
            var binding=InstallationBinding.Read(SeedStock(Path.Combine(root,"owner")));
            var foreign=InstallationBinding.Read(SeedStock(Path.Combine(root,"foreign")));
            var before=WindowsFileOps.Read(binding.Target,128*1024*1024);
            TransactionCoordinator coordinator;
            bool interrupt=true;
            using(var held=new InstallationLock(binding)) {
                coordinator=new TransactionCoordinator(held,point=>{
                    if(interrupt&&point=="after-replace:p0000")throw new TransactionTestCrash(point);
                },path=>{});
                Passes=Descriptors=Events=0;
                coordinator.RecoverPending(binding);
                RequireRejected(()=>coordinator.ReadVerifiedHistory(foreign),"An unrelated installation read another lock's history.");
                Require(!coordinator.ReadVerifiedHistory(binding).Any(),"The empty installation already has a verified transaction.");
                bool crashed=false;
                try{coordinator.Execute(binding,new[]{ReplaceExe(binding)},"current",null,null,null);}
                catch(TransactionTestCrash){crashed=true;}
                Require(crashed&&Passes==1,"Expected an interrupted write after one verified replay.");
                interrupt=false;
                bool validated=false;
                var changed=coordinator.RecoverPending(binding,relative=>validated=relative==binding.SelectedName);
                Require(Passes==2&&Descriptors==1&&Events==2,"The same coordinator failed to re-verify the new pending journal.");
                Require(validated&&changed.ContainsKey(binding.SelectedName),"Recovery failed to require the caller's pending-target validation.");
                Require(before.Same(WindowsFileOps.Read(binding.Target,128*1024*1024),false),"Pending recovery did not restore complete file data and metadata.");
                Require(coordinator.ReadVerifiedHistory(binding).Single().Terminal=="ROLLED_BACK","The verified replay did not reflect recovery.");
                Require(Passes==2,"Reading a recovered journal repeated the history replay.");
                var committed=coordinator.Execute(binding,new[]{ReplaceExe(binding)},"current",null,null,null);
                Require(committed.Success&&Passes==2,"A recovered history did not authorize the next guarded commit.");
                var verified=coordinator.ReadVerifiedHistory(binding);
                Require(verified.Count()==2&&verified.Single(j=>j.Terminal=="COMMITTED").Descriptor.TransactionId==committed.TransactionId&&Passes==3,
                    "Re-verification did not include exactly the new committed transaction.");
                Require(coordinator.ReadVerifiedHistory(binding).Count(j=>j.Terminal=="COMMITTED")==1&&Passes==3,
                    "A second lock-local query repeated the verified replay.");
            }
            RequireRejected(()=>coordinator.RecoverPending(binding),"A disposed lock was treated as a verified history scope.");
            using(var replacement=new InstallationLock(binding)) {
                RequireRejected(()=>coordinator.ReadVerifiedHistory(binding),"A different lock lifetime revived stale replay state.");
            }
            CheckPendingReclassified(Path.Combine(root,"reclassify"));
            return "faults: cross-install and expired scope refused; pending rollback, replay invalidation, committed history and live pending reclassification verified";
        }
    }
}
