using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;

namespace BF2Patcher {
    public static class HostImageReadTests {
        static void Check(bool value,string message){if(!value)throw new InvalidOperationException(message);}
        static double Time(Action action){var timer=Stopwatch.StartNew();action();return timer.Elapsed.TotalMilliseconds;}

        public static void Prepare(string root){
            string stock=PathIn(root,"stock"),current=PathIn(root,"current");
            var image=EmbeddedStock.Read();
            File.WriteAllBytes(stock,image);
            var engine=FeatureEngine.Embedded();
            using(engine.Store)File.WriteAllBytes(current,engine.Configure(image,new Settings()));
        }
        static string PathIn(string root,string name){
            string folder=Path.Combine(root,name);
            Directory.CreateDirectory(folder);
            return Path.Combine(folder,"BF2.exe");
        }
        public static string Measure(string root,int trials){
            string stock=PathIn(root,"stock"),current=PathIn(root,"current");
            var results=new List<object>();
            for(int i=0;i<trials;i++){
                FeatureEngine engine=null;
                double embedded=Time(()=>engine=FeatureEngine.Embedded());
                using(engine.Store){
                    var stockInspect=Time(()=>Check(engine.InspectFile(stock).Format=="baseline","stock inspection"));
                    var currentInspect=Time(()=>Check(engine.InspectFile(current).RuntimeDiagnosticsCapability,"current inspection"));
                    results.Add(new{embedded,stockInspect,currentInspect});
                }
            }
            return PatchEngine.Serializer().Serialize(results);
        }
        public static string Verify(string root){
            var stock=File.ReadAllBytes(PathIn(root,"stock"));
            var current=File.ReadAllBytes(PathIn(root,"current"));
            var engine=FeatureEngine.Embedded();
            using(engine.Store){
                var defaultConfig=new Settings();
                var plan=new CurrentPeBuilder(engine.Catalog).Plan(new ValidatedSettings(defaultConfig));
                Check(engine.Inspect(stock).Format=="baseline","stock classification");
                Check(engine.Inspect(current).RuntimeDiagnosticsCapability,"recognized current image");
                string target=PathIn(root,"current");
                var targetRead=MainForm.ReadTarget(engine,target);
                Check(targetRead.Error==null&&targetRead.Inspection.SHA256==PatchEngine.Hash(current)&&
                    targetRead.Version==Bf2150Identity.VersionDescription(target),"bound read reports the observed bytes and file version");
                Check(engine.Configure(stock,defaultConfig).SequenceEqual(current),"identical default image");
                var legacyWithoutLaa=(byte[])current.Clone();
                legacyWithoutLaa[PeDiskMap.Read(legacyWithoutLaa).CharacteristicsOffset]&=0xdf;
                var legacyRead=engine.Inspect(legacyWithoutLaa);
                Check(legacyRead.Config.LargeAddressAware&&legacyRead.RequiresRebuild&&
                    legacyRead.SettingsRecovery.RecoveredCount==0,
                    "an image edited outside the current builder requires rebuilding with current defaults");
                var forced=engine.Configure(legacyWithoutLaa,new Settings{LargeAddressAware=false});
                Check(FeatureEngine.IsLargeAddressAware(forced)&&engine.Inspect(forced).RuntimeDiagnosticsCapability,"modified EXE always sets and verifies LAA");
                var restoreTarget=PathIn(root,"exact-stock-restore");
                File.WriteAllBytes(restoreTarget,forced);
                var restoreEngine=new FeatureEngine(engine.Catalog,path=>{
                    if(!TargetPath.Same(path,restoreTarget))throw new IOException("Target is outside the restore fixture.");
                });
                var restore=restoreEngine.RestoreOriginal(restoreEngine.PreviewOriginalRestore(restoreTarget));
                Check(restore.AfterSHA256==EmbeddedStock.Sha256&&File.ReadAllBytes(restoreTarget).SequenceEqual(stock),"restore uses exact original bytes");
                string schema=engine.Catalog.TemplateSHA256;
                engine.Catalog.TemplateSHA256=new string('0',64);
                engine.Catalog.Append="!";
                engine.Catalog.Conditional.First().Before="00";
                engine.Catalog.Edits.First().Offset=Int32.MinValue;
                Check(engine.Configure(stock,defaultConfig).SequenceEqual(current),"public catalog mutations did not alter the frozen builder");
                engine.Catalog.TemplateSHA256=schema;
                var differentSettings=new Settings{CustomKitBackgroundOpacity=49};
                var alternate=engine.Configure(stock,differentSettings);
                Check(engine.Inspect(alternate).RuntimeDiagnosticsCapability&&engine.Inspect(alternate).Config.CustomKitBackgroundOpacity==49,"distinct valid settings");
                var changed=(byte[])current.Clone();
                changed[1024]^=1;
                Check(engine.Inspect(changed).RequiresRebuild,"modified body");
                changed=(byte[])current.Clone();
                changed[current.Length-1]^=1;
                Check(engine.Inspect(changed).RequiresRebuild,"modified settings footer");
                changed=(byte[])current.Clone();
                changed[PeDiskMap.Read(changed).ChecksumOffset]^=1;
                Check(engine.Inspect(changed).RequiresRebuild,"modified checksum with intact binding");
                var producer=plan.Producer;
                var oldProducer=new ProducerIdentity(producer.ProductVersion,producer.RuntimeAbi,new string('0',64),
                    producer.StockSha256,producer.RegistrySha256,producer.NativeProjectionSha256);
                var oldImage=SettingsRecord.Append(plan.CopyFinalImage(),plan.Settings,oldProducer);
                Check(SettingsRecord.Read(oldImage).Report.ImageBindingMatches&&engine.Inspect(oldImage).RequiresRebuild,"wrong producer in a valid envelope");
                var nonstandard=plan.CopyFinalImage();
                nonstandard[1024]^=1;
                nonstandard=SettingsRecord.Append(AiNativeBuildIdentity.SealFinalImage(nonstandard),plan.Settings,producer);
                Check(SettingsRecord.Read(nonstandard).Report.ImageBindingMatches&&engine.Inspect(nonstandard).RequiresRebuild,"resealed nonstandard image");
                var wrongSettings=new Settings{AimMs=defaultConfig.AimMs==321?322:321};
                var mismatched=SettingsRecord.Append(plan.CopyFinalImage(),new ValidatedSettings(wrongSettings),producer);
                Check(SettingsRecord.Read(mismatched).Report.ImageBindingMatches&&engine.Inspect(mismatched).RequiresRebuild,"valid table describing a different image");
                var route=PythonRuntimeUpgradeService.CreateEnableRouteTransform(InstallationBinding.Read(PathIn(root,"current")));
                var routed=engine.RebuildForPythonRoute(current,null,route);
                Check(!routed.SequenceEqual(current)&&engine.Inspect(routed,route).RuntimeDiagnosticsCapability&&!engine.Inspect(routed).RuntimeDiagnosticsCapability,"route-aware exact classification");
            }
            return "16 image identity and builder isolation checks passed.";
        }
    }
}
