using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Xml;
namespace BF2Patcher {
    internal static class PythonFirstApplyTests {
        static int passed;
        static void Check(bool value,string name){if(!value)throw new Exception("FAIL "+name);passed++;Console.WriteLine("PASS "+name);}
        static byte[] Entry(ZipArchive archive,string name){using(var input=archive.GetEntry(name).Open())using(var output=new MemoryStream()){input.CopyTo(output);return output.ToArray();}}
        static Dictionary<string,byte[]> Bundle(){using(var input=Assembly.GetExecutingAssembly().GetManifestResourceStream(PythonRuntimeContract.BundleResource))using(var archive=new ZipArchive(input,ZipArchiveMode.Read,false))return archive.Entries.ToDictionary(e=>e.FullName,e=>Entry(archive,e.FullName));}
        static byte[] Stock(string path){using(var input=File.OpenRead(path))using(var gzip=new GZipStream(input,CompressionMode.Decompress))using(var output=new MemoryStream()){gzip.CopyTo(output);return output.ToArray();}}
        sealed class StockRuntimeFiles {
            internal readonly byte[] Dice,Library;
            internal StockRuntimeFiles(string root){
                Dice=File.ReadAllBytes(Path.Combine(root,"dice_py.dll"));
                Library=File.ReadAllBytes(Path.Combine(root,"pylib-2.3.4.zip"));
            }
        }
        static string Seed(string basePath,string name,byte[] stock,byte[] library,StockRuntimeFiles runtime=null){
            string root=Path.Combine(basePath,name.Substring(0,Math.Min(name.Length,12))+"-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(root);
            File.WriteAllBytes(Path.Combine(root,"BF2.exe"),stock);
            File.WriteAllBytes(Path.Combine(root,"dice_py.dll"),runtime==null?Encoding.ASCII.GetBytes("root dice unchanged"):runtime.Dice);
            File.WriteAllBytes(Path.Combine(root,"sqlite3.dll"),Encoding.ASCII.GetBytes("root sqlite unchanged"));
            if(runtime!=null)File.WriteAllBytes(Path.Combine(root,"pylib-2.3.4.zip"),runtime.Library);
            if(library!=null)File.WriteAllBytes(Path.Combine(root,"pylib2.7.12.zip"),library);
            return root;
        }
        static TransactionJournal[] Journals(InstallationBinding binding){return TransactionCoordinator.JournalDirectories(binding).Select(p=>TransactionJournal.OpenForTarget(binding,WindowsFileOps.Relative(binding,p),null)).ToArray();}
        static PythonRuntimeRouteState Route(string exe){var b=InstallationBinding.Read(exe);byte[] app=null,assembly=null;string p=Path.Combine(b.Root,PythonRuntimeContract.ApplicationManifestFile),q=Path.Combine(b.Root,PythonRuntimeContract.PrivateAssemblyManifestFile);if(File.Exists(p))app=File.ReadAllBytes(p);if(File.Exists(q))assembly=File.ReadAllBytes(q);return PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),app,assembly);}
        static Dictionary<string,FileSnapshot> Cache(InstallationBinding binding){return PythonRuntimeContract.TargetPaths.Where(p=>p!="BF2.exe"&&p!=PythonRuntimeContract.ApplicationManifestFile).ToDictionary(p=>p,p=>WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,p,true),64*1024*1024));}
        static bool SameCache(InstallationBinding binding,Dictionary<string,FileSnapshot> before){return before.All(p=>p.Value.Same(WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,p.Key,true),64*1024*1024),true));}
        static void RootDlls(string root,string label,StockRuntimeFiles runtime=null){
            byte[] originalDice=runtime==null?Encoding.ASCII.GetBytes("root dice unchanged"):runtime.Dice;
            Check(File.ReadAllBytes(Path.Combine(root,"dice_py.dll")).SequenceEqual(originalDice)&&
                File.ReadAllBytes(Path.Combine(root,"sqlite3.dll")).SequenceEqual(Encoding.ASCII.GetBytes("root sqlite unchanged"))&&
                (runtime==null||File.ReadAllBytes(Path.Combine(root,"pylib-2.3.4.zip")).SequenceEqual(runtime.Library)),
                label+"-keeps-the-root-runtime-byte-for-byte");
        }
        static bool NoPrivateRuntime(string root){
            return !Directory.Exists(Path.Combine(root,PythonRuntimeRouting.PrivateDirectory))&&
                !File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile));
        }
        static bool IsOriginalPythonRoute(string exe){
            var bytes=File.ReadAllBytes(exe);
            return Route(exe)==PythonRuntimeRouteState.Disabled&&!PythonRuntimeRouting.PatchedImageHasStaticRoute(bytes)&&
                Encoding.ASCII.GetString(bytes).Contains(PythonRuntimeRouting.OriginalSysPathPrefix);
        }
        static bool HasRuntimeTransaction(IEnumerable<TransactionJournal> journals){
            return journals.Any(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind||j.Descriptor.OutputKind==PythonRuntimeContract.RestoreKind);
        }
        static void TestExplicitInstallReuseDisableRepair(string basePath,byte[] stock,Dictionary<string,byte[]> bundle,StockRuntimeFiles runtime){
            string root=Seed(basePath,"first-reuse",stock,null,runtime),exe=Path.Combine(root,"BF2.exe");var binding=InstallationBinding.Read(exe);var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                Func<byte[],byte[]> canonical=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                var status=PythonRuntimeUpgradeService.Inspect(exe,new PythonRuntimeInspectionContext(null,null),canonical);
                Check(status.State.Contains("optional upgrade")&&status.CanInstall&&!status.IsInstalled&&!status.CanRestore,"unselected-status-explains-manual-optional-install");
                Check(Journals(binding).Length==0&&NoPrivateRuntime(root),"inspection-alone-does-not-install-or-create-choice-state");
                var read=engine.InspectFile(exe);var desired=read.Config.Clone();desired.CustomKitBackgroundOpacity=51;
                var expected=SettingsRecord.Read(engine.Configure(stock,desired)).Copy();
                var result=engine.ChangeFileSettings(exe,desired,read.SHA256);
                Check(IsOriginalPythonRoute(exe)&&NoPrivateRuntime(root),"first-ordinary-Apply-keeps-native-Python-2.3-and-creates-no-private-files");
                Check(SettingsRegistry.Equal(expected,SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),"first-Apply-keeps-requested-settings-and-the-existing-canonical-normalization");
                var journals=Journals(binding);
                Check(journals.Length==1&&journals[0].Descriptor.OutputKind=="current"&&journals[0].Terminal=="COMMITTED","first-ordinary-Apply-commits-only-settings");
                Check(!result.Note.Contains("已启用的 Python 2.7 已先通过独立事务维护"),"first-Apply-does-not-claim-runtime-maintenance");
                read=engine.InspectFile(exe);engine.ChangeFileSettings(exe,read.Config.Clone(),read.SHA256);
                journals=Journals(binding);
                Check(journals.Length==2&&!HasRuntimeTransaction(journals)&&IsOriginalPythonRoute(exe)&&NoPrivateRuntime(root),"ordinary-Apply-remains-opt-out-until-an-explicit-install");
                status=PythonRuntimeUpgradeService.Inspect(exe,new PythonRuntimeInspectionContext(null,null),canonical);
                byte[] beforeInstall=File.ReadAllBytes(exe);
                bool refused=false;try{PythonRuntimeUpgradeService.Install(exe,false,status.ExecutableSha256,canonical);}catch(OperationCanceledException){refused=true;}
                Check(refused&&File.ReadAllBytes(exe).SequenceEqual(beforeInstall)&&NoPrivateRuntime(root)&&Journals(binding).Length==2,"declining-explicit-install-does-not-change-the-target");
                PythonRuntimeUpgradeService.Install(exe,true,status.ExecutableSha256,canonical);
                journals=Journals(binding);
                Check(Route(exe)==PythonRuntimeRouteState.Enabled&&journals.Length==3&&journals.Count(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind&&j.Terminal=="COMMITTED")==1,"confirmed-manual-Install-enables-Python-and-commits-one-runtime-transaction");
                Check(SettingsRegistry.Equal(expected,SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),"manual-Install-carries-forward-pre-existing-settings");
                var cached=Cache(binding);read=engine.InspectFile(exe);result=engine.ChangeFileSettings(exe,read.Config.Clone(),read.SHA256);
                Check(Route(exe)==PythonRuntimeRouteState.Enabled&&Journals(binding).Length==4&&Journals(binding).Count(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)==1,"ordinary-Apply-preserves-the-explicitly-enabled-runtime-without-a-second-install");
                Check(SameCache(binding,cached)&&!result.Note.Contains("已启用的 Python 2.7 已先通过独立事务维护"),"valid-cache-is-not-rewritten-or-reported-as-maintained");
                string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);File.Delete(privateDice);read=engine.InspectFile(exe);engine.ChangeFileSettings(exe,read.Config.Clone(),read.SHA256);
                Check(File.ReadAllBytes(privateDice).SequenceEqual(bundle["dice_py.dll"])&&Journals(binding).Count(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)==2,"later-Apply-repairs-a-missing-owned-file-after-manual-install");
                File.Delete(privateDice);
                var damagedOwnedCache=Cache(binding);
                Check(PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"managed-route-with-missing-private-runtime-still-offers-return");
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),null));
                cached=Cache(binding);int before=Journals(binding).Length;
                Check(SameCache(binding,damagedOwnedCache)&&!File.Exists(privateDice),"managed-restore-does-not-repair-or-remove-the-private-cache");
                status=PythonRuntimeUpgradeService.Inspect(exe);Check(status.State.Contains("explicitly disabled"),"committed-restore-is-the-explicit-OFF-state-not-an-unselected-default");
                read=engine.InspectFile(exe);desired=read.Config.Clone();desired.CustomKitBackgroundOpacity=52;engine.ChangeFileSettings(exe,desired,read.SHA256);
                Check(Route(exe)==PythonRuntimeRouteState.Disabled&&Journals(binding).Length==before+1,"ordinary-Apply-after-explicit-disable-does-not-re-enable-Python");
                Check(SameCache(binding,cached)&&Journals(binding).Count(j=>j.Descriptor.OutputKind==PythonRuntimeContract.UpgradeKind)==2,"explicit-OFF-keeps-inactive-cache-and-has-no-new-Python-transaction");
                RootDlls(root,"first-repeat-repair-and-explicit-OFF",runtime);
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestEarlierEnabledWithoutJournal(string basePath,byte[] stock,byte[] library,Dictionary<string,byte[]> bundle,StockRuntimeFiles runtime){
            string root=Seed(basePath,"old-enabled",stock,library,runtime),exe=Path.Combine(root,"BF2.exe");var binding=InstallationBinding.Read(exe);var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                var route=PythonRuntimeRouting.CreateArtifacts(bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
                Directory.CreateDirectory(Path.Combine(root,PythonRuntimeRouting.PrivateDirectory));
                var files=new Dictionary<string,byte[]>{{PythonRuntimeContract.DiceFile,bundle["dice_py.dll"]},{PythonRuntimeContract.SqliteFile,bundle["sqlite3.dll"]},{PythonRuntimeContract.DiceZipFile,route.DiceZip},{PythonRuntimeContract.PrivateLibraryFile,bundle[PythonRuntimeContract.LibraryFile]},{PythonRuntimeContract.PrivateAssemblyManifestFile,route.PrivateAssemblyManifest},{PythonRuntimeContract.ApplicationManifestFile,route.ApplicationManifest},{PythonRuntimeContract.LicenseFile,bundle["LICENSE"]}};
                foreach(var p in files)File.WriteAllBytes(Path.Combine(root,p.Key),p.Value);
                File.WriteAllBytes(exe,engine.RebuildForPythonRoute(stock,null,PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                var cached=Cache(binding);var status=PythonRuntimeUpgradeService.Inspect(exe);
                Check(status.IsInstalled&&status.CanRestore&&Journals(binding).Length==0,"verified-earlier-route-offers-manual-disable-without-creating-ownership-history");
                var read=engine.InspectFile(exe);var desired=read.Config.Clone();desired.CustomKitBackgroundOpacity=51;
                engine.ChangeFileSettings(exe,desired,read.SHA256);
                Check(Route(exe)==PythonRuntimeRouteState.Enabled&&SameCache(binding,cached),"ordinary-Apply-preserves-the-earlier-route-and-reuses-its-cache");
                Check(Journals(binding).Length==1&&Journals(binding)[0].Descriptor.OutputKind=="current","ordinary-Apply-does-not-adopt-unrecorded-cache-ownership");

                byte[] activeImage=File.ReadAllBytes(exe);
                string activeHash=PatchEngine.Hash(activeImage);
                Func<byte[],byte[]> disable=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),null);
                foreach(string label in new[]{"missing-confirmation","stale-confirmation"}){
                    bool called=false;
                    bool refused=false;
                    try{PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>{called=true;return disable(input);},
                        label=="missing-confirmation"?null:new string('0',64));}
                    catch(InvalidOperationException){refused=true;}
                    catch(OperationCanceledException){refused=true;}
                    catch(IOException){refused=true;}
                    Check(refused&&!called&&File.ReadAllBytes(exe).SequenceEqual(activeImage)&&Journals(binding).Length==1,
                        label+"-cannot-disable-an-unjournaled-route");
                }
                string manifestPath=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
                string manifest=Encoding.UTF8.GetString(route.ApplicationManifest);
                foreach(string editedManifest in new[]{
                    manifest.Replace("name=\"BF2OE.CPython27\" version=\"1.0.0.0\"","name=\"BF2OE.CPython27\" version=\"9.9.9.9\""),
                    manifest.Replace("</assembly>",Dependency("BF2OE.CPython27")+"</assembly>"),
                    manifest.Replace("</assembly>","<incomplete></assembly>")}){
                    byte[] edited=Encoding.UTF8.GetBytes(editedManifest);
                    File.WriteAllBytes(manifestPath,edited);
                    Check(!PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"changed-or-ambiguous-manifest-is-not-offered-for-restore");
                    bool called=false;
                    bool refused=false;
                    try{PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>{called=true;return disable(input);},activeHash);}
                    catch(InvalidOperationException){refused=true;}
                    catch(InvalidDataException){refused=true;}
                    catch(IOException){refused=true;}
                    Check(refused&&!called&&File.ReadAllBytes(exe).SequenceEqual(activeImage)&&File.ReadAllBytes(manifestPath).SequenceEqual(edited)&&
                        Journals(binding).Length==1,"changed-or-ambiguous-manifest-is-left-untouched");
                }
                File.WriteAllBytes(manifestPath,route.ApplicationManifest);

                string nativeLibrary=Path.Combine(root,"pylib-2.3.4.zip");
                File.Delete(nativeLibrary);
                Check(!PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"missing-native-standard-library-disables-return");
                bool missingRefused=false,missingBuilt=false;
                try{PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>{missingBuilt=true;return disable(input);},activeHash);}
                catch(InvalidOperationException){missingRefused=true;}
                catch(InvalidDataException){missingRefused=true;}
                catch(IOException){missingRefused=true;}
                Check(missingRefused&&!missingBuilt&&File.ReadAllBytes(exe).SequenceEqual(activeImage)&&
                    File.ReadAllBytes(manifestPath).SequenceEqual(route.ApplicationManifest)&&Journals(binding).Length==1,
                    "missing-native-runtime-is-rechecked-before-any-change");
                File.WriteAllBytes(nativeLibrary,runtime.Library);
                string nativeDice=Path.Combine(root,"dice_py.dll");
                File.WriteAllBytes(nativeDice,bundle["dice_py.dll"]);
                Check(!PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"root-interpreter-replaced-by-2.7-disables-return");
                File.WriteAllBytes(nativeDice,runtime.Dice);
                File.WriteAllBytes(nativeLibrary,Encoding.ASCII.GetBytes("not a zip"));
                Check(!PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"corrupt-native-standard-library-disables-return");
                File.WriteAllBytes(nativeLibrary,runtime.Library);

                byte[] editedImage=(byte[])activeImage.Clone();
                string routeSource=PythonRuntimeRouting.RoutedPythonSource(activeImage);
                int routeAt=Encoding.ASCII.GetString(activeImage).IndexOf(routeSource,StringComparison.Ordinal);
                int errorAt=routeSource.IndexOf("cannot resolve private",StringComparison.Ordinal);
                Check(routeAt>=0&&errorAt>=0,"earlier-fixture-contains-the-seeded-route-source");
                editedImage[routeAt+errorAt]=(byte)'C';
                File.WriteAllBytes(exe,editedImage);
                Check(Route(exe)==PythonRuntimeRouteState.Enabled&&!PythonRuntimeUpgradeService.Inspect(exe).CanRestore,
                    "structural-route-recognition-alone-does-not-authorize-legacy-disable");
                bool alteredSourceRefused=false;
                bool alteredSourceBuilt=false;
                try{PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>{alteredSourceBuilt=true;return disable(input);},PatchEngine.Hash(editedImage));}
                catch(InvalidOperationException){alteredSourceRefused=true;}
                catch(InvalidDataException){alteredSourceRefused=true;}
                catch(IOException){alteredSourceRefused=true;}
                Check(alteredSourceRefused&&!alteredSourceBuilt&&File.ReadAllBytes(exe).SequenceEqual(editedImage)&&
                    Journals(binding).Length==1,"legacy-disable-rechecks-the-exact-route-source-under-lock");
                File.WriteAllBytes(exe,activeImage);

                cached=Cache(binding);
                Check(PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"exact-earlier-route-becomes-restorable-after-fixture-repair");
                bool noncanonicalRefused=false;
                try{PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>stock,activeHash);}
                catch(InvalidDataException){noncanonicalRefused=true;}
                Check(noncanonicalRefused&&File.ReadAllBytes(exe).SequenceEqual(activeImage)&&
                    File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)).SequenceEqual(route.ApplicationManifest)&&
                    Journals(binding).Length==1,"route-free-output-with-lost-settings-is-rejected-before-any-change");
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,disable,activeHash);
                Check(IsOriginalPythonRoute(exe)&&!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),
                    "explicit-legacy-disable-rebuilds-BF2-and-removes-the-exact-route-sidecar");
                Check(SettingsRegistry.Equal(SettingsRecord.Read(activeImage).Copy(),SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),
                    "legacy-disable-preserves-current-settings");
                Check(SameCache(binding,cached),"legacy-disable-leaves-inactive-cache-untouched");
                var journals=Journals(binding);
                var restored=journals.Single(j=>j.Descriptor.OutputKind==PythonRuntimeContract.RestoreKind);
                Check(journals.Length==2&&restored.Terminal=="COMMITTED"&&PythonRuntimeContract.IsRuntimeOnlyDescriptor(restored.Descriptor),
                    "legacy-disable-records-one-real-committed-route-only-transaction");
                var sidecar=restored.Descriptor.Participants.Single(item=>TargetPath.Same(item.RelativePath,PythonRuntimeContract.ApplicationManifestFile));
                Check(sidecar.Action=="remove"&&!sidecar.After.Exists&&sidecar.Backup.Exists&&
                    File.ReadAllBytes(WindowsFileOps.ValidateRelative(binding,sidecar.BackupName,false)).SequenceEqual(route.ApplicationManifest),
                    "legacy-disable-retains-the-exact-original-sidecar-for-rollback");
                status=PythonRuntimeUpgradeService.Inspect(exe);
                Check(!status.IsInstalled&&!status.CanRestore&&status.State.Contains("explicitly disabled"),"legacy-disable-readable-as-explicit-off");
                read=engine.InspectFile(exe);desired=read.Config.Clone();desired.CustomKitBackgroundOpacity=52;
                engine.ChangeFileSettings(exe,desired,read.SHA256);
                Check(IsOriginalPythonRoute(exe)&&SameCache(binding,cached)&&Journals(binding).Length==3&&
                    Journals(binding).Count(j=>PythonRuntimeContract.IsRuntimeOnlyKind(j.Descriptor.OutputKind))==1,
                    "later-Apply-keeps-Python-2.3-without-installing-again");
                RootDlls(root,"earlier-route-disable",runtime);
                File.Delete(Path.Combine(root,PythonRuntimeContract.PrivateLibraryFile));
                var afterDisable=PythonRuntimeUpgradeService.Inspect(exe,new PythonRuntimeInspectionContext(null,null),
                    input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                Check(afterDisable.CanInstall,"legacy-return-with-a-missing-private-library-can-reenable");
                PythonRuntimeUpgradeService.Install(exe,true,afterDisable.ExecutableSha256,
                    input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                var rebuiltCache=Cache(binding);
                Check(Route(exe)==PythonRuntimeRouteState.Enabled&&cached.All(p=>rebuiltCache[p.Key].Exists&&rebuiltCache[p.Key].SHA256==p.Value.SHA256),
                    "later-explicit-upgrade-recreates-missing-library-and-keeps-exact-cache-content");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static string Dependency(string name){
            return "<dependency><dependentAssembly><assemblyIdentity type=\"win32\" name=\""+name+
                "\" version=\"1.0.0.0\" processorArchitecture=\"x86\"/></dependentAssembly></dependency>";
        }
        static void TestEarlierRouteWithBrokenCache(string basePath,byte[] stock,Dictionary<string,byte[]> bundle,StockRuntimeFiles runtime,string kind){
            string root=Seed(basePath,"broken-"+kind,stock,null,runtime),exe=Path.Combine(root,"BF2.exe");
            var binding=InstallationBinding.Read(exe);
            var source=FeatureEngine.Embedded();
            var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                var settings=SettingsRecord.Read(stock).Copy();
                settings.CustomKitBackgroundOpacity=42;
                byte[] routeFree=engine.Configure(stock,settings);
                byte[] active=engine.RebuildForPythonRoute(routeFree,null,PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                File.WriteAllBytes(exe,active);
                var route=PythonRuntimeRouting.CreateArtifacts(bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
                string sidecarPath=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
                byte[] originalManifest=null;
                if(kind!="missing-sidecar"){
                    string sidecar=Encoding.UTF8.GetString(route.ApplicationManifest);
                    if(kind=="mixed-sidecar"||kind=="unrelated-sidecar"){
                        if(kind=="unrelated-sidecar")sidecar=sidecar.Replace("name=\"BF2OE.CPython27\"","name=\"Example.Other.Assembly\"");
                        else sidecar=sidecar.Replace("</assembly>",Dependency("Example.Other.Assembly")+"</assembly>");
                        sidecar=sidecar.Replace("</assembly>","<!-- keep-comment --><description>Third-party settings</description></assembly>");
                    }
                    originalManifest=Encoding.UTF8.GetBytes(sidecar);
                    File.WriteAllBytes(sidecarPath,originalManifest);
                }
                // An incomplete 2.7 cache can contain arbitrary changed files.
                // Its private assembly manifest, DLLs, or libraries are not prerequisites.
                string cacheDice=Path.Combine(root,PythonRuntimeContract.DiceFile);
                Directory.CreateDirectory(Path.GetDirectoryName(cacheDice));
                File.WriteAllBytes(cacheDice,Encoding.ASCII.GetBytes("changed private DLL"));
                var cache=Cache(binding);
                var status=PythonRuntimeUpgradeService.Inspect(exe);
                Check(status.CanRestore&&!status.CanInstall&&Journals(binding).Length==0,
                    kind+"-offers-stock-return-independently-of-broken-private-2.7");
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),null),status.ExecutableSha256);
                Check(IsOriginalPythonRoute(exe)&&SettingsRegistry.Equal(SettingsRecord.Read(active).Copy(),SettingsRecord.Read(File.ReadAllBytes(exe)).Copy())&&
                    SameCache(binding,cache),kind+"-restores-native-route-settings-and-preserves-broken-cache");
                var restored=Journals(binding).Single();
                Check(restored.Descriptor.OutputKind==PythonRuntimeContract.RestoreKind&&restored.Terminal=="COMMITTED"&&
                    PythonRuntimeContract.IsRuntimeOnlyDescriptor(restored.Descriptor),kind+"-records-a-real-restore");
                string[] paths=restored.Descriptor.Participants.Select(item=>item.RelativePath).ToArray();
                bool changesSidecar=kind=="pure-sidecar"||kind=="mixed-sidecar";
                Check(paths.OrderBy(x=>x).SequenceEqual((changesSidecar?PythonRuntimeContract.RoutePaths:new[]{"BF2.exe"}).OrderBy(x=>x)),
                    kind+"-only-unchanged-sidecar-is-excluded-from-transaction");
                if(changesSidecar){
                    var sidecar=restored.Descriptor.Participants.Single(item=>TargetPath.Same(item.RelativePath,PythonRuntimeContract.ApplicationManifestFile));
                    Check(sidecar.Backup.Exists&&File.ReadAllBytes(WindowsFileOps.ValidateRelative(binding,sidecar.BackupName,false)).SequenceEqual(originalManifest),
                        kind+"-archives-original-sidecar");
                }
                if(kind=="mixed-sidecar"){
                    var xml=new XmlDocument();
                    xml.Load(sidecarPath);
                    var names=xml.GetElementsByTagName("assemblyIdentity").Cast<XmlElement>().Select(x=>x.GetAttribute("name")).ToArray();
                    Check(names.Contains("Example.Other.Assembly")&&!names.Contains("BF2OE.CPython27")&&
                        xml.InnerXml.Contains("keep-comment")&&xml.InnerXml.Contains("Third-party settings"),
                        "mixed-sidecar-removes-only-BF2OE-dependency");
                }else if(kind=="unrelated-sidecar")Check(File.ReadAllBytes(sidecarPath).SequenceEqual(originalManifest),"unrelated-sidecar-byte-preserved");
                else Check(!File.Exists(sidecarPath),kind+"-leaves-no-application-sidecar");
                byte[] sidecarAfter=File.Exists(sidecarPath)?File.ReadAllBytes(sidecarPath):null;
                var preview=engine.InspectFile(exe);
                engine.ChangeFileSettings(exe,preview.Config.Clone(),preview.SHA256);
                Check(IsOriginalPythonRoute(exe)&&SameCache(binding,cache)&&
                    (sidecarAfter==null?!File.Exists(sidecarPath):File.ReadAllBytes(sidecarPath).SequenceEqual(sidecarAfter)),
                    kind+"-later-ordinary-Apply-keeps-native-route-and-sidecar");
                RootDlls(root,kind,runtime);
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestUnownedRuntimeFiles(string basePath,byte[] stock,byte[] library){
            string root=Seed(basePath,"first-refuse",stock,library),exe=Path.Combine(root,"BF2.exe");var binding=InstallationBinding.Read(exe);var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                string foreignPath=Path.Combine(root,PythonRuntimeContract.DiceFile);Directory.CreateDirectory(Path.GetDirectoryName(foreignPath));byte[] foreign=Encoding.ASCII.GetBytes("unowned private file");File.WriteAllBytes(foreignPath,foreign);
                string manifestPath=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
                byte[] thirdPartyManifest=Encoding.ASCII.GetBytes("<assembly><!-- third-party application manifest --></assembly>");
                File.WriteAllBytes(manifestPath,thirdPartyManifest);
                var read=engine.InspectFile(exe);
                engine.ChangeFileSettings(exe,read.Config.Clone(),read.SHA256);
                Check(IsOriginalPythonRoute(exe)&&File.ReadAllBytes(foreignPath).SequenceEqual(foreign)&&File.ReadAllBytes(manifestPath).SequenceEqual(thirdPartyManifest),"ordinary-Apply-keeps-unowned-cache-and-third-party-manifest-unchanged");
                var current=File.ReadAllBytes(exe);var journals=Journals(binding);
                Func<byte[],byte[]> canonical=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                Exception failure=null;try{PythonRuntimeUpgradeService.Install(exe,true,PatchEngine.Hash(current),canonical);}catch(IOException error){failure=error;}
                Check(failure!=null&&failure.Message.Contains("pre-existing private-runtime target"),"manual-Install-refuses-to-adopt-unowned-files");
                Check(journals.Length==1&&!HasRuntimeTransaction(journals)&&Journals(binding).Length==journals.Length&&
                    File.ReadAllBytes(exe).SequenceEqual(current)&&File.ReadAllBytes(foreignPath).SequenceEqual(foreign)&&
                    File.ReadAllBytes(manifestPath).SequenceEqual(thirdPartyManifest),"manual-install-refusal-leaves-settings-runtime-files-and-history-unchanged");
                RootDlls(root,"unowned-cache-and-third-party-manifest");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestFirstSettingsFailure(string basePath,byte[] stock,byte[] library,bool afterReplace){
            string label=afterReplace?"first-rollback":"first-precommit",root=Seed(basePath,label,stock,library),exe=Path.Combine(root,"BF2.exe"),marker="injected-settings-failure";
            bool armed=false,injected=false;var binding=InstallationBinding.Read(exe);var source=FeatureEngine.Embedded();
            var engine=new FeatureEngine(source.Catalog,path=>{if(!armed||injected)return;if(!afterReplace||!File.ReadAllBytes(exe).SequenceEqual(stock)){injected=true;throw new IOException(marker);}});
            try{
                var read=engine.InspectFile(exe);var desired=read.Config.Clone();desired.CustomKitBackgroundOpacity=53;
                armed=true;Exception failure=null;try{engine.ChangeFileSettings(exe,desired,read.SHA256);}catch(Exception error){failure=error;}
                Check(injected&&failure is IOException&&failure.Message.Contains(marker),label+"-preserves-the-original-settings-failure");
                Check(File.ReadAllBytes(exe).SequenceEqual(stock)&&IsOriginalPythonRoute(exe)&&NoPrivateRuntime(root),label+"-leaves-the-original-EXE-using-native-Python");
                var journals=Journals(binding);
                Check(!HasRuntimeTransaction(journals)&&!failure.Message.Contains("Python 2.7 运行时维护已通过独立事务提交"),label+"-leaves-no-runtime-transaction-or-success-marker");
                Check(afterReplace?journals.Length==1&&journals[0].Descriptor.OutputKind=="current"&&journals[0].Terminal=="ROLLED_BACK":journals.Length==0,label+"-reports-the-actual-settings-transaction-state");
                RootDlls(root,label);
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestIncompleteExistingRoute(string basePath,byte[] stock){
            string root=Seed(basePath,"conflict",stock,null),exe=Path.Combine(root,"BF2.exe");
            var binding=InstallationBinding.Read(exe);var source=FeatureEngine.Embedded();
            try{
                var engine=new FeatureEngine(source.Catalog,p=>{});
                var routed=engine.RebuildForPythonRoute(stock,null,PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                File.WriteAllBytes(exe,routed);
                Exception failure=null;try{
                    var preview=engine.InspectFile(exe);
                    engine.ChangeFileSettings(exe,preview.Config.Clone(),preview.SHA256);
                }catch(IOException error){failure=error;}
                Check(failure!=null&&failure.Message.Contains("unrecognized route")&&File.ReadAllBytes(exe).SequenceEqual(routed)&&
                    NoPrivateRuntime(root)&&Journals(binding).Length==0,"incomplete-existing-private-EXE-route-is-rejected-without-a-write-or-downgrade");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestOtherExecutableScope(string basePath,byte[] stock,byte[] library){
            string root=Seed(basePath,"other-exe",stock,library),other=Path.Combine(root,"BF2_copy.exe");File.WriteAllBytes(other,stock);
            Exception rejected=null;try{InstallationBinding.Read(other);}catch(InvalidDataException error){rejected=error;}
            Check(rejected!=null&&rejected.Message.Contains("BF2.exe"),"existing-authoritative-binding-rejects-other-EXE-names-before-Python-preparation");
            var binding=InstallationBinding.Read(Path.Combine(root,"BF2.exe"));
            Check(Journals(binding).Length==0&&!Directory.Exists(Path.Combine(root,PythonRuntimeRouting.PrivateDirectory))&&File.ReadAllBytes(other).SequenceEqual(stock)&&File.ReadAllBytes(binding.Target).SequenceEqual(stock),"rejected-other-EXE-name-creates-no-Python-state-or-neighboring-BF2-write");
        }
        [STAThread]static int Main(string[] args){try{
            Console.OutputEncoding=new UTF8Encoding(false);
            if(args==null||args.Length<4||args.Length>5)throw new ArgumentException("PythonFirstApplyTests case-root library-zip stock-gzip stock-runtime-dir [scope|legacy]");
            Directory.CreateDirectory(args[0]);byte[] stock=Stock(args[2]),library=File.ReadAllBytes(args[1]);var bundle=Bundle();
            if(args.Length==5&&args[4]=="scope"){TestOtherExecutableScope(args[0],stock,library);Console.WriteLine("RESULT_FIRST_APPLY_SCOPE=PASS assertions="+passed);return 0;}
            var runtime=new StockRuntimeFiles(args[3]);
            if(args.Length<5)TestExplicitInstallReuseDisableRepair(args[0],stock,bundle,runtime);
            TestEarlierEnabledWithoutJournal(args[0],stock,library,bundle,runtime);
            foreach(string kind in new[]{"pure-sidecar","mixed-sidecar","unrelated-sidecar","missing-sidecar"})
                TestEarlierRouteWithBrokenCache(args[0],stock,bundle,runtime,kind);
            if(args.Length==5&&args[4]=="legacy"){Console.WriteLine("RESULT_FIRST_APPLY_LEGACY=PASS assertions="+passed);return 0;}
            TestUnownedRuntimeFiles(args[0],stock,library);TestIncompleteExistingRoute(args[0],stock);
            TestFirstSettingsFailure(args[0],stock,library,false);TestFirstSettingsFailure(args[0],stock,library,true);
            TestOtherExecutableScope(args[0],stock,library);
            Console.WriteLine("RESULT_FIRST_APPLY=PASS assertions="+passed+"; isolated synthetic installations, no game or DLL execution");return 0;
        }catch(Exception error){Console.Error.WriteLine(error);return 1;}}
    }
}
