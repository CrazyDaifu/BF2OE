using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;

namespace BF2Patcher {
    internal static class TransactionFailureDiagnosticsTests {
        static int passed;
        const string Resource=ResourcePlanner.LensMvpDll;
        const string Removed=ResourcePlanner.AiEnhancementDll;
        const string Added=ResourcePlanner.AiAsyncDll;
        static readonly byte[] NewBytes=Encoding.ASCII.GetBytes("new file data");
        static readonly byte[] OldBytes=Encoding.ASCII.GetBytes("old file data");

        static void Check(bool condition,string name){
            if(!condition)throw new Exception(name);
            passed++;
        }
        static string Absolute(InstallationBinding binding,string relative){return Path.Combine(binding.Root,relative);}
        static void Set(InstallationBinding binding,string relative,byte[] bytes){
            string path=Absolute(binding,relative);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            File.WriteAllBytes(path,bytes);
        }
        static byte[] Read(InstallationBinding binding,string relative){return File.ReadAllBytes(Absolute(binding,relative));}
        static bool NoWork(InstallationBinding binding){return !Directory.Exists(Absolute(binding,TransactionCoordinator.WorkspacePath));}
        static InstallationBinding Create(string root,string name,byte[] stock){
            string folder=Path.Combine(root,name),path=Path.Combine(folder,"BF2.exe");
            Directory.CreateDirectory(folder);
            File.WriteAllBytes(path,stock);
            var binding=InstallationBinding.Read(path);
            Set(binding,Resource,OldBytes);
            Set(binding,Removed,OldBytes);
            return binding;
        }
        static ParticipantRequest Request(InstallationBinding binding,string role,string relative,byte[] bytes){
            return new ParticipantRequest(role,relative,WindowsFileOps.Read(Absolute(binding,relative),128*1024*1024),bytes);
        }
        static List<ParticipantRequest> Plan(InstallationBinding binding,byte[] stock){
            return new List<ParticipantRequest>{
                Request(binding,"resource",Resource,NewBytes),Request(binding,"resource",Removed,null),
                Request(binding,"resource",Added,NewBytes),Request(binding,"exe","BF2.exe",stock)
            };
        }
        static CommitResult Publish(InstallationBinding binding,List<ParticipantRequest> requests,Action<string> fail=null){
            return new TransactionCoordinator(fail,delegate {}).Execute(binding,requests,"current",null,null,PatchEngine.VerifyWindowsImage);
        }
        static bool Same(InstallationBinding binding,string path,byte[] bytes){return Read(binding,path).SequenceEqual(bytes);}
        static bool Before(InstallationBinding binding,byte[] stock){
            return Same(binding,Resource,OldBytes)&&Same(binding,Removed,OldBytes)&&!File.Exists(Absolute(binding,Added))&&
                Same(binding,"BF2.exe",stock);
        }
        static void SuccessAndOldFolder(string root,byte[] stock){
            var binding=Create(root,"success",stock);
            string history=Absolute(binding,"BF2-Patcher-Backups/transactions/0123456789abcdef0123456789abcdef/descriptor.json");
            Directory.CreateDirectory(Path.GetDirectoryName(history));
            File.WriteAllText(history,"invalid descriptor from an old installation");
            var originalFile=WindowsFileOps.Read(binding.Target,128*1024*1024);
            CommitResult result;
            using(var oldHistory=new FileStream(history,FileMode.Open,FileAccess.ReadWrite,FileShare.None))
                result=Publish(binding,Plan(binding,stock));
            Check(result.Success&&result.JournalPath==null&&NoWork(binding),"new apply leaves no archive or scratch; "+result.Message);
            Check(File.ReadAllText(history)=="invalid descriptor from an old installation","unreadable old history was untouched");
            Check(Same(binding,Resource,NewBytes)&&!File.Exists(Absolute(binding,Removed))&&Same(binding,Added,NewBytes),"replace, remove and add all committed");
            var installed=WindowsFileOps.Read(binding.Target,128*1024*1024);
            Check(Same(binding,"BF2.exe",stock)&&installed.CreationFileTime==originalFile.CreationFileTime&&
                result.Descriptor.Participants.Last().After.Same(installed,true),"Windows image and final readback");
        }
        static void Faults(string root,byte[] stock){
            string[] points={"before-stage:p0000","after-stage:p0003","after-plan","after-replace:p0000","after-replace:p0001","after-replace:p0002","after-replace:p0003"};
            for(int i=0;i<points.Length;i++){
                var binding=Create(root,"fault-"+i,stock);
                string point=points[i];
                var result=Publish(binding,Plan(binding,stock),at=>{if(at==point)throw new IOException("fixture "+point);});
                Check(result.Status==(i<3?"AbortedUnchanged":"FailedRolledBack")&&result.Message.Contains("fixture "+point)&&
                    Before(binding,stock)&&NoWork(binding),"failure reports original cause and restores files at "+point+" ("+result.Status+" "+result.Message+")");
            }
        }
        static bool Recover(InstallationBinding binding){
            using(var held=new InstallationLock(binding))
                return new TransactionCoordinator(held,null,delegate {}).RecoverPending(binding);
        }
        static void CrashAndRecovery(string root,byte[] stock){
            foreach(string point in new[]{"after-stage:p0000","after-replace:p0002","after-commit"}){
                var binding=Create(root,"crash-"+point.Substring(0,point.IndexOf(':')<0?point.Length:point.IndexOf(':')),stock);
                bool injected=false;
                try{Publish(binding,Plan(binding,stock),at=>{if(at==point)throw new TransactionTestCrash(point);});}
                catch(TransactionTestCrash){injected=true;}
                Check(injected&&!NoWork(binding),"interruption keeps only current workspace: "+point);
                bool published=point=="after-commit", changed=Recover(binding);
                Check((published?Same(binding,Resource,NewBytes)&&Same(binding,Added,NewBytes)&&
                    !File.Exists(Absolute(binding,Removed)):Before(binding,stock))&&NoWork(binding),"reopen cleans the right write phase: "+point);
                Check(changed==(point=="after-replace:p0002"),"only a real rollback invalidates the preview: "+point);
            }
            var conflicted=Create(root,"crash-foreign",stock);
            var result=Publish(conflicted,Plan(conflicted,stock),point=>{
                if(point=="after-replace:p0000"){
                    Set(conflicted,Resource,Encoding.ASCII.GetBytes("external edit"));
                    throw new IOException("fixture during external edit");
                }
            });
            Check(result.Status=="RecoveryRequired"&&result.Message.Contains("fixture during external edit")&&
                Encoding.ASCII.GetString(Read(conflicted,Resource))=="external edit"&&
                Read(conflicted,TransactionCoordinator.WorkspacePath+"/p0000.old").SequenceEqual(OldBytes),"do not overwrite foreign writes; leave the in-flight original");
            var deleted=Create(root,"crash-externally-removed",stock);
            result=Publish(deleted,Plan(deleted,stock),point=>{
                if(point=="after-replace:p0000"){
                    File.Delete(Absolute(deleted,Resource));
                    throw new IOException("fixture on external removal");
                }
            });
            Check(result.Status=="RecoveryRequired"&&!File.Exists(Absolute(deleted,Resource))&&
                Read(deleted,TransactionCoordinator.WorkspacePath+"/p0000.old").SequenceEqual(OldBytes),"preserve external deletion and original object for the unresolved write");
            var cleanup=Create(root,"cleanup-warning",stock);
            result=Publish(cleanup,Plan(cleanup,stock),point=>{if(point=="after-commit")throw new IOException("fixture cleanup");});
            Check(result.Status=="CommittedWithWarning"&&Same(cleanup,Resource,NewBytes)&&!NoWork(cleanup),"committed output is reported accurately when cleanup fails");
            Check(!Recover(cleanup)&&NoWork(cleanup)&&Same(cleanup,Resource,NewBytes),"retry only cleans a completed write");
        }
        static void RestoreOriginal(string root,byte[] stock){
            var binding=Create(root,"restore-stock",stock);
            byte[] modified=stock.Concat(new byte[]{10,20,30,40}).ToArray();
            File.WriteAllBytes(binding.Target,modified);
            var engine=new FeatureEngine(FeatureEngine.Embedded().Catalog,path=>{
                if(!TargetPath.Same(path,binding.Target))throw new IOException("Restore fixture tried to write outside its own installation.");
            });
            var field=typeof(FeatureEngine).GetField("application",BindingFlags.Instance|BindingFlags.NonPublic);
            var service=(ApplyService)field.GetValue(engine);
            var preview=engine.PreviewOriginalRestore(binding.Target);
            bool failed=false;
            try{service.RestoreOriginal(preview,point=>{if(point=="after-replace:p0000")throw new IOException("restore fixture");});}
            catch(IOException e){failed=e.Message.Contains("restore fixture")&&e.Message.Contains("已恢复操作前文件");}
            Check(failed&&Same(binding,"BF2.exe",modified)&&NoWork(binding),"failed exact restore leaves no wrong preview or disk contents");
            var restored=engine.RestoreOriginal(engine.PreviewOriginalRestore(binding.Target));
            Check(Same(binding,"BF2.exe",stock)&&NoWork(binding)&&restored.AfterSHA256==EmbeddedStock.Sha256&&
                engine.InspectFile(binding.Target).SHA256==EmbeddedStock.Sha256,"restore exact embedded original and reread");
        }
        static void ManyResources(string root,byte[] stock){
            var binding=Create(root,"large",stock);
            var resources=AiServiceResources.Paths.Concat(ResourcePlanner.TrackedResourcePaths)
                .Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
            foreach(string relative in resources)Set(binding,relative,OldBytes);
            var requests=resources.Select(relative=>Request(binding,"resource",relative,NewBytes)).ToList();
            requests.Add(Request(binding,"exe","BF2.exe",stock));
            string workload=requests.Count.ToString("N0")+"-file";
            var elapsed=Stopwatch.StartNew();
            var watch=Publish(binding,requests);
            elapsed.Stop();
            Check(watch.Success&&watch.Descriptor.Participants.Length==requests.Count&&NoWork(binding)&&
                !Directory.Exists(Absolute(binding,"BF2-Patcher-Backups"))&&resources.All(relative=>Same(binding,relative,NewBytes)),
                workload+" apply publishes once with no retained copies: "+watch.Message);
            Console.WriteLine(workload+" fixture publish: "+elapsed.ElapsedMilliseconds+" ms (synthetic resource payloads)");
        }
        static int Main(string[] args){
            try{
                if(args.Length!=2)throw new ArgumentException("Expected an isolated fixture root and the source work directory.");
                Directory.CreateDirectory(args[0]);
                byte[] stock=EmbeddedStock.Read();
                SuccessAndOldFolder(args[0],stock);
                Faults(args[0],stock);
                CrashAndRecovery(args[0],stock);
                RestoreOriginal(args[0],stock);
                ManyResources(args[0],stock);
                Console.WriteLine("PASS "+passed+" staged write cases; isolated files; no game execution");
                return 0;
            }catch(Exception e){Console.Error.WriteLine(e);return 2;}
        }
    }
}
