using System;using System.IO;using System.Linq;using System.Collections.Generic;
namespace BF2Patcher {
    // Existing UI API, backed by the single stock/current build application.
    public sealed class FeatureEngine {
        public readonly FeatureCatalog Catalog;
        public CatalogStore Store{get;private set;}
        readonly CurrentPeBuilder builder;readonly ApplyService application;
        internal Func<string[],bool> ResourceOverwriteConfirmation;
        internal void ConfirmResourceOverwrite(string[] paths){if(ResourceOverwriteConfirmation==null||!ResourceOverwriteConfirmation(paths))throw new OperationCanceledException("已取消；尚未写入本次设置和资源。");}
        public FeatureEngine(FeatureCatalog catalog):this(catalog,null){}
        internal FeatureEngine(FeatureCatalog catalog,Action<string> fixtureProcessGuard){Catalog=catalog;builder=new CurrentPeBuilder(catalog);application=new ApplyService(this,builder,fixtureProcessGuard);}
        public static FeatureEngine OpenPacked(Stream stream){CatalogStore store=null;try{store=new CatalogStore(stream);if(store.NodeCount!=1)throw new InvalidDataException("产品只能包含一个当前运行时。");return new FeatureEngine(store.LoadNode(0)){Store=store};}catch{if(store!=null)store.Dispose();else if(stream!=null)stream.Dispose();throw;}}
        public static FeatureEngine Embedded(){var stream=typeof(FeatureEngine).Assembly.GetManifestResourceStream("catalog.bfc");if(stream==null)throw new InvalidDataException("当前功能目录缺失。");return OpenPacked(stream);}
        public FeatureInspection Inspect(byte[] bytes){return Inspect(bytes,null);}
        internal FeatureInspection Inspect(byte[] bytes,Func<byte[],byte[]> finalizer){
            return InspectObservedImage(bytes,PatchEngine.Hash(bytes),finalizer);
        }
        internal FeatureInspection InspectObservedImage(byte[] bytes,string sha256,Func<byte[],byte[]> finalizer){
            var inspection=new FeatureInspection{Supported=false,SHA256=sha256,Format="invalid",Config=new Settings(),Modules=new List<ModuleState>()};
            try{
                var read=ReadInstalledSettings(bytes,finalizer);inspection.Config=read.Copy();inspection.SettingsRecovery=read.Report;inspection.FamilyRecognized=true;
                inspection.RuntimeDiagnosticsCapability=read.Report.CurrentRuntimeDiagnostics;
                inspection.RequiresRebuild=!inspection.RuntimeDiagnosticsCapability;inspection.Supported=true;
                inspection.Format=inspection.RuntimeDiagnosticsCapability?"v2":sha256==EmbeddedStock.Sha256?"baseline":read.Report.Source;
                inspection.Message=inspection.RequiresRebuild
                    ?"已载入 "+ReleaseInfo.CandidateRevision+" 的默认设置。点击应用后从内嵌原版重建。"
                    :"已核对当前实现及已保存的设置。";
                foreach(var m in Catalog.Modules)inspection.Modules.Add(new ModuleState{Id=m.Id,Name=m.Name,Enabled=SettingsRegistry.FeatureEnabled(m.Id,inspection.Config)});
            }catch(InvalidDataException e){inspection.Message=e.Message;inspection.RequiresRebuild=false;}
            return inspection;
        }
        public FeatureInspection InspectFile(string path){return application.InspectFile(path);}
        internal FeatureInspection InspectBoundFile(InstallationBinding binding){return application.InspectTarget(binding);}
        public byte[] Configure(byte[] input,Settings values){Bf2150Identity.Require(input);return builder.Build(new ValidatedSettings(values)).Copy();}
        public byte[] Transform(byte[] input,string id,bool on,int? threshold=null,bool parameterOnly=false){var s=ReadInstalledSettings(input,null).Copy();if(!parameterOnly)s.Set(id,on);if(threshold.HasValue)s.Parameter(id,threshold.Value);return builder.Build(new ValidatedSettings(s)).Copy();}
        public OperationResult ChangeFile(string path,string id,bool enable,int? threshold=null,bool parameterOnly=false){return application.ChangeFeature(path,id,enable,threshold,parameterOnly);}
        public OperationResult ChangeFileSettings(string path,Settings settings,string expectedSHA256){return application.Apply(path,new ValidatedSettings(settings),expectedSHA256);}
        public OperationResult RepairAudioComponents(string path,Settings settings,string expectedSHA256){if(!settings.AudioEnhancementEnabled)throw new InvalidOperationException("请先选择开启音频修复增强；现有设置不会自动开启。");return application.Apply(path,new ValidatedSettings(settings),expectedSHA256,repairAudio:true);}
        internal SettingsReadResult ReadInstalledSettings(byte[] bytes,Func<byte[],byte[]> inputFinalizer){
            Bf2150Identity.Require(bytes);
            var read=SettingsRecord.Read(bytes);
            if(!builder.IsExactCurrent(bytes,read,inputFinalizer))
                return read.Producer==null?read:SettingsRecord.Defaults("rebuild","CURRENT_IMPLEMENTATION_REQUIRED",read.Report.HasTable);
            read.Report.CurrentRuntimeDiagnostics=true;
            return read;
        }
        internal byte[] RebuildForPythonRoute(byte[] bytes,Func<byte[],byte[]> inputFinalizer,Func<byte[],byte[]> outputFinalizer){
            return builder.Build(new ValidatedSettings(ReadInstalledSettings(bytes,inputFinalizer).Copy()),outputFinalizer).Copy();
        }
        public StockRestorePreview PreviewOriginalRestore(string path){return application.PreviewOriginalRestore(path);}
        public OperationResult RestoreOriginal(StockRestorePreview preview){return application.RestoreOriginal(preview);}
        public static bool IsLargeAddressAware(byte[] bytes){var pe=PeDiskMap.Read(bytes);return (bytes[pe.CharacteristicsOffset]&32)!=0;}
        public static uint Checksum(byte[] bytes,int offset){ulong sum=0;for(int i=0;i<bytes.Length;i+=2){if(i==offset||i==offset+2)continue;sum+=(uint)(bytes[i]|(i+1<bytes.Length?bytes[i+1]<<8:0));sum=(sum&65535)+(sum>>16);}sum=(sum&65535)+(sum>>16);return (uint)(sum+(uint)bytes.Length);}
    }
}
