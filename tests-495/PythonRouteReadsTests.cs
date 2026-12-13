using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;

namespace BF2Patcher {
    public static class PythonRouteReadsTests {
        static Dictionary<string,int> observations;
        static Action<string,int> beforeRead;

        internal static void ObserveRead(string path) {
            int count;
            if(observations==null||!observations.TryGetValue(path,out count))return;
            observations[path]=++count;
            if(beforeRead!=null)beforeRead(path,count);
        }
        static Dictionary<string,int> Observe(IEnumerable<string> paths,Action<string,int> mutation=null) {
            observations=paths.ToDictionary(Path.GetFullPath,p=>0,StringComparer.OrdinalIgnoreCase);
            beforeRead=mutation;
            return observations;
        }
        static void StopObservation(){observations=null;beforeRead=null;}
        static void Require(bool check,string message) {
            if(!check)throw new InvalidOperationException(message);
        }
        static string PathIn(InstallationBinding binding,string relative) {
            return Path.GetFullPath(Path.Combine(binding.Root,relative));
        }
        static InstallationBinding Seed(string root,string manifest=null) {
            Directory.CreateDirectory(root);
            string exe=Path.Combine(root,"BF2.exe");
            File.WriteAllBytes(exe,EmbeddedStock.Read());
            if(manifest!=null)File.WriteAllText(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile),manifest);
            return InstallationBinding.Read(exe);
        }
        static TransactionJournal LatestUpgrade(InstallationBinding binding) {
            return TransactionCoordinator.JournalDirectories(binding)
                .Select(dir=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,dir),null))
                .Where(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)
                .OrderBy(j=>j.Descriptor.CreatedUtc,StringComparer.Ordinal)
                .Last();
        }
        static bool Matches(InstallationBinding binding,TransactionJournal journal) {
            var method=typeof(PythonRuntimeUpgradeService).GetMethod("CurrentSetMatches",BindingFlags.Static|BindingFlags.NonPublic);
            return (bool)method.Invoke(null,new object[]{binding,journal});
        }
        static void SwapSameBytes(string path) {
            string old=path+".fixture-original";
            var written=File.GetLastWriteTimeUtc(path);var created=File.GetCreationTimeUtc(path);
            File.Move(path,old);File.Copy(old,path);
            File.SetCreationTimeUtc(path,created);File.SetLastWriteTimeUtc(path,written);
        }
        static void EditSameLength(string path) {
            var written=File.GetLastWriteTimeUtc(path);
            using(var stream=new FileStream(path,FileMode.Open,FileAccess.ReadWrite,FileShare.None)){
                stream.Seek(-1,SeekOrigin.End);int last=stream.ReadByte();
                stream.Seek(-1,SeekOrigin.End);stream.WriteByte((byte)(last^1));
            }
            File.SetLastWriteTimeUtc(path,written);
        }
        static void CheckReadCounts(InstallationBinding binding,TransactionJournal journal,string label){
            var reads=Observe(PythonRuntimeContract.TargetPaths.Select(path=>PathIn(binding,path)));
            bool matches;
            try{matches=Matches(binding,journal);}finally{StopObservation();}
            Require(matches&&reads.Count==8&&reads.Values.All(count=>count==1),"Expected one read of each route and cache file: "+label);
            Console.WriteLine("PASS "+label+" 8 paths, one verified read each");
        }
        static void CopyOriginalPython(string root,string originalRuntime){
            foreach(string name in new[]{"dice_py.dll","pylib-2.3.4.zip"})
                File.Copy(Path.Combine(originalRuntime,name),Path.Combine(root,name));
        }
        static void CheckCache(string root,bool routeOnly,string originalRuntime) {
            var binding=Seed(root);PythonRuntimeUpgradeService.InstallForTests(binding.Target);
            if(routeOnly){
                CopyOriginalPython(root,originalRuntime);
                PythonRuntimeUpgradeService.DisablePrivateRoute(binding.Target,bytes=>EmbeddedStock.Read());
                PythonRuntimeUpgradeService.InstallForTests(binding.Target);
            }
            var journal=LatestUpgrade(binding);
            Require(journal.Descriptor.Participants.Length==(routeOnly?2:8),"Expected the real full or route-only history.");
            byte[] rebuiltExe=File.ReadAllBytes(binding.Target);
            rebuiltExe[0x40]^=1; // Same route, different bytes from the historical EXE.
            File.WriteAllBytes(binding.Target,rebuiltExe);
            Require(journal.Descriptor.Participants.Single(p=>p.RelativePath=="BF2.exe").After.SHA256!=PatchEngine.Hash(rebuiltExe),
                "The active EXE should differ from the historical output.");
            CheckReadCounts(binding,journal,routeOnly?"route-only-history":"full-enable-history");
            string dice=PathIn(binding,PythonRuntimeContract.DiceFile);
            var saved=WindowsFileOps.Read(dice,64*1024*1024);
            Observe(new[]{binding.Target},(path,count)=>{if(count==1)SwapSameBytes(dice);});
            bool matched;
            try{matched=Matches(binding,journal);}finally{StopObservation();}
            var swapped=WindowsFileOps.Read(dice,64*1024*1024);
            Require(saved.Same(swapped,false)&&!saved.Same(swapped,true)&&matched==routeOnly,
                "The freshly read cache was not checked against exactly the recorded ownership and pinned-hash requirements.");
            EditSameLength(dice);
            Require(!Matches(binding,journal),"Changed pinned cache content unexpectedly matched.");
            Console.WriteLine("PASS "+(routeOnly?"route-only":"full")+" identity and content changes");
        }
        static void CheckManualInstallReplacement(string root,bool identity) {
            var binding=Seed(root);
            var before=WindowsFileOps.Read(binding.Target,128*1024*1024);
            var engine=FeatureEngine.Embedded();
            try{
                bool entered=false;OperationCanceledException refusal=null;
                try{
                    PythonRuntimeUpgradeService.Install(binding.Target,true,before.SHA256,bytes=>{
                        var output=engine.RebuildForPythonRoute(bytes,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,bytes),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                        if(identity)SwapSameBytes(binding.Target);else EditSameLength(binding.Target);
                        entered=true;return output;
                    });
                }catch(OperationCanceledException e){refusal=e;}
                var after=WindowsFileOps.Read(binding.Target,128*1024*1024);
                Require(entered&&refusal!=null&&refusal.Message.Contains("changed during private runtime preparation")&&
                    !TransactionCoordinator.JournalDirectories(binding).Any()&&!File.Exists(PathIn(binding,PythonRuntimeContract.ApplicationManifestFile)),
                    "Manual installation did not refuse a replaced, previously approved target before writes.");
                Require(identity?before.Same(after,false)&&!before.Same(after,true):
                    before.Length==after.Length&&before.Identity.Same(after.Identity)&&before.SHA256!=after.SHA256,
                    "Manual installation overwrote the externally modified target.");
                Console.WriteLine("PASS manual install "+(identity?"same-bytes replacement":"same-length edit"));
            }finally{engine.Store.Dispose();}
        }
        static void CheckRestoredManifest(string root,bool lateEdit,string originalRuntime) {
            const string original="<assembly><!-- old user manifest --></assembly>";
            var binding=Seed(root,original);
            CopyOriginalPython(root,originalRuntime);
            PythonRuntimeUpgradeService.InstallForTests(binding.Target);
            string manifest=PathIn(binding,PythonRuntimeContract.ApplicationManifestFile);
            byte[] routed=File.ReadAllBytes(manifest);
            var participant=LatestUpgrade(binding).Descriptor.Participants.Single(p=>p.RelativePath==PythonRuntimeContract.ApplicationManifestFile);
            string backup=PathIn(binding,participant.BackupName);
            var reads=Observe(new[]{backup},(path,count)=>{if(lateEdit&&count==2)EditSameLength(path);});
            IOException refusal=null;
            try{PythonRuntimeUpgradeService.DisablePrivateRoute(binding.Target,bytes=>EmbeddedStock.Read());}
            catch(IOException e){refusal=e;}
            finally{StopObservation();}
            Require(reads[backup]==2,"Expected one checked read of the restored manifest, followed by the independent staging-metadata barrier.");
            Require(lateEdit?refusal!=null&&File.ReadAllBytes(manifest).SequenceEqual(routed):
                refusal==null&&File.ReadAllText(manifest)==original,"The old manifest was restored without its full backup proof.");
            Console.WriteLine("PASS "+(lateEdit?"later manifest-backup modification refused":"old manifest readback and metadata recheck"));
        }
        public static void Run(string root,string originalRuntime){
            CheckCache(Path.Combine(root,"full"),false,originalRuntime);
            CheckCache(Path.Combine(root,"route"),true,originalRuntime);
            CheckManualInstallReplacement(Path.Combine(root,"identity"),true);
            CheckManualInstallReplacement(Path.Combine(root,"content"),false);
            CheckRestoredManifest(Path.Combine(root,"restore"),false,originalRuntime);
            CheckRestoredManifest(Path.Combine(root,"restore-edit"),true,originalRuntime);
        }
    }
}
