using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
namespace BF2Patcher {
    internal static class PythonApplyMaintenanceTests {
        static int passed;
        static void Check(bool value,string name){if(!value)throw new Exception("FAIL "+name);passed++;Console.WriteLine("PASS "+name);}
        static void Throws(Action action,string name){try{action();}catch(Exception){passed++;Console.WriteLine("PASS "+name);return;}throw new Exception("FAIL "+name+" (did not throw)");}
        static byte[] ReadEntry(ZipArchive archive,string name){using(var input=archive.GetEntry(name).Open())using(var output=new MemoryStream()){input.CopyTo(output);return output.ToArray();}}
        static Dictionary<string,byte[]> RuntimeBundle(){using(var input=Assembly.GetExecutingAssembly().GetManifestResourceStream(PythonRuntimeContract.BundleResource))using(var archive=new ZipArchive(input,ZipArchiveMode.Read,false))return archive.Entries.ToDictionary(e=>e.FullName,e=>ReadEntry(archive,e.FullName),StringComparer.Ordinal);}
        static byte[] ReadStockExe(string path){using(var input=File.OpenRead(path))using(var gzip=new GZipStream(input,CompressionMode.Decompress))using(var output=new MemoryStream()){gzip.CopyTo(output);return output.ToArray();}}
        static string NewRoot(string basePath,string name){string path=Path.Combine(basePath,name.Substring(0,Math.Min(12,name.Length))+"-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(path);return path;}
        static string[] JournalDirectories(InstallationBinding binding){return TransactionCoordinator.JournalDirectories(binding).ToArray();}
        static TransactionJournal[] ReadJournals(InstallationBinding binding){
            return JournalDirectories(binding).Select(dir=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,dir),null)).ToArray();
        }
        static void CheckCommittedExeCleanup(TransactionJournal journal,string label){
            var exe=journal.Descriptor.Participants.Single(p=>TargetPath.Same(p.RelativePath,journal.Binding.SelectedName));
            Check(journal.Terminal=="COMMITTED"&&exe.Retention=="transient"&&exe.Backup.Exists&&
                !File.Exists(Path.Combine(journal.Binding.Root,exe.BackupName)),label+"-removes-only-the-committed-EXE-backup");
            Check(journal.Descriptor.Participants.Where(p=>!TargetPath.Same(p.RelativePath,journal.Binding.SelectedName))
                .All(p=>p.Retention!="transient"&&(!p.Backup.Exists||File.Exists(Path.Combine(journal.Binding.Root,p.BackupName)))),
                label+"-preserves-existing-companion-backups");
        }
        static void SeedGame(string root,byte[] exe,byte[] library){
            File.WriteAllBytes(Path.Combine(root,"BF2.exe"),exe);
            File.WriteAllBytes(Path.Combine(root,"dice_py.dll"),System.Text.Encoding.ASCII.GetBytes("root dice untouched"));
            File.WriteAllBytes(Path.Combine(root,"sqlite3.dll"),System.Text.Encoding.ASCII.GetBytes("root sqlite untouched"));
            File.WriteAllBytes(Path.Combine(root,"pylib2.7.12.zip"),library);
        }
        static byte[] BuildRoute(byte[] stock,Dictionary<string,byte[]> bundle,bool enabled){
            return PythonRuntimeRouting.ComposeForBuild(stock,enabled,enabled?bundle["dice_py.dll"]:null,enabled?bundle["sqlite3.dll"]:null,enabled?bundle[PythonRuntimeContract.LibraryFile]:null).Executable;
        }
        static void TestApplyRepairsAndPreservesDisabledIntent(string basePath,byte[] stock,byte[] library,Dictionary<string,byte[]> bundle,string stockRuntimeRoot){
            string root=NewRoot(basePath,"apply-refresh-enabled-python"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stock,library);
            byte[] stockDice=File.ReadAllBytes(Path.Combine(stockRuntimeRoot,"dice_py.dll"));
            byte[] stockLibrary=File.ReadAllBytes(Path.Combine(stockRuntimeRoot,"pylib-2.3.4.zip"));
            File.WriteAllBytes(Path.Combine(root,"dice_py.dll"),stockDice);
            File.WriteAllBytes(Path.Combine(root,"pylib-2.3.4.zip"),stockLibrary);
            var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                var binding=InstallationBinding.Read(exe);
                Func<byte[],byte[]> canonicalRoute=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                PythonRuntimeUpgradeService.InstallForTests(exe,canonicalRoute);
                CheckCommittedExeCleanup(ReadJournals(binding).Single(),"first-Python-enable");
                string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);
                File.Delete(privateDice);int before=JournalDirectories(binding).Length;
                var inspection=engine.InspectFile(exe);Check(inspection.Supported,"enabled-route-with-missing-owned-cache-remains-inspectable");
                var desired=inspection.Config.Clone();var applied=engine.ChangeFileSettings(exe,desired,inspection.SHA256);
                Check(applied.Note.Contains("已启用的 Python 2.7 已先通过独立事务维护"),"successful-Apply-reports-the-separately-committed-Python-maintenance");
                Check(File.ReadAllBytes(privateDice).SequenceEqual(bundle["dice_py.dll"]),"ordinary-Apply-recreates-the-missing-owned-private-runtime-file");
                Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"ordinary-Apply-keeps-the-enabled-Python-route");
                Check(SettingsRegistry.Equal(desired,SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),"maintenance-preserves-settings-before-requested-Apply");
                Check(JournalDirectories(binding).Length==before+2,"refresh-and-settings-use-separate-committed-transactions");
                var refreshJournal=ReadJournals(binding).Where(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)
                    .OrderBy(j=>j.Descriptor.CreatedUtc,StringComparer.Ordinal).Last();
                CheckCommittedExeCleanup(refreshJournal,"Python-maintenance");
                var caches=PythonRuntimeContract.TargetPaths.Where(x=>x!="BF2.exe"&&x!=PythonRuntimeContract.ApplicationManifestFile).ToDictionary(x=>x,x=>File.ReadAllBytes(Path.Combine(root,x)),StringComparer.OrdinalIgnoreCase);
                byte[] installedSidecar=File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile));
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>engine.RebuildForPythonRoute(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current),null));
                Check(!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),"restore-uses-the-first-enable-sidecar-baseline-after-refresh");
                var removed=ReadJournals(binding).Single(j=>j.Descriptor.OutputKind==PythonRuntimeContract.RestoreKind);
                CheckCommittedExeCleanup(removed,"Python-disable-without-a-long-term-EXE-backup");
                var sidecar=removed.Descriptor.Participants.Single(p=>p.RelativePath==PythonRuntimeContract.ApplicationManifestFile);
                Check(File.ReadAllBytes(Path.Combine(removed.DirectoryPath,"removed-"+sidecar.Id+".bin")).SequenceEqual(installedSidecar),
                    "Python-disable-retains-the-archived-sidecar");
                Check(caches.All(x=>File.Exists(Path.Combine(root,x.Key))&&File.ReadAllBytes(Path.Combine(root,x.Key)).SequenceEqual(x.Value)),"disable-keeps-the-refreshed-cache-as-inactive-files");
                byte[] disabled=File.ReadAllBytes(exe);int restoredCount=JournalDirectories(binding).Length;
                using(var locked=new InstallationLock(binding)){
                    bool repaired=PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,current=>{throw new Exception("disabled intent unexpectedly requested a route build");});
                    Check(!repaired,"explicitly-disabled-route-is-not-automatically-enabled");
                }
                Check(File.ReadAllBytes(exe).SequenceEqual(disabled)&&JournalDirectories(binding).Length==restoredCount,"disabled-route-maintenance-does-not-write");
                Check(File.ReadAllBytes(Path.Combine(root,"dice_py.dll")).SequenceEqual(stockDice)&&
                    File.ReadAllBytes(Path.Combine(root,"sqlite3.dll")).SequenceEqual(System.Text.Encoding.ASCII.GetBytes("root sqlite untouched"))&&
                    File.ReadAllBytes(Path.Combine(root,"pylib-2.3.4.zip")).SequenceEqual(stockLibrary),
                    "game-root-Python-runtime-remains-unchanged");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestKnownOwnedOlderCacheRefresh(string basePath,byte[] stock,byte[] library,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"apply-refresh-known-older-python"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stock,library);var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                var binding=InstallationBinding.Read(exe);
                Func<byte[],byte[]> canonicalRoute=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                PythonRuntimeUpgradeService.InstallForTests(exe,canonicalRoute);
                string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);byte[] oldOwnedDice=(byte[])bundle["dice_py.dll"].Clone();
                oldOwnedDice[oldOwnedDice.Length/2]^=0x5a; // synthetic prior BF2OE bundle revision; never loaded or executed.
                var previousBundle=new List<ParticipantRequest>();
                foreach(string relative in PythonRuntimeContract.TargetPaths){
                    string target=WindowsFileOps.ValidateRelative(binding,relative,false);byte[] beforeBytes;
                    var before=WindowsFileOps.Read(target,256*1024*1024,out beforeBytes);if(!before.Exists)throw new IOException("Expected committed runtime target is missing: "+relative);
                    byte[] after=String.Equals(relative,PythonRuntimeContract.DiceFile,StringComparison.OrdinalIgnoreCase)?oldOwnedDice:beforeBytes;
                    previousBundle.Add(new ParticipantRequest(PythonRuntimeContract.Role,relative,before,after,null,null,false));
                }
                var previous=new TransactionCoordinator(null,path=>{}).Execute(binding,previousBundle,PythonRuntimeContract.UpgradeKind,
                    PatchEngine.Hash(File.ReadAllBytes(exe)),"fixture-previous-BF2OE-private-cache",null,null);
                Check(previous.Success,"prior-BF2OE-cache-version-is-published-by-complete-runtime-transaction");
                string historicBackup=Path.Combine(root,previous.Descriptor.Participants.Single(p=>p.RelativePath=="BF2.exe").BackupName);
                Check(File.Exists(historicBackup),"prior-explicit-retain-policy-keeps-the-historical-EXE-backup");
                Check(File.ReadAllBytes(privateDice).SequenceEqual(oldOwnedDice),"older-private-cache-bytes-match-committed-owner-receipt");
                bool refreshed=PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,canonicalRoute);
                Check(refreshed,"ordinary-Apply-recognizes-and-refreshes-older-BF2OE-owned-cache");
                Check(File.Exists(historicBackup),"new-Python-maintenance-does-not-delete-the-historical-EXE-backup");
                Check(File.ReadAllBytes(privateDice).SequenceEqual(bundle["dice_py.dll"]),"older-owned-private-cache-is-replaced-by-current-pinned-runtime");
                Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,
                    "refresh-of-older-owned-cache-preserves-enabled-Python-route");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestApplyFailureAfterMaintenance(string basePath,byte[] stock,byte[] library,bool afterReplace,bool needsRepair){
            string name=(afterReplace?"rollback":"precommit")+(needsRepair?"-maint":"-ready");
            string root=NewRoot(basePath,name),exe=Path.Combine(root,"BF2.exe"),marker="injected-settings-failure-"+name;
            SeedGame(root,stock,library);bool armed=false,injected=false,pythonCleanupObserved=false;byte[] maintainedImage=null;
            string[] previousJournals=null;
            var source=FeatureEngine.Embedded();
            var engine=new FeatureEngine(source.Catalog,path=>{
                if(!armed||injected)return;
                if(needsRepair&&!pythonCleanupObserved){
                    // Python maintenance uses the same process guard, including
                    // during cleanup. Inject only in the following ordinary
                    // Apply, after the Python receipt and backup deletion.
                    var binding=InstallationBinding.Read(exe);
                    var finished=JournalDirectories(binding)
                        .Where(j=>!previousJournals.Contains(j)&&File.Exists(Path.Combine(j,"receipt.json")))
                        .Select(j=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,j),null)).SingleOrDefault();
                    if(finished==null)return;
                    var runtimeExe=finished.Descriptor.Participants.Single(p=>p.RelativePath=="BF2.exe");
                    if(File.Exists(Path.Combine(root,runtimeExe.BackupName)))return;
                    pythonCleanupObserved=true;
                }
                byte[] current=File.ReadAllBytes(exe);if(maintainedImage==null)maintainedImage=current;
                if(!afterReplace||!current.SequenceEqual(maintainedImage)){injected=true;throw new IOException(marker);}
            });
            try{
                var binding=InstallationBinding.Read(exe);
                PythonRuntimeUpgradeService.InstallForTests(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);if(needsRepair)File.Delete(privateDice);
                var inspection=engine.InspectFile(exe);var original=inspection.Config.Clone();var desired=original.Clone();
                desired.CustomKitBackgroundOpacity=original.CustomKitBackgroundOpacity==50?51:50;
                previousJournals=JournalDirectories(binding);int before=previousJournals.Length;armed=true;Exception failure=null;
                try{engine.ChangeFileSettings(exe,desired,inspection.SHA256);}catch(Exception error){failure=error;}
                Check(injected&&failure!=null&&failure.Message.Contains(marker),name+"-preserves-the-specific-later-Apply-error");
                if(needsRepair){
                    Check(failure is IOException&&failure.InnerException!=null&&failure.Message.Contains("Python 2.7 运行时维护已通过独立事务提交")&&failure.Message.Contains("仅指后续应用"),name+"-distinguishes-committed-maintenance-from-settings-failure");
                    Check(File.Exists(privateDice),name+"-keeps-the-repaired-private-runtime-after-settings-failure");
                    var maintenance=JournalDirectories(binding).Select(p=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,p),null)).Where(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind).ToArray();
                    Check(maintenance.Length==2&&maintenance.All(j=>j.Terminal=="COMMITTED"),name+"-both-enable-and-maintenance-transactions-remain-committed");
                }else Check(!failure.Message.Contains("Python 2.7 运行时维护已通过独立事务提交"),name+"-does-not-claim-maintenance-when-the-cache-was-already-valid");
                Check(maintainedImage!=null&&File.ReadAllBytes(exe).SequenceEqual(maintainedImage)&&SettingsRegistry.Equal(original,SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),name+"-preserves-the-settings-and-EXE-from-before-the-failed-Apply");
                Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,name+"-keeps-the-private-Python-route-enabled");
                Check(!PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,input=>{throw new Exception("unnecessary maintenance");}),name+"-repaired-cache-is-complete-and-does-not-need-another-maintenance");
                if(afterReplace){
                    var settingsJournal=JournalDirectories(binding).Select(p=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,p),null)).Single(j=>j.Descriptor.OutputKind=="current");
                    Check(settingsJournal.Terminal=="ROLLED_BACK"&&JournalDirectories(binding).Length==before+(needsRepair?2:1),name+"-settings-transaction-was-written-then-rolled-back");
                    var rollbackExe=settingsJournal.Descriptor.Participants.Single(p=>p.RelativePath=="BF2.exe");
                    Check(rollbackExe.Retention=="transient"&&rollbackExe.Backup.Same(WindowsFileOps.Read(Path.Combine(root,rollbackExe.BackupName),128*1024*1024),true),
                        name+"-preserves-temporary-EXE-backup-on-rollback");
                }
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestUnknownCacheRefusal(string basePath,byte[] stock,byte[] library,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"apply-refuses-unowned-python-cache"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stock,library);PythonRuntimeUpgradeService.InstallForTests(exe);var binding=InstallationBinding.Read(exe);
            string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);byte[] foreign=System.Text.Encoding.ASCII.GetBytes("external cache change");File.WriteAllBytes(privateDice,foreign);
            byte[] executable=File.ReadAllBytes(exe);int journals=JournalDirectories(binding).Length;
            using(var locked=new InstallationLock(binding)){
                Throws(()=>PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,current=>BuildRoute(stock,bundle,true)),"external-cache-change-is-not-overwritten");
            }
            Check(File.ReadAllBytes(privateDice).SequenceEqual(foreign)&&File.ReadAllBytes(exe).SequenceEqual(executable),"unowned-cache-refusal-preserves-runtime-and-EXE");
            Check(JournalDirectories(binding).Length==journals,"unowned-cache-refusal-creates-no-transaction");
        }
        static void TestExactStockWithPythonSidecar(string basePath,byte[] stock,byte[] library,bool alreadyMissing){
            string root=NewRoot(basePath,"exact-stock"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stock,library);
            var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,path=>{});
            try{
                var binding=InstallationBinding.Read(exe);
                PythonRuntimeUpgradeService.InstallForTests(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                string sidecar=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
                if(alreadyMissing)File.Delete(sidecar);
                var restored=engine.RestoreOriginal(engine.PreviewOriginalRestore(exe));
                string label=alreadyMissing?"exact-stock-with-missing-Python-sidecar":"exact-stock-with-owned-Python-sidecar";
                Check(restored.Backup==null&&File.ReadAllBytes(exe).SequenceEqual(stock),label+"-keeps-no-new-long-term-EXE-backup");
                var journal=ReadJournals(binding).Single(j=>j.Descriptor.OutputKind==PythonRuntimeContract.RestoreKind);
                CheckCommittedExeCleanup(journal,label);
                Check(!File.Exists(sidecar)&&File.Exists(Path.Combine(root,PythonRuntimeContract.DiceFile)),label+"-preserves-private-cache-with-sidecar-absent");
                if(!alreadyMissing)return;
                Check(journal.Descriptor.Participants.Length==1,label+"-records-disable-with-an-EXE-only-transaction");
                var inspectedStock=engine.InspectFile(exe);
                var desired=inspectedStock.Config.Clone();desired.CustomKitBackgroundOpacity=46;
                engine.ChangeFileSettings(exe,desired,inspectedStock.SHA256);
                Check(engine.InspectFile(exe).Config.CustomKitBackgroundOpacity==46&&!File.Exists(sidecar)&&
                    PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),null,null)==PythonRuntimeRouteState.Disabled&&
                    ReadJournals(binding).Count(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)==1,
                    label+"-ordinary-Apply-saves-settings-without-reactivating-Python-2.7");
            }finally{source.Store.Dispose();}
        }
        [STAThread]static int Main(string[] args){try{
            if(args==null||args.Length!=4)throw new ArgumentException("Usage: PythonApplyMaintenanceTests <case-root> <candidate-library-zip> <stock-bf2-exe-gzip> <stock-runtime-dir>");
            Directory.CreateDirectory(args[0]);byte[] stock=ReadStockExe(args[2]);var bundle=RuntimeBundle();
            TestApplyRepairsAndPreservesDisabledIntent(args[0],stock,File.ReadAllBytes(args[1]),bundle,args[3]);
            TestKnownOwnedOlderCacheRefresh(args[0],stock,File.ReadAllBytes(args[1]),bundle);
            TestUnknownCacheRefusal(args[0],stock,File.ReadAllBytes(args[1]),bundle);
            TestApplyFailureAfterMaintenance(args[0],stock,File.ReadAllBytes(args[1]),false,true);
            TestApplyFailureAfterMaintenance(args[0],stock,File.ReadAllBytes(args[1]),true,true);
            TestApplyFailureAfterMaintenance(args[0],stock,File.ReadAllBytes(args[1]),false,false);
            TestExactStockWithPythonSidecar(args[0],stock,File.ReadAllBytes(args[1]),false);
            TestExactStockWithPythonSidecar(args[0],stock,File.ReadAllBytes(args[1]),true);
            Console.WriteLine("RESULT PASS; assertions="+passed+"; scope=isolated synthetic installations and ordinary Apply; no game or third-party DLL execution");return 0;
        }catch(Exception error){Console.Error.WriteLine(error);return 1;}}
    }
}
