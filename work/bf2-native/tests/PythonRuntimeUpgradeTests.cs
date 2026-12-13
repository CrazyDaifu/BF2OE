using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
namespace BF2Patcher {
    internal static class PythonRuntimeUpgradeTests {
        static int passed;
        static byte[] stockDice,stockLibrary;
        static void Check(bool condition,string name){if(!condition)throw new Exception("FAIL "+name);passed++;Console.WriteLine("PASS "+name);}
        static Exception Throws(Action action,string name){try{action();}catch(Exception error){passed++;Console.WriteLine("PASS "+name);return error;}throw new Exception("FAIL "+name+" (did not throw)");}
        // These cases use a route-free stock PE fixture. Production supplies
        // CurrentPeBuilder so the route precedes final identity/settings stamping.
        static PythonRuntimeStatus InspectWithRoute(string executable){
            var bundle=RuntimeBundle();
            return PythonRuntimeUpgradeService.Inspect(executable,new PythonRuntimeInspectionContext(null,null),
                image=>PythonRuntimeRouting.ComposeForBuild(image,true,bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]).Executable);
        }
        static byte[] ReadEntry(ZipArchive archive,string name){using(var input=archive.GetEntry(name).Open())using(var output=new MemoryStream()){input.CopyTo(output);return output.ToArray();}}
        static Dictionary<string,byte[]> RuntimeBundle(){using(var input=Assembly.GetExecutingAssembly().GetManifestResourceStream(PythonRuntimeContract.BundleResource))using(var archive=new ZipArchive(input,ZipArchiveMode.Read,false))return archive.Entries.ToDictionary(e=>e.FullName,e=>ReadEntry(archive,e.FullName),StringComparer.Ordinal);}
        static byte[] ReadZipEntry(string path,string name){using(var stream=File.OpenRead(path))using(var archive=new ZipArchive(stream,ZipArchiveMode.Read,false))return ReadEntry(archive,name);}
        static byte[] ReadStockExe(string gzipPath){using(var input=File.OpenRead(gzipPath))using(var gzip=new GZipStream(input,CompressionMode.Decompress))using(var output=new MemoryStream()){gzip.CopyTo(output);return output.ToArray();}}
        static string NewRoot(string basePath,string name){string root=Path.Combine(basePath,name.Substring(0,Math.Min(12,name.Length))+"-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(root);return root;}
        static string[] JournalDirectories(InstallationBinding binding){return TransactionCoordinator.JournalDirectories(binding).ToArray();}
        static bool HasZipEntry(string path,string name){using(var stream=File.OpenRead(path))using(var archive=new ZipArchive(stream,ZipArchiveMode.Read,false))return archive.GetEntry(name)!=null;}
        static void SeedGame(string root,byte[] exe,byte[] dice,byte[] sqlite,string libraryPath){
            File.WriteAllBytes(Path.Combine(root,"BF2.exe"),exe);File.WriteAllBytes(Path.Combine(root,"dice_py.dll"),dice);File.WriteAllBytes(Path.Combine(root,"sqlite3.dll"),sqlite);File.Copy(libraryPath,Path.Combine(root,"pylib2.7.12.zip"));
        }
        static void SeedStockPython(string root){
            File.WriteAllBytes(Path.Combine(root,"dice_py.dll"),stockDice);
            File.WriteAllBytes(Path.Combine(root,"pylib-2.3.4.zip"),stockLibrary);
        }
        static void TestPrivateRouting(byte[] stockExe,Dictionary<string,byte[]> bundle){
            var route=PythonRuntimeRouting.Prepare(stockExe,bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
            Check(!route.Executable.SequenceEqual(stockExe),"private route patches only the verified host image and appends a read-only section");
            string routed=PythonRuntimeRouting.RoutedPythonSource(route.Executable);
            Check(PythonRuntimeRouting.PatchedImageHasStaticRoute(route.Executable),"patched BF2.exe retains the 47 host imports and points at the cwd-independent route source");
            Check(routed.Contains("GetModuleFileNameW")&&routed.Contains("BF2OE.CPython27.Lib.zip"),"stdlib path is derived from the loaded private dice_py.dll location, independent of process working directory");
            Check(routed.TrimEnd('\0').EndsWith("BF2OE.CPython27.Lib.zip'), '",StringComparison.Ordinal),"the redirected first C-string ends at the reviewed native path-concatenation boundary");
            string hostStrings=Encoding.ASCII.GetString(route.Executable);
            Check(hostStrings.Contains("'pylib-2.3.4.zip', '")&&hostStrings.Contains("/python' , ")&&hostStrings.Contains("2/python' , 'admin' ]")&&hostStrings.Contains("mods/bf2/python"),"the native host's separate stdlib, game, admin, and mod path fragments remain present after pointer redirection");
            Check(route.DiceZip.SequenceEqual(bundle[PythonRuntimeContract.LibraryFile]),"private dice_py.zip matches the pinned stdlib for CPython initialization");
            PythonRuntimeRouting.ValidateGeneratedManifests(route.ApplicationManifest,route.PrivateAssemblyManifest);
            string app=Encoding.UTF8.GetString(route.ApplicationManifest),assembly=Encoding.UTF8.GetString(route.PrivateAssemblyManifest);
            Check(app.Contains("BF2OE.CPython27")&&assembly.Contains("file name=\"dice_py.dll\"")&&assembly.Contains("file name=\"sqlite3.dll\""),"per-app SxS manifests redirect dice_py and its sqlite3 dependency into the private assembly");
            Check(assembly.Contains("Microsoft.VC90.CRT")&&assembly.Contains("9.0.21022.8"),"private assembly requests the reviewed VC90 CRT identity without shipping CRT DLLs");
            var artifacts=PythonRuntimeRouting.CreateArtifacts(bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
            Check(artifacts.ApplicationManifest.SequenceEqual(route.ApplicationManifest)&&artifacts.PrivateAssemblyManifest.SequenceEqual(route.PrivateAssemblyManifest)&&artifacts.DiceZip.SequenceEqual(route.DiceZip),"deployment artifacts can be prepared without patching an already-finalized EXE");
            Check(PythonRuntimeRouting.Recognize(stockExe,null,null)==PythonRuntimeRouteState.Disabled,"canonical image without an application sidecar is the disabled route state");
            Check(PythonRuntimeRouting.Recognize(stockExe,Encoding.UTF8.GetBytes("unknown manifest"),null)==PythonRuntimeRouteState.Disabled,"unknown sidecar on a route-free image remains unowned and does not block inspection");
            Check(PythonRuntimeRouting.Recognize(route.Executable,route.ApplicationManifest,route.PrivateAssemblyManifest)==PythonRuntimeRouteState.Enabled,"route recognition requires the patched image and exact owned manifests");
            Check(PythonRuntimeRouting.Recognize(route.Executable,Encoding.UTF8.GetBytes("unknown manifest"),route.PrivateAssemblyManifest)==PythonRuntimeRouteState.Conflict,"unknown app manifest is a route conflict, never silently adopted");
            byte[] otherSetting=(byte[])stockExe.Clone();otherSetting[0x40]^=0x01;
            var nextApply=PythonRuntimeRouting.ComposeForBuild(otherSetting,true,bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
            Check(PythonRuntimeRouting.Recognize(nextApply.Executable,nextApply.ApplicationManifest,nextApply.PrivateAssemblyManifest)==PythonRuntimeRouteState.Enabled&&nextApply.Executable[0x40]==otherSetting[0x40],"a later canonical Apply rebuild can recompose the enabled route while preserving other host changes");
            var disabledBuild=PythonRuntimeRouting.ComposeForBuild(otherSetting,false,bundle["dice_py.dll"],bundle["sqlite3.dll"],bundle[PythonRuntimeContract.LibraryFile]);
            Check(disabledBuild.Executable.SequenceEqual(otherSetting)&&disabledBuild.ApplicationManifest==null,"a disabled rebuild removes the Python route before final PE identity while retaining other settings");
        }
        static byte[] BuildRoute(byte[] stock,Dictionary<string,byte[]> bundle,bool enabled){
            return PythonRuntimeRouting.ComposeForBuild(stock,enabled,enabled?bundle["dice_py.dll"]:null,enabled?bundle["sqlite3.dll"]:null,enabled?bundle[PythonRuntimeContract.LibraryFile]:null).Executable;
        }
        static void TestApplyMaintainsEnabledRoute(string basePath,string libraryPath,byte[] stockExe,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"apply-refresh-enabled-python"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stockExe,Encoding.ASCII.GetBytes("root dice stays untouched"),Encoding.ASCII.GetBytes("root sqlite stays untouched"),libraryPath);
            SeedStockPython(root);
            var binding=InstallationBinding.Read(exe);string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);
            var source=FeatureEngine.Embedded();var engine=new FeatureEngine(source.Catalog,p=>{});
            try{
                // Ordinary Apply starts from a canonical output with its current
                // SettingsRecord, as production Install does, not a raw PE route.
                PythonRuntimeUpgradeService.InstallForTests(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding)));
                File.Delete(privateDice);int journalsBefore=JournalDirectories(binding).Length;
                var inspection=engine.InspectFile(exe);Check(inspection.Supported,"enabled-route-with-missing-owned-cache-remains-inspectable");
                var desired=inspection.Config.Clone();
                engine.ChangeFileSettings(exe,desired,inspection.SHA256);
                Check(File.ReadAllBytes(privateDice).SequenceEqual(bundle["dice_py.dll"]),"Apply-recreates-only-the-missing-owned-private-runtime-file");
                Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"Apply-keeps-the-explicitly-enabled-Python-route");
                Check(SettingsRegistry.Equal(desired,SettingsRecord.Read(File.ReadAllBytes(exe)).Copy()),"cache-maintenance-preserves-current-settings-before-applying-requested-settings");
                Check(JournalDirectories(binding).Length==journalsBefore+2,"Apply-uses-one-cache-refresh-transaction-before-its-normal-settings-transaction");
                var caches=PythonRuntimeContract.TargetPaths.Where(x=>x!="BF2.exe"&&x!=PythonRuntimeContract.ApplicationManifestFile).ToDictionary(x=>x,x=>File.ReadAllBytes(Path.Combine(root,x)),StringComparer.OrdinalIgnoreCase);
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>engine.RebuildForPythonRoute(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current),null));
                Check(!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),"restore-removes-sidecar-from-the-first-enable-baseline-after-cache-refresh");
                Check(caches.All(x=>File.Exists(Path.Combine(root,x.Key))&&File.ReadAllBytes(Path.Combine(root,x.Key)).SequenceEqual(x.Value)),"route-disable-keeps-the-refreshed-private-cache-inactive");
                byte[] disabled=File.ReadAllBytes(exe);int afterRestore=JournalDirectories(binding).Length;
                using(var locked=new InstallationLock(binding)){
                    bool ran=PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,current=>{throw new Exception("disabled intent unexpectedly invoked route repair");});
                    Check(!ran,"Apply-maintenance-does-not-reenable-an-explicitly-disabled-route");
                }
                Check(File.ReadAllBytes(exe).SequenceEqual(disabled)&&JournalDirectories(binding).Length==afterRestore,"disabled-route-maintenance-is-a-no-op");
            }finally{if(source.Store!=null)source.Store.Dispose();}
        }
        static void TestApplyMaintenanceRejectsUnknownCache(string basePath,string libraryPath,byte[] stockExe,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"apply-refuses-unowned-python-cache"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stockExe,Encoding.ASCII.GetBytes("root dice stays untouched"),Encoding.ASCII.GetBytes("root sqlite stays untouched"),libraryPath);
            PythonRuntimeUpgradeService.InstallForTests(exe);var binding=InstallationBinding.Read(exe);
            string privateDice=Path.Combine(root,PythonRuntimeContract.DiceFile);byte[] foreign=Encoding.ASCII.GetBytes("external cache change");File.WriteAllBytes(privateDice,foreign);
            byte[] executable=File.ReadAllBytes(exe);int journals=JournalDirectories(binding).Length;
            using(var locked=new InstallationLock(binding)){
                Throws(()=>PythonRuntimeUpgradeService.MaintainEnabledRouteForApplyForTests(binding,current=>BuildRoute(stockExe,bundle,true)),"Apply-maintenance-refuses-a-cache-file-that-no-committed-route-transaction-owns");
            }
            Check(File.ReadAllBytes(privateDice).SequenceEqual(foreign)&&File.ReadAllBytes(exe).SequenceEqual(executable),"unowned-cache-refusal-leaves-runtime-and-EXE-unchanged");
            Check(JournalDirectories(binding).Length==journals,"unowned-cache-refusal-creates-no-refresh-transaction");
        }
        static void TestPrivateAssemblyOSGate(){
            Check(!PythonRuntimeUpgradeService.SupportsPrivateAssemblySubdirectory(new Version(6,0)),"native private SxS subdirectory is rejected on pre-Windows-7 systems");
            Check(PythonRuntimeUpgradeService.SupportsPrivateAssemblySubdirectory(new Version(6,1))&&PythonRuntimeUpgradeService.SupportsPrivateAssemblySubdirectory(new Version(10,0)),"assembly-named private SxS folder is allowed on Windows 7 and later");
        }
        static void TestPrivateInstallRestore(string basePath,string libraryPath,byte[] stockExe,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"private-sxs-install"),exe=Path.Combine(root,"BF2.exe");byte[] oldDice=stockDice,oldSqlite=Encoding.ASCII.GetBytes("legacy game-root sqlite3.dll fixture");SeedGame(root,stockExe,oldDice,oldSqlite,libraryPath);SeedStockPython(root);byte[] oldLibrary=File.ReadAllBytes(Path.Combine(root,"pylib2.7.12.zip"));
            var initial=InspectWithRoute(exe);Check(initial.RoutingReady&&initial.CanInstall&&!initial.RoutingTestRequired,"validated-private-loader-and-canonical-route-callback-enable-install-preflight");
            var withoutCallback=PythonRuntimeUpgradeService.Inspect(exe);Check(!withoutCallback.CanInstall&&!withoutCallback.RoutingReady&&withoutCallback.Details.Contains("canonical CurrentPeBuilder callback"),"missing-canonical-route-callback-still-blocks-install-preflight");
            Check(File.ReadAllBytes(Path.Combine(root,"BF2.exe")).SequenceEqual(stockExe)&&File.ReadAllBytes(Path.Combine(root,"dice_py.dll")).SequenceEqual(oldDice)&&File.ReadAllBytes(Path.Combine(root,"sqlite3.dll")).SequenceEqual(oldSqlite),"static inspection changes neither BF2.exe nor game-root runtime DLLs");
            var blocked=Throws(()=>PythonRuntimeUpgradeService.Install(exe,true,initial.ExecutableSha256),"production-install-requires-canonical-build-callback");
            Check(blocked.Message.Contains("canonical CurrentPeBuilder callback"),"no-callback-install-rejection-identifies-the-current-contract");
            Check(!Directory.Exists(Path.Combine(root,PythonRuntimeRouting.PrivateDirectory))&&!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),"blocked install creates no private deployment files");
            PythonRuntimeUpgradeService.InstallForTests(exe);
            var binding=InstallationBinding.Read(exe);Check(JournalDirectories(binding).Length==1,"private runtime deployment is one complete recoverable transaction");
            Check(File.ReadAllBytes(Path.Combine(root,"dice_py.dll")).SequenceEqual(oldDice)&&File.ReadAllBytes(Path.Combine(root,"sqlite3.dll")).SequenceEqual(oldSqlite),"private install preserves both game-root DLLs byte-for-byte");
            Check(File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.DiceFile)).SequenceEqual(bundle["dice_py.dll"])&&File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.SqliteFile)).SequenceEqual(bundle["sqlite3.dll"]),"both new DLLs are confined to the assembly-named BF2OE.CPython27 private folder");
            Check(File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.DiceZipFile)).SequenceEqual(bundle[PythonRuntimeContract.LibraryFile])&&File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateLibraryFile)).SequenceEqual(bundle[PythonRuntimeContract.LibraryFile]),"DLL-adjacent and host sys.path stdlib archives are both deployed privately");
            Check(File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile))&&File.Exists(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)),"SxS application and private assembly manifests are deployed");
            Check(File.ReadAllBytes(Path.Combine(root,"pylib2.7.12.zip")).SequenceEqual(oldLibrary)&&HasZipEntry(Path.Combine(root,"pylib2.7.12.zip"),"os.py"),"existing game stdlib ZIP stays untouched");
            var installed=InspectWithRoute(exe);Check(installed.IsInstalled&&installed.CanRestore,"installed route is recognized from its route signature, owned sidecar, and private cache");
            var enabledTransform=PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,File.ReadAllBytes(exe));var rebuiltWithRoute=enabledTransform(stockExe);
            Check(PythonRuntimeRouting.Recognize(rebuiltWithRoute,File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"observed Python route carries the active route into a fresh canonical build image");
            int count=JournalDirectories(binding).Length;PythonRuntimeUpgradeService.InstallForTests(exe);Check(JournalDirectories(binding).Length==count,"repeated enable is idempotent");
            string[] cachePaths=PythonRuntimeContract.TargetPaths.Where(p=>p!="BF2.exe"&&p!=PythonRuntimeContract.ApplicationManifestFile).ToArray();
            var cached=cachePaths.ToDictionary(p=>p,p=>File.ReadAllBytes(Path.Combine(root,p)),StringComparer.OrdinalIgnoreCase);
            byte[] otherExeManifest=Encoding.UTF8.GetBytes("<assembly><!-- another EXE still uses BF2OE.CPython27 --></assembly>");
            File.WriteAllBytes(Path.Combine(root,"BF2Admin.exe"),Encoding.ASCII.GetBytes("unrelated EXE fixture"));File.WriteAllBytes(Path.Combine(root,"BF2Admin.exe.manifest"),otherExeManifest);
            Throws(()=>PythonRuntimeUpgradeService.DisablePrivateRoute(exe,null),"disable never falls back to restoring the whole original EXE");
            Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"refused whole-file rollback leaves the enabled route intact");
            PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>PythonRuntimeRouting.ComposeForBuild(stockExe,false,null,null,null).Executable);
            Check(File.ReadAllBytes(exe).SequenceEqual(stockExe),"route disable uses the current builder's route-free image");
            Check(File.ReadAllBytes(Path.Combine(root,"dice_py.dll")).SequenceEqual(oldDice)&&File.ReadAllBytes(Path.Combine(root,"sqlite3.dll")).SequenceEqual(oldSqlite),"restore leaves original game-root DLLs unchanged");
            Check(!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),"restore removes the BF2.exe sidecar created by this feature");
            Check(cachePaths.All(p=>File.Exists(Path.Combine(root,p))&&File.ReadAllBytes(Path.Combine(root,p)).SequenceEqual(cached[p])),"disable leaves every private DLL, assembly manifest, archive, and license byte-for-byte as an inactive cache");
            Check(File.ReadAllBytes(Path.Combine(root,"BF2Admin.exe.manifest")).SequenceEqual(otherExeManifest),"disable leaves another executable's sidecar untouched when it may share the private assembly");
            Check(File.ReadAllBytes(Path.Combine(root,"pylib2.7.12.zip")).SequenceEqual(oldLibrary),"restore preserves the existing 2.7 library archive");
            var disabled=InspectWithRoute(exe);Check(!disabled.IsInstalled&&!disabled.UnmanagedRuntimeAssets,"disabled route is recognized while its retained cache remains owned and reusable");
            Check(PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,File.ReadAllBytes(exe))(stockExe).SequenceEqual(stockExe),"observed Python route leaves a fresh canonical build image route-free while disabled");
            Throws(()=>PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>stockExe),"second disable is refused after the route is disabled");
            count=JournalDirectories(binding).Length;PythonRuntimeUpgradeService.InstallForTests(exe);Check(InspectWithRoute(exe).IsInstalled&&JournalDirectories(binding).Length==count+1,"runtime can be re-enabled by reusing its verified retained cache");
            Check(cachePaths.All(p=>File.ReadAllBytes(Path.Combine(root,p)).SequenceEqual(cached[p])),"re-enable does not rewrite private DLLs or caches that another executable may be using");PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>PythonRuntimeRouting.ComposeForBuild(stockExe,false,null,null,null).Executable);
            Check(cachePaths.All(p=>File.Exists(Path.Combine(root,p))&&File.ReadAllBytes(Path.Combine(root,p)).SequenceEqual(cached[p])),"a second disable also keeps shared private cache files intact");
        }
        static void TestChangedSidecarWithNoPrivateDependency(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"changed-app-manifest"),exe=Path.Combine(root,"BF2.exe");
            SeedGame(root,stockExe,stockDice,Encoding.ASCII.GetBytes("old sqlite"),libraryPath);
            SeedStockPython(root);
            PythonRuntimeUpgradeService.InstallForTests(exe);
            byte[] changed=Encoding.UTF8.GetBytes("<assembly><!-- edited after install --></assembly>");
            string manifest=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);
            File.WriteAllBytes(manifest,changed);
            Check(PythonRuntimeUpgradeService.Inspect(exe).CanRestore,"unrelated-edited-sidecar-does-not-block-return");
            PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>stockExe);
            Check(File.ReadAllBytes(exe).SequenceEqual(stockExe)&&File.ReadAllBytes(manifest).SequenceEqual(changed),
                "managed-return-leaves-unrelated-edited-sidecar-byte-for-byte");
        }
        static void TestRestorePreservesLaterBuild(string basePath,string libraryPath,byte[] stockExe,Dictionary<string,byte[]> bundle){
            string root=NewRoot(basePath,"restore-later-build"),exe=Path.Combine(root,"BF2.exe");SeedGame(root,stockExe,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);SeedStockPython(root);
            PythonRuntimeUpgradeService.InstallForTests(exe);byte[] later=File.ReadAllBytes(exe);later[0x40]^=0x01;File.WriteAllBytes(exe,later);
            var binding=InstallationBinding.Read(exe);var carry=PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,later);byte[] nextBase=(byte[])stockExe.Clone();nextBase[0x40]=later[0x40];
            Check(PythonRuntimeRouting.Recognize(carry(nextBase),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"resolver recognizes a rebuilt enabled EXE by route contract instead of stale full-image hash");
            Throws(()=>PythonRuntimeUpgradeService.DisablePrivateRoute(exe,null),"changed routed EXE requires the canonical disable-build callback instead of whole-file rollback");
            Check(File.ReadAllBytes(exe).SequenceEqual(later),"refused no-callback restore leaves later build bytes unchanged");
            PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>{var currentSettingsBase=(byte[])stockExe.Clone();currentSettingsBase[0x40]=current[0x40];return PythonRuntimeRouting.ComposeForBuild(currentSettingsBase,false,null,null,null).Executable;});
            byte[] restored=File.ReadAllBytes(exe);
            Check(restored[0x40]==later[0x40]&&PythonRuntimeRouting.Recognize(restored,null,File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Disabled,"route disable rebuild preserves a later feature byte while removing only Python routing");
            Check(!File.Exists(Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile)),"route-aware disable removes the unchanged BF2.exe sidecar");
        }
        static void TestChangedRetainedCacheBlocked(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"changed-retained-cache"),exe=Path.Combine(root,"BF2.exe");SeedGame(root,stockExe,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);SeedStockPython(root);
            PythonRuntimeUpgradeService.InstallForTests(exe);PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>PythonRuntimeRouting.ComposeForBuild(stockExe,false,null,null,null).Executable);
            string path=Path.Combine(root,PythonRuntimeContract.DiceFile);byte[] changed=Encoding.ASCII.GetBytes("changed private cache");File.WriteAllBytes(path,changed);
            var status=InspectWithRoute(exe);Check(!status.CanInstall&&status.UnmanagedRuntimeAssets,"changed retained cache blocks re-enable after disable");
            Throws(()=>PythonRuntimeUpgradeService.InstallForTests(exe),"re-enable never overwrites a changed private cache");
            Check(File.ReadAllBytes(path).SequenceEqual(changed),"unknown retained DLL bytes remain untouched after re-enable refusal");
        }
        static void TestUnknownSidecarRestored(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"unknown-app-manifest"),exe=Path.Combine(root,"BF2.exe");SeedGame(root,stockExe,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);SeedStockPython(root);byte[] unknown=Encoding.UTF8.GetBytes("<assembly><!-- third-party manifest --></assembly>");string manifest=Path.Combine(root,PythonRuntimeContract.ApplicationManifestFile);File.WriteAllBytes(manifest,unknown);
            var status=InspectWithRoute(exe);Check(status.CanInstall&&!status.UnmanagedRuntimeAssets,"first install accepts the selected BF2.exe.manifest as a recoverable target");
            PythonRuntimeUpgradeService.InstallForTests(exe);var binding=InstallationBinding.Read(exe);string[] journals=JournalDirectories(binding).ToArray();
            Check(journals.Length==1&&Directory.GetFiles(journals[0],"before-*.bin").Any(path=>File.ReadAllBytes(path).SequenceEqual(unknown)),"first install stores the original BF2.exe.manifest bytes in the transaction BEFORE backup");
            Check(PythonRuntimeRouting.Recognize(File.ReadAllBytes(exe),File.ReadAllBytes(manifest),File.ReadAllBytes(Path.Combine(root,PythonRuntimeContract.PrivateAssemblyManifestFile)))==PythonRuntimeRouteState.Enabled,"install replaces the original manifest with the owned private-runtime route");
            PythonRuntimeUpgradeService.DisablePrivateRoute(exe,current=>PythonRuntimeRouting.ComposeForBuild(stockExe,false,null,null,null).Executable);
            Check(File.Exists(manifest)&&File.ReadAllBytes(manifest).SequenceEqual(unknown),"restore recovers the original BF2.exe.manifest bytes from BEFORE");
            var engine=FeatureEngine.Embedded();
            using(engine.Store){
                var read=engine.InspectFile(exe);
                var draft=read.Config.Clone();draft.CustomKitBackgroundOpacity=49;
                engine.ChangeFileSettings(exe,draft,read.SHA256);
                Check(PythonRuntimeUpgradeService.ReadInstalledRoute(exe)==PythonRuntimeRouteState.Disabled&&
                    File.ReadAllBytes(manifest).SequenceEqual(unknown),"ordinary Apply leaves the restored third-party manifest and stock Python in place");
                Func<byte[],byte[]> enable=input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),PythonRuntimeUpgradeService.CreateEnableRouteTransform(binding));
                status=PythonRuntimeUpgradeService.Inspect(exe,null,enable);
                Check(status.CanInstall,"the restored third-party manifest is eligible for a new enable transaction");
                PythonRuntimeUpgradeService.Install(exe,true,status.ExecutableSha256,enable);
                Check(PythonRuntimeUpgradeService.ReadInstalledRoute(exe)==PythonRuntimeRouteState.Enabled&&
                    SettingsRecord.Read(File.ReadAllBytes(exe)).Copy().CustomKitBackgroundOpacity==49,
                    "re-enable accepts the restored manifest and preserves the ordinary setting");
                PythonRuntimeUpgradeService.DisablePrivateRoute(exe,input=>engine.RebuildForPythonRoute(input,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,input),null));
                Check(PythonRuntimeUpgradeService.ReadInstalledRoute(exe)==PythonRuntimeRouteState.Disabled&&
                    File.ReadAllBytes(manifest).SequenceEqual(unknown),"the next return restores the third-party manifest again");
            }
        }
        static void TestUnknownHostImageBlocked(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"unknown-host-image");byte[] image=new byte[stockExe.Length+PythonRuntimeRouting.OriginalSysPathPrefix.Length];Buffer.BlockCopy(stockExe,0,image,0,stockExe.Length);Buffer.BlockCopy(Encoding.ASCII.GetBytes(PythonRuntimeRouting.OriginalSysPathPrefix),0,image,stockExe.Length,PythonRuntimeRouting.OriginalSysPathPrefix.Length);SeedGame(root,image,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);
            var status=InspectWithRoute(Path.Combine(root,"BF2.exe"));Check(!status.RoutingReady&&!status.CanInstall,"duplicated sys.path source anchor is rejected before deployment");
            Check(File.ReadAllBytes(Path.Combine(root,"BF2.exe")).SequenceEqual(image),"unknown BF2 host image remains unchanged after preflight refusal");
        }
        static void TestHistoryCacheInvalidation(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"history-cache");SeedGame(root,stockExe,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);string exe=Path.Combine(root,"BF2.exe");
            InspectWithRoute(exe);int scans=PythonRuntimeUpgradeService.HistoryJournalScanCount;InspectWithRoute(exe);Check(PythonRuntimeUpgradeService.HistoryJournalScanCount==scans,"unchanged transaction metadata reuses parsed Python history without rehashing event chains");
            string transaction=Path.Combine(root,"BF2-Patcher-Backups","transactions");Directory.CreateDirectory(transaction);string id=Guid.NewGuid().ToString("N"),folder=Path.Combine(transaction,id);Directory.CreateDirectory(folder);File.WriteAllText(Path.Combine(folder,"descriptor.json"),"invalid fixture");
            InspectWithRoute(exe);Check(PythonRuntimeUpgradeService.HistoryJournalScanCount==scans+1,"a new transaction descriptor invalidates the inspection cache");
        }
        static void TestInspectionCancellationAndTimeout(){
            string changed=null;var context=new PythonRuntimeInspectionContext(()=>false,stage=>changed=stage,5000);context.Check("enumerating journals");Check(changed=="enumerating journals","status inspection publishes its current phase");
            var cancelled=new PythonRuntimeInspectionContext(()=>true,null,5000);Throws(()=>cancelled.Check("cancel checkpoint"),"status inspection supports cooperative cancellation");
            var timeout=new PythonRuntimeInspectionContext(()=>false,null,1000);Thread.Sleep(1050);Throws(()=>timeout.Check("slow metadata phase"),"status inspection fails with a phase-specific timeout");
        }
        static void TestLegacyZipPreflight(string basePath,string libraryPath,byte[] stockExe){
            string root=NewRoot(basePath,"duplicate-library-zip");SeedGame(root,stockExe,Encoding.ASCII.GetBytes("old dice"),Encoding.ASCII.GetBytes("old sqlite"),libraryPath);
            string old=Path.Combine(root,"pylib2.7.12.zip");File.Delete(old);using(var stream=File.Create(old))using(var archive=new ZipArchive(stream,ZipArchiveMode.Create,false)){for(int i=0;i<2;i++){var entry=archive.CreateEntry("A.py");using(var output=entry.Open())output.WriteByte((byte)i);}}
            var status=InspectWithRoute(Path.Combine(root,"BF2.exe"));Check(!status.CanInstall,"duplicate case-insensitive ZIP paths disable private route preflight");
            using(var archive=CreateDuplicateArchive())Throws(()=>PythonRuntimeUpgradeService.ValidateZipEntries(archive,"unit test",8),"ZIP validator rejects repeated Windows paths");
        }
        static ZipArchive CreateDuplicateArchive(){var stream=new MemoryStream();var archive=new ZipArchive(stream,ZipArchiveMode.Create,true);for(int i=0;i<2;i++){var entry=archive.CreateEntry("A.py");using(var output=entry.Open())output.WriteByte((byte)i);}archive.Dispose();stream.Position=0;return new ZipArchive(stream,ZipArchiveMode.Read,false);}
        [STAThread]static int Main(string[] args){try{
            if(args.Length!=4)throw new ArgumentException("Usage: PythonRuntimeUpgradeTests <case-root> <candidate-library-zip> <stock-bf2-exe-gzip> <stock-runtime-dir>");
            stockDice=File.ReadAllBytes(Path.Combine(args[3],"dice_py.dll"));
            stockLibrary=File.ReadAllBytes(Path.Combine(args[3],"pylib-2.3.4.zip"));
            string basePath=args[0];Directory.CreateDirectory(basePath);byte[] stockExe=ReadStockExe(args[2]);var bundle=RuntimeBundle();
            TestPrivateRouting(stockExe,bundle);
            TestPrivateAssemblyOSGate();
            TestPrivateInstallRestore(basePath,args[1],stockExe,bundle);
            TestApplyMaintainsEnabledRoute(basePath,args[1],stockExe,bundle);
            TestApplyMaintenanceRejectsUnknownCache(basePath,args[1],stockExe,bundle);
            TestChangedSidecarWithNoPrivateDependency(basePath,args[1],stockExe);
            TestRestorePreservesLaterBuild(basePath,args[1],stockExe,bundle);
            TestChangedRetainedCacheBlocked(basePath,args[1],stockExe);
            TestUnknownSidecarRestored(basePath,args[1],stockExe);
            TestUnknownHostImageBlocked(basePath,args[1],stockExe);
            TestHistoryCacheInvalidation(basePath,args[1],stockExe);
            TestInspectionCancellationAndTimeout();
            TestLegacyZipPreflight(basePath,args[1],stockExe);
            Console.WriteLine("RESULT PASS; assertions="+passed+"; scope=isolated temporary files and compressed stock PE parsing; third-party DLLs were read/hashed only, never loaded; BF2 was not launched");return 0;
        }catch(Exception error){Console.Error.WriteLine(error);return 1;}}
    }
}
