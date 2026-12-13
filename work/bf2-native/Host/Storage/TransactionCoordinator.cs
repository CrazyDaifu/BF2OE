using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace BF2Patcher {
    internal sealed class ParticipantRequest {
        internal readonly string Role,RelativePath;
        internal readonly FileSnapshot Before;
        readonly byte[] output;
        internal bool Remove {get{return output==null;}}
        internal int OutputLength {get{return Remove?0:output.Length;}}
        internal ParticipantRequest(string role,string path,FileSnapshot before,byte[] after){
            Role=role;RelativePath=path;Before=before;output=after;
        }
        internal void WriteTo(FileStream stream){stream.Write(output,0,output.Length);}
        internal bool MatchesOutput(FileSnapshot snapshot){return snapshot.Length==output.Length&&snapshot.SHA256==PatchEngine.Hash(output);}
    }
    internal sealed class ParticipantDescriptor {
        public string Id,Role,RelativePath;
        public FileSnapshot Before,Staged;
        internal FileSnapshot After;
        internal bool Remove {get{return !Staged.Exists;}}
    }
    internal sealed class TransactionDescriptor {
        public string TransactionId,Target,RootIdentity;
        public ParticipantDescriptor[] Participants;
    }
    internal sealed class CommitResult {
        internal readonly string Status,JournalPath,Message;
        internal readonly TransactionDescriptor Descriptor;
        internal bool Success {get{return Status=="Committed"||Status=="CommittedWithWarning";}}
        internal CommitResult(string status,string workspace,string message,TransactionDescriptor descriptor){
            Status=status;JournalPath=workspace;Message=message;Descriptor=descriptor;
        }
    }
    internal sealed class TransactionTestCrash:Exception {
        internal TransactionTestCrash(string point):base(point){}
    }
    internal sealed class TransactionCoordinator {
        internal const string WorkspacePath="BF2OE/.apply";
        const string Pending="pending.json", Finished="finished.json", TempPlan="plan.tmp";
        const int MaxParticipants=1408, MaxPlanBytes=4*1024*1024;
        static readonly Regex StageName=new Regex(@"\Ap[0-9]{4}\.new\z",RegexOptions.CultureInvariant);
        static readonly Regex IdPattern=new Regex(@"\A[0-9a-f]{32}\z",RegexOptions.CultureInvariant);
        readonly Action<string> fault,processGuard;
        readonly InstallationLock installationLock;

        internal TransactionCoordinator():this(null,GameProcess.RequireDirectoryStopped){}
        internal TransactionCoordinator(Action<string> failure,Action<string> guard){
            fault=failure;processGuard=guard??GameProcess.RequireDirectoryStopped;
        }
        internal TransactionCoordinator(InstallationLock heldLock,Action<string> failure,Action<string> guard):this(failure,guard){
            if(heldLock==null)throw new ArgumentNullException("heldLock");
            installationLock=heldLock;
        }
        void Hit(string point){if(fault!=null)fault(point);}
        void Stopped(InstallationBinding binding){binding.Verify();processGuard(binding.Target);}
        static int Limit(string role){return role=="exe"?128*1024*1024:role=="startup"?1024*1024:256*1024*1024;}
        static string Index(int index){return "p"+index.ToString("D4",CultureInfo.InvariantCulture);}
        static string Stage(string workspace,ParticipantDescriptor p){return Path.Combine(workspace,p.Id+".new");}
        static string Parked(string workspace,ParticipantDescriptor p){return Path.Combine(workspace,p.Id+".old");}
        // Pending journals from an earlier host can still be rolled back.
        // These paths do not participate in planning a new write.
        static readonly HashSet<string> retiredJournalPaths=new HashSet<string>(StringComparer.OrdinalIgnoreCase){
            "BF2OE.resources.zip","BF2OE.CustomKit.Experimental.zip","BF2OE.LensMVP.dll",
            "BF2OE.MissingTexture.addon32","BF2AK105LocalLens.addon32",
            "BF2OE/resources/BF2OE.HudWidescreen.Shaders.zip","BF2OE/resources/BF2OE.HudWidescreen.install.json"
        };
        static void ValidateTarget(InstallationBinding binding,string role,string relative,bool recovery=false){
            WindowsFileOps.ValidateRelativeSyntax(binding,relative);
            var parts=relative.Split('/');
            bool allowed=role=="exe"&&TargetPath.Same(relative,binding.SelectedName)
                ||role=="resource"&&(ResourcePlanner.IsManagedResourcePath(relative)||recovery&&retiredJournalPaths.Contains(relative))
                ||recovery&&role=="startup"&&parts.Length==3&&parts[0]=="mods"&&parts[2]=="ClientArchives.con"
                ||role==PythonRuntimeContract.Role&&PythonRuntimeContract.IsAllowedTarget(relative)
                ||role=="menu"&&(relative=="mods/bf2/Menu_server.zip"||relative=="mods/bf2/Menu_client.zip");
            if(!allowed)throw new InvalidDataException("目标文件不属于本次可写范围："+relative);
        }
        static void ValidateRequests(InstallationBinding binding,IList<ParticipantRequest> requests,string kind){
            if(requests==null||requests.Count==0||requests.Count>MaxParticipants||requests.Any(r=>r==null||r.Before==null))
                throw new InvalidDataException("待写入文件集合无效。");
            bool runtimeOnly=PythonRuntimeContract.IsRuntimeOnlyKind(kind);
            if(runtimeOnly?!PythonRuntimeContract.IsRuntimeOnlyRequests(kind,requests)
                :requests.Count(r=>r.Role=="exe")!=1||requests.Last().Role!="exe"||requests.Last().Remove)
                throw new InvalidDataException("待写入文件顺序无效。");
            var names=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach(var r in requests){
                ValidateTarget(binding,r.Role,r.RelativePath);
                if(!names.Add(r.RelativePath)||r.OutputLength>Limit(r.Role)||r.Remove&&!r.Before.Exists)
                    throw new InvalidDataException("待写入文件重复或超出范围："+r.RelativePath);
            }
        }
        // A verified staged file stays read-only until its rename. A verified
        // published file stays read-only until commit. Release before rollback.
        sealed class TransactionFiles : IDisposable {
            readonly FileStream[] staged;
            readonly List<FileStream> held=new List<FileStream>();
            readonly List<string> removed=new List<string>();
            internal TransactionFiles(int count){staged=new FileStream[count];}
            internal FileSnapshot ReadStage(string path,int index,int limit,out byte[] bytes){
                return WindowsFileOps.ReadRetained(path,limit,FileShare.Read,out bytes,out staged[index]);
            }
            internal void ReleaseStage(int index){
                if(staged[index]==null)return;
                staged[index].Dispose();staged[index]=null;
            }
            internal void Verify(string path,ParticipantDescriptor p){
                byte[] ignored;
                FileStream file;
                p.After=WindowsFileOps.ReadRetained(path,Limit(p.Role),FileShare.Read,out ignored,out file);
                if(file!=null)held.Add(file);
                if(!SamePublished(p.Staged,p.After))throw new IOException("写入后读回不符："+p.RelativePath);
                if(p.Remove)removed.Add(p.RelativePath);
            }
            internal void RequireStillAbsent(InstallationBinding binding){
                foreach(string relative in removed)
                    if(WindowsFileOps.ExistsValidated(binding,relative))
                        throw new IOException("已移除的文件重新出现："+relative);
            }
            public void Dispose(){
                for(int index=0;index<staged.Length;index++)ReleaseStage(index);
                foreach(var file in held)file.Dispose();
            }
        }
        static bool SamePublished(FileSnapshot expected,FileSnapshot actual){
            // ReplaceFile carries the destination DACL and creation time across.
            // The staging object, length, data and write time must still match.
            return expected.Exists==actual.Exists&&(!expected.Exists||
                expected.Identity!=null&&expected.Identity.Same(actual.Identity)&&
                expected.Length==actual.Length&&expected.SHA256==actual.SHA256&&expected.WriteFileTime==actual.WriteFileTime);
        }
        static bool SameOriginal(FileSnapshot expected,FileSnapshot actual){
            return expected.Same(actual,true)||WindowsFileOps.CreationTimeOnlyDiffers(expected,actual);
        }
        static string Failure(string phase,Exception error){return phase+"："+error.Message;}
        static bool Present(string path){
            try{File.GetAttributes(path);return true;}
            catch(FileNotFoundException){return false;}
            catch(DirectoryNotFoundException){return false;}
        }
        static void RequireWorkspaceFiles(string workspace,TransactionDescriptor descriptor){
            var names=new HashSet<string>(StringComparer.Ordinal){Pending,Finished,TempPlan};
            if(descriptor!=null)foreach(var p in descriptor.Participants){
                if(!p.Remove)names.Add(Path.GetFileName(Stage(workspace,p)));
                if(p.Before.Exists)names.Add(Path.GetFileName(Parked(workspace,p)));
            }
            foreach(string path in Directory.EnumerateFileSystemEntries(workspace)){
                string name=Path.GetFileName(path);
                if((File.GetAttributes(path)&(FileAttributes.Directory|FileAttributes.ReparsePoint))!=0||
                    !names.Contains(name)&&(descriptor!=null||!StageName.IsMatch(name)))
                    throw new IOException("暂存目录中发现未知内容，已保留："+path);
            }
        }
        static TransactionDescriptor ReadPlan(InstallationBinding binding,string path){
            if((File.GetAttributes(path)&(FileAttributes.ReparsePoint|FileAttributes.Directory))!=0)
                throw new IOException("待完成写入记录必须是普通文件。");
            if(new FileInfo(path).Length>MaxPlanBytes)throw new InvalidDataException("待完成写入记录过大。");
            var serializer=PatchEngine.Serializer();
            var data=StrictJson.Parse(File.ReadAllBytes(path),MaxPlanBytes,10,true,MaxParticipants,32768);
            var descriptor=serializer.ConvertToType<TransactionDescriptor>(data);
            if(descriptor==null||!IdPattern.IsMatch(descriptor.TransactionId??"")||descriptor.RootIdentity!=binding.RootIdentity.Key||
                !TargetPath.Same(descriptor.Target,binding.SelectedName)||descriptor.Participants==null||descriptor.Participants.Length==0||
                descriptor.Participants.Length>MaxParticipants)
                throw new InvalidDataException("待完成写入记录与当前安装不符。");
            var names=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for(int i=0;i<descriptor.Participants.Length;i++){
                var p=descriptor.Participants[i];
                if(p==null||p.Id!=Index(i)||p.Before==null||p.Staged==null||
                    p.Before.Exists&&p.Before.Identity==null||p.Staged.Exists&&p.Staged.Identity==null||
                    !names.Add(p.RelativePath)||p.Remove&&!p.Before.Exists)
                    throw new InvalidDataException("待完成写入记录中的文件无效。");
                ValidateTarget(binding,p.Role,p.RelativePath,true);
            }
            return descriptor;
        }
        static void WritePlan(string workspace,TransactionDescriptor descriptor){
            byte[] bytes=Encoding.UTF8.GetBytes(PatchEngine.Serializer().Serialize(descriptor));
            if(bytes.Length>MaxPlanBytes)throw new IOException("待写文件的暂存记录过大。");
            string temp=Path.Combine(workspace,TempPlan);
            using(var stream=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                stream.Write(bytes,0,bytes.Length);
                stream.Flush(true);
            }
            File.Move(temp,Path.Combine(workspace,Pending));
        }
        static void DiscardUnpublished(string workspace){
            RequireWorkspaceFiles(workspace,null);
            foreach(string path in Directory.EnumerateFiles(workspace)){
                string name=Path.GetFileName(path);
                if(name==Pending||name==Finished)throw new IOException("待完成写入记录必须先处理："+path);
                File.Delete(path);
            }
            Directory.Delete(workspace);
        }
        static void CleanCompleted(string workspace,TransactionDescriptor descriptor){
            RequireWorkspaceFiles(workspace,descriptor);
            foreach(var p in descriptor.Participants){
                string stage=Stage(workspace,p),old=Parked(workspace,p);
                if(Present(stage))WindowsFileOps.DeleteMatched(stage,p.Staged,Limit(p.Role));
                if(Present(old)){
                    WindowsFileOps.DeleteMatched(old,p.Before,Limit(p.Role),true);
                }
            }
            File.Delete(Path.Combine(workspace,TempPlan));
            File.Delete(Path.Combine(workspace,Finished));
            Directory.Delete(workspace);
        }
        bool Rollback(InstallationBinding binding,string workspace,TransactionDescriptor descriptor){
            Stopped(binding);
            var undone=new List<ParticipantDescriptor>();
            RequireWorkspaceFiles(workspace,descriptor);
            foreach(var p in descriptor.Participants.Reverse()){
                string path=WindowsFileOps.ValidateRelative(binding,p.RelativePath,true);
                var original=WindowsFileOps.ReadParked(Parked(workspace,p),Limit(p.Role));
                // The original was never moved, or a previous recovery restored
                // it already. An unpublished or not-attempted peer is not ours to undo.
                bool stillStaged=!p.Remove&&Present(Stage(workspace,p));
                if(!original.Exists&&(p.Remove||stillStaged))continue;
                var current=WindowsFileOps.Read(path,Limit(p.Role));
                if(!original.Exists&&SameOriginal(p.Before,current))continue;
                if(original.Exists&&!SameOriginal(p.Before,original)||p.Before.Exists&&!original.Exists||
                    current.Exists&&!SamePublished(p.Staged,current)||!current.Exists&&!p.Remove&&!stillStaged)
                    throw new IOException("文件被其它操作改变，暂存原件已保留："+p.RelativePath);
                undone.Add(p);
            }
            foreach(var p in undone){
                string path=WindowsFileOps.ValidateRelative(binding,p.RelativePath,true),parked=Parked(workspace,p);
                var current=WindowsFileOps.Read(path,Limit(p.Role));
                if(current.Exists&&!SamePublished(p.Staged,current)||
                    !current.Exists&&!p.Remove&&!Present(Stage(workspace,p)))
                    throw new IOException("恢复期间文件已改变："+p.RelativePath);
                if(p.Before.Exists){
                    if(!SameOriginal(p.Before,WindowsFileOps.ReadParked(parked,Limit(p.Role))))
                        throw new IOException("暂存原文件已改变："+p.RelativePath);
                    if(current.Exists)File.Replace(parked,path,null,false);
                    else File.Move(parked,path);
                }else WindowsFileOps.DeleteMatched(path,current,Limit(p.Role));
                if(!SameOriginal(p.Before,WindowsFileOps.Read(path,Limit(p.Role))))
                    throw new IOException("未能恢复操作前文件："+p.RelativePath);
            }
            File.Move(Path.Combine(workspace,Pending),Path.Combine(workspace,Finished));
            return undone.Count!=0;
        }
        internal bool RecoverPending(InstallationBinding binding){
            if(installationLock==null)throw new InvalidOperationException("继续未完成的写入需要安装锁。");
            installationLock.RequireHeldFor(binding);
            string workspace=WindowsFileOps.ValidateRelative(binding,WorkspacePath,true);
            if(!Present(workspace))return false;
            string pending=Path.Combine(workspace,Pending),finished=Path.Combine(workspace,Finished);
            try{
                if(Present(pending)){
                    if(Present(finished))throw new IOException("暂存目录同时包含两种完成状态。");
                    var descriptor=ReadPlan(binding,pending);
                    bool changed=Rollback(binding,workspace,descriptor);
                    CleanCompleted(workspace,descriptor);
                    return changed;
                }
                if(Present(finished))CleanCompleted(workspace,ReadPlan(binding,finished));
                else DiscardUnpublished(workspace);
                return false;
            }catch(Exception e){throw new IOException(Failure("未完成的写入需先处理 "+workspace,e),e);}
        }
        internal CommitResult Execute(InstallationBinding binding,IList<ParticipantRequest> requests,string kind,string settingsDigest,string runtimeBuildId,Action<string> verifyExeStage,Action validateDependencies=null){
            Action<string,byte[],string> verify=null;
            if(verifyExeStage!=null)verify=(path,bytes,sha)=>verifyExeStage(path);
            return ExecuteWithStagedExe(binding,requests,kind,settingsDigest,runtimeBuildId,verify,validateDependencies);
        }
        internal CommitResult ExecuteWithStagedExe(InstallationBinding binding,IList<ParticipantRequest> requests,string kind,string settingsDigest,string runtimeBuildId,Action<string,byte[],string> verifyExeStage,Action validateDependencies=null,Action validateBeforePublish=null,Action validateAfterPublish=null){
            if(installationLock==null){
                using(var held=new InstallationLock(binding))
                    return new TransactionCoordinator(held,fault,processGuard).ExecuteWithStagedExe(binding,requests,kind,settingsDigest,runtimeBuildId,verifyExeStage,validateDependencies,validateBeforePublish,validateAfterPublish);
            }
            installationLock.RequireHeldFor(binding);
            if(RecoverPending(binding))throw new IOException("已处理上次中断的写入，请重新读取磁盘状态。");
            ValidateRequests(binding,requests,kind);
            Stopped(binding);
            string workspace=WindowsFileOps.ValidateRelative(binding,WorkspacePath,true);
            WindowsFileOps.EnsureDirectory(binding,WorkspacePath);
            var descriptor=new TransactionDescriptor{
                TransactionId=Guid.NewGuid().ToString("N"),Target=binding.SelectedName,RootIdentity=binding.RootIdentity.Key,
                Participants=new ParticipantDescriptor[requests.Count]
            };
            string phase="暂存新文件";
            bool planPublished=false, visibleWrite=false, committed=false;
            try{
                using(var files=new TransactionFiles(requests.Count)){
                    using(HostOperationTiming.Measure("staging"))for(int i=0;i<requests.Count;i++){
                        HostOperationTiming.Stage("staging",i+1,requests.Count);
                        var request=requests[i];
                        var p=new ParticipantDescriptor{Id=Index(i),Role=request.Role,RelativePath=request.RelativePath,Before=request.Before};
                        descriptor.Participants[i]=p;
                        Hit("before-stage:"+p.Id);
                        if(request.Remove)p.Staged=new FileSnapshot{Exists=false};
                        else{
                            string stage=Stage(workspace,p);
                            bool verify=verifyExeStage!=null&&TargetPath.Same(p.RelativePath,binding.SelectedName);
                            using(var stream=new FileStream(stage,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
                                request.WriteTo(stream);
                                if(verify)stream.Flush(true);
                            }
                            byte[] bytes;
                            p.Staged=files.ReadStage(stage,i,Limit(p.Role),out bytes);
                            if(!request.MatchesOutput(p.Staged))throw new IOException("暂存文件读回不符："+p.RelativePath);
                            if(verify)verifyExeStage(stage,bytes,p.Staged.SHA256);
                        }
                        Hit("after-stage:"+p.Id);
                    }
                    phase="提交前检查";
                    using(HostOperationTiming.Measure("dependencies-before")){
                        if(validateDependencies!=null)validateDependencies();
                        if(validateBeforePublish!=null)validateBeforePublish();
                    }
                    Stopped(binding);
                    WritePlan(workspace,descriptor);
                    planPublished=true;
                    Hit("after-plan");
                    phase="写入与校验";
                    using(HostOperationTiming.Measure("publish-and-verify")){
                        for(int i=0;i<descriptor.Participants.Length;i++){
                            HostOperationTiming.Stage("publish-and-verify",i+1,requests.Count);
                            var p=descriptor.Participants[i];
                            // Keep output directories absent during staging so the
                            // last dependency check can still verify their absence.
                            if(!p.Remove){
                                string parent=Path.GetDirectoryName(p.RelativePath.Replace('/',Path.DirectorySeparatorChar));
                                if(!String.IsNullOrEmpty(parent))WindowsFileOps.EnsureDirectory(binding,parent.Replace('\\','/'));
                            }
                            Hit("before-replace:"+p.Id);
                            string path=WindowsFileOps.ValidateRelative(binding,p.RelativePath,true);
                            if(TargetPath.Same(p.RelativePath,binding.SelectedName)){
                                Stopped(binding);
                                files.RequireStillAbsent(binding);
                            }
                            byte[] ignored;
                            FileStream original;
                            var current=WindowsFileOps.ReadRetained(path,Limit(p.Role),FileShare.Read|FileShare.Delete,out ignored,out original);
                            using(original){
                                WindowsFileOps.RequireSnapshot(path,p.Before,current,true);
                                if(!WindowsFileOps.Writable(p.Before))throw new IOException("拟写文件为只读："+p.RelativePath);
                                string parked=Parked(workspace,p);
                                Hit("ready-to-replace:"+p.Id);
                                files.ReleaseStage(i);
                                visibleWrite=true;
                                if(p.Remove)File.Move(path,parked);
                                else if(p.Before.Exists)File.Replace(Stage(workspace,p),path,parked,false);
                                else File.Move(Stage(workspace,p),path);
                                if(p.Before.Exists)WindowsFileOps.RequireParkedOriginal(parked,p.Before);
                            }
                            Hit("after-rename:"+p.Id);
                            Hit("after-replace:"+p.Id);
                            files.Verify(path,p);
                            HostOperationTiming.Count("published-files",1);
                        }
                        var finalDependencies=validateAfterPublish??validateDependencies;
                        using(HostOperationTiming.Measure("dependencies-after")){
                            if(finalDependencies!=null)finalDependencies();
                        }
                        Stopped(binding);
                        files.RequireStillAbsent(binding);
                        File.Move(Path.Combine(workspace,Pending),Path.Combine(workspace,Finished));
                        committed=true;
                    }
                }
                phase="清理本次暂存";
                Hit("after-commit");
                CleanCompleted(workspace,descriptor);
                return new CommitResult("Committed",null,"文件已写入并读回核验。",descriptor);
            }catch(TransactionTestCrash){throw;}
            catch(Exception error){
                string message=Failure(phase,error);
                if(committed)return new CommitResult("CommittedWithWarning",workspace,message,descriptor);
                try{
                    if(planPublished){
                        if(visibleWrite){
                            HostOperationTiming.Stage("rollback");
                            Rollback(binding,workspace,descriptor);
                        }else File.Move(Path.Combine(workspace,Pending),Path.Combine(workspace,Finished));
                        CleanCompleted(workspace,descriptor);
                    }else DiscardUnpublished(workspace);
                }catch(Exception recovery){
                    return new CommitResult("RecoveryRequired",workspace,message+"。"+Failure("本次暂存处理失败",recovery),descriptor);
                }
                return new CommitResult(visibleWrite?"FailedRolledBack":"AbortedUnchanged",null,message,descriptor);
            }
        }
    }
}
