using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace BF2Patcher {
    public static class ApplyExeRetentionTests {
        static void Check(bool okay,string message){if(!okay)throw new InvalidOperationException(message);}
        static string Seed(FeatureEngine engine,string root,out OperationResult first){
            Directory.CreateDirectory(root);
            string path=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(path,EmbeddedStock.Read());
            var stock=engine.InspectFile(path);
            first=engine.ChangeFileSettings(path,stock.Config.Clone(),stock.SHA256);
            Check(first.Backup==null,"First apply must clean up its EXE rollback copy.");
            return path;
        }
        static Settings Edited(FeatureInspection preview){
            var desired=preview.Config.Clone();
            desired.CustomKitBackgroundOpacity=desired.CustomKitBackgroundOpacity==49?50:49;
            return desired;
        }
        public static string Measure(string root,int trials){
            var results=new List<double>();
            var engine=FeatureEngine.Embedded();
            using(engine.Store)for(int i=0;i<trials;i++){
                OperationResult first;
                var path=Seed(engine,Path.Combine(root,i.ToString()),out first);
                var preview=engine.InspectFile(path);
                Check(!preview.RequiresRebuild,"Seed should match the current image.");
                var desired=Edited(preview);
                var timer=Stopwatch.StartNew();
                var result=engine.ChangeFileSettings(path,desired,preview.SHA256);
                results.Add(timer.Elapsed.TotalMilliseconds);
                Check(result.Backup==null,"Ordinary settings change must clean up its EXE rollback copy.");
                var refreshed=engine.InspectFile(path);
                Check(refreshed.SHA256==result.AfterSHA256&&SettingsRegistry.Equal(desired,refreshed.Config),"Result must match refreshed target and settings.");
            }
            return PatchEngine.Serializer().Serialize(results);
        }
        static ParticipantDescriptor[] CommittedExeCopies(string path){
            var binding=InstallationBinding.Read(path);
            return TransactionCoordinator.JournalDirectories(binding)
                .Select(dir=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,dir),null))
                .Where(journal=>journal.Terminal=="COMMITTED")
                .SelectMany(journal=>journal.Descriptor.Participants)
                .Where(participant=>TargetPath.Same(participant.RelativePath,binding.SelectedName))
                .ToArray();
        }
        static string ExistingLegacyBackup(string root){
            Directory.CreateDirectory(root);
            string target=Path.Combine(root,"BF2.exe");
            var stock=EmbeddedStock.Read();
            File.WriteAllBytes(target,stock);
            var binding=InstallationBinding.Read(target);
            using(var held=new InstallationLock(binding)){
                var requests=new[]{new ParticipantRequest("exe",binding.SelectedName,WindowsFileOps.Read(target,128*1024*1024),stock,null,null,false)};
                var legacy=new TransactionCoordinator(held,null,path=>{}).Execute(binding,requests,"current",null,null,null);
                Check(legacy.Success,"Legacy fixture must be committed.");
                return WindowsFileOps.ValidateRelative(binding,legacy.Descriptor.Participants[0].BackupName,false);
            }
        }
        public static string Verify(string root,string originalRuntime){
            var engine=FeatureEngine.Embedded();
            using(engine.Store){
                OperationResult first;
                var path=Seed(engine,Path.Combine(root,"current"),out first);
                var binding=InstallationBinding.Read(path);
                foreach(string name in new[]{"dice_py.dll","pylib-2.3.4.zip"})
                    File.Copy(Path.Combine(originalRuntime,name),Path.Combine(binding.Root,name));
                PythonRuntimeUpgradeService.Install(path,true,first.AfterSHA256,
                    image=>engine.RebuildForPythonRoute(image,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,image),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                var preview=engine.InspectFile(path);
                var changed=engine.ChangeFileSettings(path,Edited(preview),preview.SHA256);
                Check(changed.Backup==null,"Settings apply should clean its EXE rollback copy.");
                preview=engine.InspectFile(path);
                Check(engine.ChangeFileSettings(path,preview.Config,preview.SHA256).Backup==null,"Repeated apply should clean its EXE rollback copy.");
                PythonRuntimeUpgradeService.DisablePrivateRoute(path,image=>engine.RebuildForPythonRoute(image,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,image),null));
                preview=engine.InspectFile(path);
                Check(!preview.RequiresRebuild,"Explicit Python restore should produce a current route-free image without a retained EXE copy.");
                var restored=engine.RestoreOriginal(engine.PreviewOriginalRestore(path));
                Check(restored.Backup==null&&PatchEngine.Hash(File.ReadAllBytes(path))==EmbeddedStock.Sha256,"Exact restore reads embedded stock.");
                var copies=CommittedExeCopies(path);
                Check(copies.Length==6&&copies.All(p=>p.Retention=="transient"&&!File.Exists(WindowsFileOps.ValidateRelative(binding,p.BackupName,true))),
                    "All six committed transactions must clean the correct BF2.exe rollback copy.");

                preview=engine.InspectFile(path);
                var changedImage=File.ReadAllBytes(path);
                changedImage[1024]^=1;
                File.WriteAllBytes(path,changedImage);
                bool rejected=false;
                try{engine.ChangeFileSettings(path,Edited(preview),preview.SHA256);}
                catch(IOException ex){rejected=ex.Message.Contains("漂移");}
                Check(rejected&&PatchEngine.Hash(File.ReadAllBytes(path))==PatchEngine.Hash(changedImage),"A changed target must fail fresh verification.");

                string legacyDir=Path.Combine(root,"legacy");
                string legacyBackup=ExistingLegacyBackup(legacyDir);
                var expectedLegacy=WindowsFileOps.Read(legacyBackup,128*1024*1024);
                string legacyPath=Path.Combine(legacyDir,"BF2.exe");
                var legacy=engine.InspectFile(legacyPath);
                Check(engine.ChangeFileSettings(legacyPath,Edited(legacy),legacy.SHA256).Backup==null,"Legacy backups do not alter the new retention policy.");
                Check(expectedLegacy.Same(WindowsFileOps.Read(legacyBackup,128*1024*1024),true),"Existing legacy backups remain in place.");
            }
            return "10 EXE retention, route, legacy backup and target drift checks passed.";
        }
    }
}
