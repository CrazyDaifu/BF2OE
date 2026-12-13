using System;using System.IO;using System.Linq;using System.Collections.Generic;
namespace BF2Patcher {
    public sealed class StockRestorePreview {
        internal readonly InstallationBinding Binding;
        internal readonly FileSnapshot File;
        internal readonly bool NeedsInstallEvidence;

        internal StockRestorePreview(InstallationBinding binding,FileSnapshot file,bool needsInstallEvidence){
            Binding=binding;File=file;NeedsInstallEvidence=needsInstallEvidence;
        }
        public string Target {get{return Binding.Target;}}
        public bool CreatesFile {get{return !File.Exists;}}
    }
    internal sealed class ApplyService {
        internal static string CheckWeaponProfile(string profile,string graph){return ProfilePreflight.Check(profile,graph);}
        readonly FeatureEngine engine;readonly CurrentPeBuilder builder;readonly Action<string> processGuard;
        readonly Dictionary<string,TargetSnapshot> previews=new Dictionary<string,TargetSnapshot>(StringComparer.OrdinalIgnoreCase);
        internal ApplyService(FeatureEngine owner,CurrentPeBuilder current,Action<string> guard){engine=owner;builder=current;processGuard=guard;}
        internal FeatureInspection InspectFile(string path){
            return InspectTarget(InstallationBinding.Read(path));
        }
        internal FeatureInspection InspectTarget(InstallationBinding binding){
            byte[] bytes;var file=WindowsFileOps.Read(binding.Target,128*1024*1024,out bytes);if(!file.Exists)throw new IOException("目标文件不存在。");
            var snapshot=new TargetSnapshot(binding,file,bytes);
            CaptureCompanions(snapshot);
            previews[binding.Target]=snapshot;
            var inspection=engine.InspectObservedImage(bytes,file.SHA256,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,bytes));
            inspection.Snapshot=snapshot;inspection.HudShaderStatus=HudBackendResources.Status(snapshot,inspection.Config.HudWidescreenMode);if(inspection.Config.HudWidescreenMode!=0)inspection.Message+="\r\n"+inspection.HudShaderStatus;
            // P349 derives candidates from the current match; no fixed-mod hash gate.
            return inspection;
        }
        static void CaptureCompanions(TargetSnapshot snapshot){
            foreach(string relative in ResourcePlanner.TrackedPaths(snapshot).Where(p=>!AudioEnhancementComponents.Paths.Contains(p,StringComparer.OrdinalIgnoreCase)&&p!=AudioEnhancementComponents.ReceiptPath)){
                try{
                    var path=WindowsFileOps.ValidateRelative(snapshot.Binding,relative,true);
                    if(relative==ResourcePlanner.ResourcePack){
                        byte[] bytes;var file=WindowsFileOps.Read(path,256*1024*1024,out bytes);
                        snapshot.Companions[relative]=file;
                        snapshot.GesturePackCurrent=GestureResourcePack.IsCurrent(file,bytes);
                    }else if(AiServiceResources.IsManagedPath(relative)){
                        byte[] bytes;
                        snapshot.Companions[relative]=AiServiceResources.ReadMember(path,out bytes);
                    }else snapshot.Companions[relative]=WindowsFileOps.Read(path,256*1024*1024);
                }catch(Exception e){if(!(e is IOException)&&!(e is UnauthorizedAccessException)&&!(e is System.ComponentModel.Win32Exception))throw;snapshot.ObservationErrors[relative]=e.Message;}
            }
            snapshot.Audio=AudioEnhancementCompatibility.Capture(snapshot.Binding);
            foreach(var pair in snapshot.Audio.Files)snapshot.Companions[pair.Key]=pair.Value;
            foreach(string relative in AudioEnhancementComponents.Paths)if(!snapshot.Audio.Files.ContainsKey(relative))snapshot.ObservationErrors[relative]=snapshot.Audio.Error??"音频文件快照不可用。";
        }
        TargetSnapshot Preview(string path,string expected){
            if(String.IsNullOrEmpty(expected))throw new ArgumentException("应用必须绑定已读取的文件快照。");string physical=TargetPath.Resolve(path);TargetSnapshot snapshot;
            if(!previews.TryGetValue(physical,out snapshot)||snapshot.File.SHA256!=expected)throw new IOException("目标快照已过期，请先重新读取。");snapshot.Binding.Verify();return snapshot;
        }
        static void CheckRequests(TargetSnapshot snapshot,IEnumerable<ParticipantRequest> requests){
            var all=requests.ToArray();
            foreach(var r in all.Where(r=>r.Role!="exe")){
                FileSnapshot before;if(!snapshot.Companions.TryGetValue(r.RelativePath,out before)){
                    if(snapshot.AiServiceRootObserved&&snapshot.AiServiceRootIdentity==null&&!r.Before.Exists&&AiServiceResources.IsManagedPath(r.RelativePath))continue;
                    throw new IOException("资源快照不可用，请重读："+r.RelativePath);
                }
                if(!before.Same(r.Before,true))throw new IOException("资源在预览后改变，请重读："+r.RelativePath);
            }
        }
        static void RequireReadyForWrite(TargetSnapshot snapshot,TransactionCoordinator coordinator){
            if(coordinator.RecoverPending(snapshot.Binding))
                throw new IOException("已处理上次中断的写入，请重新读取磁盘状态。");
            WindowsFileOps.RequireMatch(snapshot.Binding.Target,snapshot.File,128*1024*1024);
            Bf2150Identity.Require(snapshot.Copy());
        }
        internal OperationResult Apply(string path,ValidatedSettings settings,string expected,bool repairAudio=false){
            var desired=settings.Copy();
            string referenceMod=SmokeResourceService.NormalizeEnabledTarget(desired.SmokeEnabled,desired.SmokeTargetMod);
            if(referenceMod!=desired.SmokeTargetMod){
                desired.SmokeTargetMod=referenceMod;
                settings=new ValidatedSettings(desired);
            }
            var snapshot=Preview(path,expected);using(var installLock=new InstallationLock(snapshot.Binding)){
                var coordinator=new TransactionCoordinator(installLock,null,processGuard);
                RequireReadyForWrite(snapshot,coordinator);
                List<ParticipantRequest> requests;
                HostOperationTiming.Stage("resource-planning");
                using(HostOperationTiming.Measure("resource-planning")){
                    var custom=new List<string>();
                    requests=ResourcePlanner.Plan(snapshot.Binding,desired,repairAudio,snapshot,custom);
                    CheckRequests(snapshot,requests);
                    if(repairAudio&&snapshot.Audio.Present!=0&&!snapshot.Audio.Official&&!snapshot.Audio.Owned)
                        custom.AddRange(AudioEnhancementComponents.Paths.Where(p=>snapshot.Audio.Files.ContainsKey(p)&&snapshot.Audio.Files[p].Exists));
                    if(custom.Count!=0)engine.ConfirmResourceOverwrite(custom.ToArray());
                }
                var planned=new HashSet<string>(requests.Select(r=>r.RelativePath),StringComparer.OrdinalIgnoreCase);
                var unchanged=snapshot.Companions.Where(pair=>!planned.Contains(pair.Key)).ToArray();
                bool installsAbsentAiService=snapshot.AiServiceRootIdentity==null&&desired.AiServiceRequired;
                Func<byte[],byte[]> pythonFinalizer;
                Action verifyPython;
                HostOperationTiming.Stage("python-planning");
                using(HostOperationTiming.Measure("python-planning"))
                    pythonFinalizer=PythonRuntimeUpgradeService.PlanApplyRoute(snapshot.Binding,snapshot.Copy(),requests,out verifyPython);
                Action<bool> verifyDependencies=verifyAiContents=>{
                    if(!installsAbsentAiService)AiServiceResources.RequireObservedRoot(snapshot);
                    foreach(var pair in unchanged){
                        string dependency=WindowsFileOps.ValidateRelative(snapshot.Binding,pair.Key,!pair.Value.Exists);
                        if(AiServiceResources.IsManagedPath(pair.Key)){
                            // Content is read at the commit barrier even if length and times still agree.
                            AiServiceResources.RequireUnchangedMember(dependency,pair.Value,verifyAiContents);
                        }else WindowsFileOps.RequireMatch(dependency,pair.Value,256*1024*1024);
                    }
                    if(verifyPython!=null)verifyPython();
                };
                HostOperationTiming.Stage("pe-build");
                var plan=builder.Plan(settings,pythonFinalizer);
                var image=builder.Build(plan);
                requests.Add(new ParticipantRequest("exe",snapshot.Binding.SelectedName,snapshot.File,image.Copy()));
                var result=coordinator.ExecuteWithStagedExe(snapshot.Binding,requests,"current",settings.Digest,builder.RuntimeBuildId,
                    (stage,bytes,sha256)=>{OutputVerifier.Verify(bytes,plan,plan.ImageLength);PatchEngine.VerifyWindowsImage(stage);},
                    ()=>verifyDependencies(false),installsAbsentAiService?(Action)(()=>AiServiceResources.RequireObservedRoot(snapshot)):null,
                    ()=>verifyDependencies(true));
                return Operation(result,snapshot.Binding,snapshot.File,repairAudio?"升级 / 修复音频组件并应用设置":"应用全部设置",repairAudio?"audio-enhancement-repair":"all-selected",image.SHA256);
            }
        }
        internal OperationResult ChangeFeature(string path,string id,bool enabled,int? threshold,bool parameterOnly){var inspection=InspectFile(path);var s=inspection.Config.Clone();if(!parameterOnly)s.Set(id,enabled);if(threshold.HasValue)s.Parameter(id,threshold.Value);return Apply(path,new ValidatedSettings(s),inspection.SHA256);}
        const int RestoreExecutableLimit=128*1024*1024;
        internal StockRestorePreview PreviewOriginalRestore(string path){
            var binding=InstallationBinding.ReadOriginalRestore(path);
            byte[] bytes;
            var file=WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,binding.SelectedName,true),RestoreExecutableLimit,out bytes);
            bool requireEvidence=!Bf2150Identity.CanReplace(bytes);
            if(requireEvidence)RequireRestoreInstallation(binding);
            return new StockRestorePreview(binding,file,requireEvidence);
        }

        static FileStream OpenRestoreEvidence(InstallationBinding binding,string relative){
            string path=WindowsFileOps.ValidateRelative(binding,relative,true);
            try{
                var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read);
                try{
                    if(!TargetPath.Same(path,TargetPath.ResolveHandle(stream.SafeFileHandle)))
                        throw new IOException("核对安装时文件路径已重定向："+path);
                    return stream;
                }catch{stream.Dispose();throw;}
            }catch(FileNotFoundException error){
                throw new InvalidDataException("无法确认战地2安装目录，缺少："+relative,error);
            }catch(DirectoryNotFoundException error){
                throw new InvalidDataException("无法确认战地2安装目录，缺少："+relative,error);
            }
        }

        static void RequireRestoreInstallation(InstallationBinding binding){
            // Existing recognisable EXEs suffice on their own. A missing or
            // damaged image instead needs both core DLLs and the base mod.
            foreach(string relative in new[]{"RendDX9.dll","dice_py.dll"}){
                using(var stream=OpenRestoreEvidence(binding,relative)){
                    try{
                        if(stream.Length>16*1024*1024)throw new InvalidDataException("核心库大小超限。");
                        byte[] bytes;
                        using(var reader=new BinaryReader(stream))bytes=reader.ReadBytes((int)stream.Length);
                        var image=PeDiskMap.Read(bytes);
                        if((BitConverter.ToUInt16(bytes,image.CharacteristicsOffset)&0x2000)==0)
                            throw new InvalidDataException("核心库不是 x86 DLL。");
                    }catch(InvalidDataException error){
                        throw new InvalidDataException("无法确认战地2安装目录，核心库无效："+relative,error);
                    }
                }
            }
            foreach(string relative in new[]{"mods/bf2/Init.con","mods/bf2/ServerArchives.con"}){
                using(var stream=OpenRestoreEvidence(binding,relative)){
                    if(stream.Length==0)throw new InvalidDataException("无法确认战地2安装目录，基础配置为空："+relative);
                }
            }
            const string archive="mods/bf2/Objects_server.zip";
            using(var stream=OpenRestoreEvidence(binding,archive)){
                if(stream.ReadByte()!=0x50||stream.ReadByte()!=0x4b||stream.ReadByte()!=3||stream.ReadByte()!=4)
                    throw new InvalidDataException("无法确认战地2安装目录，基础对象归档无效："+archive);
            }
        }

        internal OperationResult RestoreOriginal(StockRestorePreview preview,Action<string> transactionFault=null){
            if(preview==null)throw new ArgumentNullException("preview");
            var binding=preview.Binding;
            using(var installLock=new InstallationLock(binding)){
                var guard=processGuard??(Action<string>)GameProcess.PrepareForModification;
                var coordinator=new TransactionCoordinator(installLock,transactionFault,guard);
                guard(binding.Target);
                if(coordinator.RecoverPending(binding))
                    throw new IOException("已处理上次中断的写入，请重新确认恢复目标。");
                WindowsFileOps.RequireMatch(WindowsFileOps.ValidateRelative(binding,binding.SelectedName,true),preview.File,RestoreExecutableLimit);
                Action requireInstall=null;
                if(preview.NeedsInstallEvidence){
                    RequireRestoreInstallation(binding);
                    requireInstall=()=>RequireRestoreInstallation(binding);
                }
                bool preservedUnownedPythonSidecar;
                ParticipantRequest pythonSidecar;
                Action requireSidecarUnchanged;
                HostOperationTiming.Stage("python-planning");
                using(HostOperationTiming.Measure("python-planning"))
                    pythonSidecar=PythonRuntimeUpgradeService.PlanExactStockSidecarRemoval(binding,out preservedUnownedPythonSidecar,out requireSidecarUnchanged);

                string preservedSidecarNote=preservedUnownedPythonSidecar?
                    " 已保留 BF2.exe.manifest；其内容仍可能影响 Windows 加载的运行时。":"";
                if(pythonSidecar==null&&preview.File.SHA256==EmbeddedStock.Sha256){
                    previews.Remove(binding.Target);
                    return new OperationResult{Action="恢复内置原版",Module="restore-stock",Target=binding.Target,
                        BeforeSHA256=preview.File.SHA256,AfterSHA256=preview.File.SHA256,
                        Note="当前已是内置原版。"+preservedSidecarNote};
                }

                string restoreRole=pythonSidecar!=null?PythonRuntimeContract.Role:"exe";
                string outputKind=pythonSidecar!=null?PythonRuntimeContract.RestoreKind:"exact-stock";
                byte[] original=EmbeddedStock.Read();
                var requests=new List<ParticipantRequest>();
                if(pythonSidecar!=null)requests.Add(pythonSidecar);
                requests.Add(new ParticipantRequest(restoreRole,binding.SelectedName,preview.File,original));
                var commit=coordinator.ExecuteWithStagedExe(binding,requests,outputKind,null,null,
                    (stage,bytes,sha256)=>{
                        if(sha256!=EmbeddedStock.Sha256)throw new InvalidDataException("精确原版暂存校验失败。");
                        PatchEngine.VerifyWindowsImage(stage);
                    },requireSidecarUnchanged,requireInstall);
                var operation=Operation(commit,binding,preview.File,preview.CreatesFile?"创建内置原版":"恢复内置原版","restore-stock",EmbeddedStock.Sha256);
                // The restore preview has no companion observations to reuse.
                previews.Remove(binding.Target);
                if(pythonSidecar!=null)operation.Note+=" 已停用 BF2.exe.manifest 中的私有 Python 2.7 路由。";
                else operation.Note+=preservedSidecarNote;
                return operation;
            }
        }
        static OperationResult Operation(CommitResult commit,InstallationBinding binding,FileSnapshot before,string action,string module,string after){
            string workspace=String.IsNullOrEmpty(commit.JournalPath)?"":" 暂存目录 "+commit.JournalPath+"。";
            if(!commit.Success)throw new IOException((commit.Status=="FailedRolledBack"?"未应用，已恢复操作前文件。":
                commit.Status=="AbortedUnchanged"?"未应用，目标文件未提交。":"写入未完成。")+" "+commit.Message+workspace);
            return new OperationResult{Action=action,Module=module,Target=binding.Target,BeforeSHA256=before.SHA256,AfterSHA256=after,
                Note=commit.Message+workspace};
        }
    }
}
