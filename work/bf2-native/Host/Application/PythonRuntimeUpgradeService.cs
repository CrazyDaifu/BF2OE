using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Xml;
namespace BF2Patcher {
    internal sealed class PythonRuntimeStatus {
        internal string Root,State,Details,CrtRedirect,ExecutableSha256,InspectionStage;
        internal bool IsInstalled,CanInstall,CanRestore,CrtReady,RoutingReady,RoutingTestRequired,UnmanagedRuntimeAssets,PrivateAssemblySubdirSupported;
    }
    internal static class PythonRuntimeUpgradeService {
        const int MaxRuntimeFileBytes=64*1024*1024;
        static readonly string[] BundleEntries={"dice_py.dll","sqlite3.dll",PythonRuntimeContract.LibraryFile,"bf2oe_cpython27_bootstrap.py","LICENSE","asset-manifest.json"};
        // Passed: isolated x86 CPython 2.7.12+ static-import SxS fixture loaded
        // private dice_py.dll and sqlite3.dll and imported sqlite3/json/zlib.
        // This does not certify BF2 process startup or gameplay.
        internal static readonly bool PrivateLoaderRuntimeValidated=true;
        // Passed: 13-case isolated production CurrentPeBuilder/ApplyService route test.
        internal static readonly bool BuildCurrentRouteIntegrationValidated=true;
        internal const string CompatibilityDetails="The private standard library is loaded from the interpreter directory; BF2 keeps its game, admin and mod paths. Old Python 2.3 .pyc-only modules need matching 2.7 bytecode or source. This bundle includes _socket, zlib, sqlite3 and threading, but lacks _multiprocessing, so multiprocessing is unavailable. Third-party .pyd files must match this BF2 fork's x86 ABI and dependencies; an upstream python27.dll dependency can load a second interpreter and is not supported by this route. Mod-specific native extensions and gameplay need separate testing.";
        static InstallationBinding Binding(string executable){
            var binding=InstallationBinding.Read(executable);
            if(!String.Equals(binding.SelectedName,"BF2.exe",StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("请选择 BF2.exe；运行时文件部署到它所在的游戏根目录。");
            return binding;
        }
        static string Absolute(InstallationBinding binding,string relative){return WindowsFileOps.ValidateRelative(binding,relative,true);}
        static FileSnapshot ReadTarget(InstallationBinding binding,string relative,out byte[] bytes){
            string path=Absolute(binding,relative);
            return WindowsFileOps.Read(path,MaxRuntimeFileBytes,out bytes);
        }
        static FileSnapshot ReadTarget(InstallationBinding binding,string relative){
            byte[] ignored;return ReadTarget(binding,relative,out ignored);
        }
        static string SnapshotHash(FileSnapshot snapshot){return snapshot.Exists?snapshot.SHA256:"不存在";}
        static bool HasSnapshotHash(FileSnapshot snapshot,string expected){return snapshot.Exists&&String.Equals(snapshot.SHA256,expected,StringComparison.OrdinalIgnoreCase);}
        static bool HashIs(byte[] bytes,string expected){return bytes!=null&&String.Equals(PatchEngine.Hash(bytes),expected,StringComparison.OrdinalIgnoreCase);}
        static void RequireHash(byte[] bytes,string expected,string name){if(!HashIs(bytes,expected))throw new InvalidDataException("运行时资源校验失败："+name);}
        static byte[] ReadEntry(ZipArchive archive,string name){
            var entry=archive.GetEntry(name);if(entry==null||entry.Length<0||entry.Length>MaxRuntimeFileBytes)throw new InvalidDataException("内嵌 Python 2.7 包缺少或超出限制："+name);
            using(var input=entry.Open())using(var output=new MemoryStream()){input.CopyTo(output);if(output.Length!=entry.Length)throw new InvalidDataException("内嵌资源长度不符："+name);return output.ToArray();}
        }
        internal static void ValidateZipEntries(ZipArchive archive,string label,int maximumEntries){
            if(archive==null||archive.Entries.Count>maximumEntries)throw new InvalidDataException(label+" ZIP entry count exceeds the static preflight limit.");
            var names=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach(var entry in archive.Entries){
                string full=entry.FullName;
                if(String.IsNullOrWhiteSpace(full)||full[0]=='/'||full.IndexOf('\\')>=0||full.IndexOf(':')>=0||entry.Length<0||entry.Length>MaxRuntimeFileBytes)throw new InvalidDataException(label+" ZIP contains an invalid path or entry size: "+full);
                string normalized=full.EndsWith("/",StringComparison.Ordinal)?full.Substring(0,full.Length-1):full;
                string[] parts=normalized.Split('/');
                if(normalized.Length==0||parts.Any(part=>part.Length==0||part=="."||part==".."))throw new InvalidDataException(label+" ZIP contains an invalid path: "+full);
                if(!names.Add(normalized))throw new InvalidDataException(label+" ZIP contains a duplicate Windows path: "+full);
            }
        }
        static byte[] NormalizePythonSource(byte[] bytes){
            int start=bytes.Length>=3&&bytes[0]==0xef&&bytes[1]==0xbb&&bytes[2]==0xbf?3:0;var normalized=new List<byte>(bytes.Length);
            for(int i=start;i<bytes.Length;i++){if(bytes[i]==13){if(i+1<bytes.Length&&bytes[i+1]==10)i++;normalized.Add(10);}else normalized.Add(bytes[i]);}
            return normalized.ToArray();
        }
        static ushort PeU16(byte[] bytes,int offset){if(offset<0||offset>bytes.Length-2)throw new InvalidDataException("Truncated PE field.");return BitConverter.ToUInt16(bytes,offset);}
        static uint PeU32(byte[] bytes,int offset){if(offset<0||offset>bytes.Length-4)throw new InvalidDataException("Truncated PE field.");return BitConverter.ToUInt32(bytes,offset);}
        static int PeRvaOffset(byte[] bytes,int optional,int optionalSize,int rva){
            if(rva<0)throw new InvalidDataException("Negative PE RVA.");int sectionTable=optional+optionalSize;
            int sectionCount=PeU16(bytes,optional-18);if(sectionCount<1||sectionCount>32)throw new InvalidDataException("Invalid PE section count.");
            for(int i=0;i<sectionCount;i++){int section=sectionTable+40*i;uint virtualSize=PeU32(bytes,section+8),virtualAddress=PeU32(bytes,section+12),rawSize=PeU32(bytes,section+16),raw=PeU32(bytes,section+20);uint span=Math.Max(virtualSize,rawSize);
                if((uint)rva>=virtualAddress&&(uint)rva-virtualAddress<span){uint delta=(uint)rva-virtualAddress;if(delta>=rawSize||raw+delta>Int32.MaxValue)throw new InvalidDataException("PE RVA is not file-backed.");int offset=(int)(raw+delta);if(offset>=bytes.Length)throw new InvalidDataException("PE RVA exceeds the image.");return offset;}}
            throw new InvalidDataException("Unmapped PE RVA.");
        }
        static HashSet<string> PeImports(byte[] bytes){
            int pe=(int)PeU32(bytes,0x3c);if(pe<64||PeU32(bytes,pe)!=0x00004550||PeU16(bytes,pe+4)!=0x014c)throw new InvalidDataException("Pinned Python DLL is not a valid x86 PE image.");
            int optional=pe+24,optionalSize=PeU16(bytes,pe+20);if(PeU16(bytes,optional)!=0x010b||optionalSize<104)throw new InvalidDataException("Pinned Python DLL does not use the x86 PE32 ABI.");
            int importRva=(int)PeU32(bytes,optional+96+8);if(importRva==0)throw new InvalidDataException("Pinned Python DLL has no import table.");int importOffset=PeRvaOffset(bytes,optional,optionalSize,importRva);var imports=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            for(int i=0;i<4096;i++){int descriptor=importOffset+20*i;if(descriptor<0||descriptor>bytes.Length-20)throw new InvalidDataException("Truncated PE import table.");
                uint original=PeU32(bytes,descriptor),timestamp=PeU32(bytes,descriptor+4),chain=PeU32(bytes,descriptor+8),nameRva=PeU32(bytes,descriptor+12),thunk=PeU32(bytes,descriptor+16);
                if((original|timestamp|chain|nameRva|thunk)==0)return imports;if(nameRva==0)throw new InvalidDataException("Malformed PE import descriptor.");
                int nameOffset=PeRvaOffset(bytes,optional,optionalSize,(int)nameRva),end=nameOffset;while(end<bytes.Length&&bytes[end]!=0&&end-nameOffset<=260)end++;
                if(end==bytes.Length||end-nameOffset>260)throw new InvalidDataException("Malformed PE import name.");string name=Encoding.ASCII.GetString(bytes,nameOffset,end-nameOffset);if(name.Length==0||!imports.Add(name))throw new InvalidDataException("Empty or duplicate PE import name.");}
            throw new InvalidDataException("PE import table entry count exceeds the static limit.");
        }
        static void ValidateRuntimeBinaryDependencies(Dictionary<string,byte[]> data){
            var dice=PeImports(data["dice_py.dll"]);var sqlite=PeImports(data["sqlite3.dll"]);
            if(!dice.Contains("MSVCR90.dll")||!sqlite.Contains("MSVCR90.dll")||!dice.Contains("sqlite3.dll"))throw new InvalidDataException("Pinned CPython DLL import table differs from the reviewed VC90/sqlite dependency set.");
            foreach(string name in dice.Concat(sqlite))if((name.StartsWith("MSVCR",StringComparison.OrdinalIgnoreCase)||name.StartsWith("MSVCP",StringComparison.OrdinalIgnoreCase)||name.StartsWith("MSVCM",StringComparison.OrdinalIgnoreCase))&&!String.Equals(name,"MSVCR90.dll",StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("Pinned CPython DLL has an unreviewed Microsoft CRT import: "+name);
            foreach(string name in new[]{"dice_py.dll","sqlite3.dll"}){string text=Encoding.ASCII.GetString(data[name]);if(text.IndexOf("Microsoft.VC90.CRT",StringComparison.OrdinalIgnoreCase)<0||text.IndexOf(PythonRuntimeContract.RequiredCrtVersion,StringComparison.OrdinalIgnoreCase)<0)throw new InvalidDataException("Pinned CPython DLL is missing its expected VC90 x86 manifest: "+name);}
        }
        static bool SamePythonSource(byte[] left,byte[] right){return NormalizePythonSource(left).SequenceEqual(NormalizePythonSource(right));}
        static FileSnapshot ValidateLegacyLibrary(InstallationBinding binding,byte[] newLibrary){
            string path=WindowsFileOps.ValidateRelative(binding,"pylib2.7.12.zip",true);if(!File.Exists(path))return new FileSnapshot{Exists=false};
            byte[] legacyBytes;var snapshot=WindowsFileOps.Read(path,MaxRuntimeFileBytes,out legacyBytes);
            using(var legacyStream=new MemoryStream(legacyBytes,false))using(var legacy=new ZipArchive(legacyStream,ZipArchiveMode.Read,false))using(var newStream=new MemoryStream(newLibrary,false))using(var candidate=new ZipArchive(newStream,ZipArchiveMode.Read,false)){
                ValidateZipEntries(legacy,"game pylib2.7.12.zip",8192);ValidateZipEntries(candidate,"candidate standard library",4096);
                if(legacy.Entries.Count>8192||candidate.Entries.Count>4096)throw new InvalidDataException("标准库 ZIP 项过多，静态预检停止。");
                foreach(var entry in candidate.Entries.Where(e=>e.FullName.EndsWith(".py",StringComparison.OrdinalIgnoreCase))){
                    var existing=legacy.GetEntry(entry.FullName);if(existing==null)continue;
                    byte[] expected=ReadEntry(candidate,entry.FullName),actual=ReadEntry(legacy,entry.FullName);
                    if(!SamePythonSource(expected,actual))throw new InvalidDataException("现有 pylib2.7.12.zip 的标准库源码与固定上游不同（"+entry.FullName+"）；为避免遮蔽未知定制，停止升级。");
                }
            }
            return snapshot;
        }
        static Dictionary<string,byte[]> ReadBundle(InstallationBinding binding,out FileSnapshot legacyLibrarySnapshot){
            var resource=Assembly.GetExecutingAssembly().GetManifestResourceStream(PythonRuntimeContract.BundleResource);
            if(resource==null)throw new InvalidDataException("BF2OE 构建中缺少固定版本的 CPython 2.7 运行时资产。");
            using(resource)using(var archive=new ZipArchive(resource,ZipArchiveMode.Read,false)){
                ValidateZipEntries(archive,"embedded runtime bundle",16);
                var names=archive.Entries.Select(e=>e.FullName).OrderBy(x=>x,StringComparer.Ordinal).ToArray();
                if(!names.SequenceEqual(BundleEntries.OrderBy(x=>x,StringComparer.Ordinal),StringComparer.Ordinal))throw new InvalidDataException("CPython 2.7 资产清单与固定版本不符。");
                var data=BundleEntries.ToDictionary(name=>name,name=>ReadEntry(archive,name),StringComparer.Ordinal);
                RequireHash(data["dice_py.dll"],PythonRuntimeContract.DiceSha256,"dice_py.dll");
                RequireHash(data["sqlite3.dll"],PythonRuntimeContract.SqliteSha256,"sqlite3.dll");
                RequireHash(data[PythonRuntimeContract.LibraryFile],PythonRuntimeContract.LibrarySha256,PythonRuntimeContract.LibraryFile);
                RequireHash(data["bf2oe_cpython27_bootstrap.py"],PythonRuntimeContract.BootstrapSha256,"bootstrap");
                RequireHash(data["LICENSE"],PythonRuntimeContract.LicenseSha256,"upstream LICENSE");
                string diceText=Encoding.ASCII.GetString(data["dice_py.dll"]),sqliteText=Encoding.ASCII.GetString(data["sqlite3.dll"]);
                foreach(string marker in new[]{"Microsoft.VC90.CRT",PythonRuntimeContract.RequiredCrtVersion})if(diceText.IndexOf(marker,StringComparison.OrdinalIgnoreCase)<0||sqliteText.IndexOf(marker,StringComparison.OrdinalIgnoreCase)<0)throw new InvalidDataException("固定 CPython DLL 的 VC90 CRT manifest 不完整。");
                if(sqliteText.IndexOf("MSVCR90.dll",StringComparison.OrdinalIgnoreCase)<0)throw new InvalidDataException("固定 sqlite3.dll 未包含预期的 MSVCR90 导入。");
                ValidateRuntimeBinaryDependencies(data);
                legacyLibrarySnapshot=ValidateLegacyLibrary(binding,data[PythonRuntimeContract.LibraryFile]);
                return data;
            }
        }
        static Dictionary<string,byte[]> CacheOutputs(Dictionary<string,byte[]> data,PythonRuntimeRoutingArtifacts routing){
            return new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase){
                {PythonRuntimeContract.DiceFile,data["dice_py.dll"]},
                {PythonRuntimeContract.SqliteFile,data["sqlite3.dll"]},
                {PythonRuntimeContract.DiceZipFile,routing.DiceZip},
                {PythonRuntimeContract.PrivateLibraryFile,data[PythonRuntimeContract.LibraryFile]},
                {PythonRuntimeContract.PrivateAssemblyManifestFile,routing.PrivateAssemblyManifest},
                {PythonRuntimeContract.LicenseFile,data["LICENSE"]}};
        }
        static Dictionary<string,byte[]> ReadEmbeddedBundleForApply(){
            HostOperationTiming.Count("python-embedded-bundle-reads",1);
            var resource=Assembly.GetExecutingAssembly().GetManifestResourceStream(PythonRuntimeContract.BundleResource);
            if(resource==null)throw new InvalidDataException("Embedded CPython runtime bundle is missing.");
            using(resource)using(var archive=new ZipArchive(resource,ZipArchiveMode.Read,false)){
                ValidateZipEntries(archive,"embedded runtime bundle",16);
                var names=archive.Entries.Select(e=>e.FullName).OrderBy(x=>x,StringComparer.Ordinal).ToArray();
                if(!names.SequenceEqual(BundleEntries.OrderBy(x=>x,StringComparer.Ordinal),StringComparer.Ordinal))throw new InvalidDataException("Embedded CPython runtime manifest differs from the pinned file list.");
                var data=new Dictionary<string,byte[]>(StringComparer.Ordinal);foreach(string name in new[]{"dice_py.dll","sqlite3.dll",PythonRuntimeContract.LibraryFile,"LICENSE"})data.Add(name,ReadEntry(archive,name));
                RequireHash(data["dice_py.dll"],PythonRuntimeContract.DiceSha256,"dice_py.dll");RequireHash(data["sqlite3.dll"],PythonRuntimeContract.SqliteSha256,"sqlite3.dll");RequireHash(data[PythonRuntimeContract.LibraryFile],PythonRuntimeContract.LibrarySha256,PythonRuntimeContract.LibraryFile);RequireHash(data["LICENSE"],PythonRuntimeContract.LicenseSha256,"LICENSE");
                ValidateRuntimeBinaryDependencies(data);return data;
            }
        }
        internal static Func<byte[],byte[]> CreateEnableRouteTransform(InstallationBinding binding){
            if(binding==null)throw new ArgumentNullException("binding");
            return CreateEnableRouteTransform(ReadEmbeddedBundleForApply());
        }
        static Func<byte[],byte[]> CreateEnableRouteTransform(Dictionary<string,byte[]> assets){
            byte[] dice=assets["dice_py.dll"],sqlite=assets["sqlite3.dll"],library=assets[PythonRuntimeContract.LibraryFile];
            return image=>PythonRuntimeRouting.ComposeForBuild(image,true,dice,sqlite,library).Executable;
        }
        // Inspection and installation must preview/commit the same canonical
        // build. The old EXE is only a settings source for that callback: a
        // normal BF2OE output already has a SettingsRecord after its PE body,
        // and must never be passed to the low-level route patcher again.
        internal static PythonRuntimeRoutingArtifacts PrepareCanonicalInstall(byte[] currentExecutable,Dictionary<string,byte[]> assets,Func<byte[],byte[]> buildWithPython){
            if(buildWithPython==null)throw new InvalidOperationException("Private CPython inspection and install require the canonical CurrentPeBuilder callback.");
            var routing=PythonRuntimeRouting.CreateArtifacts(assets["dice_py.dll"],assets["sqlite3.dll"],assets[PythonRuntimeContract.LibraryFile]);
            PythonRuntimeRouting.ValidateGeneratedManifests(routing.ApplicationManifest,routing.PrivateAssemblyManifest);
            routing.Executable=buildWithPython(currentExecutable);
            if(routing.Executable==null||PythonRuntimeRouting.Recognize(routing.Executable,routing.ApplicationManifest,routing.PrivateAssemblyManifest)!=PythonRuntimeRouteState.Enabled)
                throw new InvalidDataException("Canonical build callback did not return an enabled private Python route with the exact generated sidecar contract.");
            PythonRuntimeRouting.ValidateHostApi(routing.Executable,assets["dice_py.dll"],assets["sqlite3.dll"]);
            return routing;
        }
        static bool SelectsPrivateRuntime(byte[] executable,byte[] manifest){
            return PythonRuntimeRouting.HasExactPrivateExecutableRoute(executable)||
                PythonRuntimeRouting.HasPrivateApplicationDependency(manifest);
        }
        static Func<byte[],byte[]> StockRoute(){
            return image=>PythonRuntimeRouting.ComposeForBuild(image,false,null,null,null).Executable;
        }
        internal static Func<byte[],byte[]> ResolveObservedApplyRoute(InstallationBinding binding,byte[] executable){
            if(binding==null)throw new ArgumentNullException("binding");
            if(executable==null)throw new ArgumentNullException("executable");
            var manifest=ReadStatusFile(binding,PythonRuntimeContract.ApplicationManifestFile);
            return SelectsPrivateRuntime(executable,manifest)?CreateEnableRouteTransform(binding):StockRoute();
        }
        internal static Func<byte[],byte[]> PlanApplyRoute(InstallationBinding binding,byte[] executable,IList<ParticipantRequest> requests,out Action verifyRouteInputs){
            const string manifestPath=PythonRuntimeContract.ApplicationManifestFile;
            byte[] manifest;
            var application=ReadTarget(binding,manifestPath,out manifest);
            verifyRouteInputs=()=>RequireUnchanged(binding,manifestPath,application);
            if(!SelectsPrivateRuntime(executable,manifest))return StockRoute();

            var assets=ReadEmbeddedBundleForApply();
            var routing=PythonRuntimeRouting.CreateArtifacts(assets["dice_py.dll"],assets["sqlite3.dll"],assets[PythonRuntimeContract.LibraryFile]);
            PlanCacheFiles(binding,CacheOutputs(assets,routing),requests,false);
            var enabled=PythonRuntimeRouting.EnablePrivateApplicationDependency(manifest,routing.ApplicationManifest);
            if(!ReferenceEquals(enabled,manifest)){
                requests.Add(Request(manifestPath,application,enabled));
                verifyRouteInputs=null;
            }
            return CreateEnableRouteTransform(assets);
        }
        static void PlanCacheFiles(InstallationBinding binding,Dictionary<string,byte[]> expected,IList<ParticipantRequest> requests,
                bool requireBundleMatch,Dictionary<string,FileSnapshot> reused=null){
            foreach(var item in expected){
                // Ship the license when missing and preserve user edits. The
                // loader never reads it, so it is not a reuse dependency.
                bool license=item.Key==PythonRuntimeContract.LicenseFile;
                if(license&&requests==null)continue;
                string path=Absolute(binding,item.Key);
                if((license||!requireBundleMatch)&&File.Exists(path))continue;
                var before=WindowsFileOps.Read(path,MaxRuntimeFileBytes);
                if(!before.Exists){
                    if(requests!=null)requests.Add(Request(item.Key,before,item.Value));
                    continue;
                }
                if(license)continue;
                if(requireBundleMatch&&!HasSnapshotHash(before,PatchEngine.Hash(item.Value)))
                    throw new InvalidDataException("私有 Python 运行时文件与内置组件不同，已保留："+item.Key);
                if(reused!=null)reused.Add(item.Key,before);
            }
        }
        static void RequireUnchanged(InstallationBinding binding,string relative,FileSnapshot snapshot){
            WindowsFileOps.RequireMatch(Absolute(binding,relative),snapshot,MaxRuntimeFileBytes);
        }
        internal static ParticipantRequest PlanExactStockSidecarRemoval(InstallationBinding binding,out bool preservedUnowned,out Action requireSidecarUnchanged){
            const string relative=PythonRuntimeContract.ApplicationManifestFile;
            byte[] manifest;
            var before=ReadTarget(binding,relative,out manifest);
            requireSidecarUnchanged=()=>RequireUnchanged(binding,relative,before);
            preservedUnowned=before.Exists;
            byte[] disabled;
            try{disabled=PythonRuntimeRouting.DisablePrivateApplicationDependency(manifest);}
            catch(InvalidDataException){return null;}
            if(ReferenceEquals(manifest,disabled))return null;

            preservedUnowned=false;
            requireSidecarUnchanged=null;
            return Request(relative,before,disabled);
        }
        static ParticipantRequest Request(string relative,FileSnapshot before,byte[] after){
            return new ParticipantRequest(PythonRuntimeContract.Role,relative,before,after);
        }
        static byte[] ReadStatusFile(InstallationBinding binding,string relative){
            string path=Absolute(binding,relative);
            try{
                using(var reader=new BinaryReader(new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read))){
                    long length=reader.BaseStream.Length;
                    if(length>MaxRuntimeFileBytes)throw new IOException("文件超过读取上限："+path);
                    var bytes=reader.ReadBytes((int)length);
                    if(bytes.LongLength!=length)throw new IOException("读取期间文件已截断："+path);
                    return bytes;
                }
            }catch(FileNotFoundException){return null;}
            catch(DirectoryNotFoundException){return null;}
        }
        static bool PrivateStatusLibraryReadable(string path){
            try{
                using(var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.Read)){
                    if(stream.Length>MaxRuntimeFileBytes)return false;
                    using(var archive=new ZipArchive(stream,ZipArchiveMode.Read,false)){
                        ValidateZipEntries(archive,Path.GetFileName(path),4096);
                        // Read only the startup modules. The bundled io.py also distinguishes the private library from stock 2.3.4.
                        var buffer=new byte[8192];
                        foreach(string name in new[]{"site.py","encodings/__init__.py","io.py"}){
                            var entry=archive.GetEntry(name);
                            if(entry==null||entry.Length==0||entry.Length>512*1024)return false;
                            using(var input=entry.Open()){
                                long remaining=entry.Length;
                                while(remaining>0){
                                    int count=input.Read(buffer,0,(int)Math.Min(remaining,buffer.Length));
                                    if(count==0)return false;
                                    remaining-=count;
                                }
                                if(input.ReadByte()!=-1)return false;
                            }
                        }
                    }
                }
                return true;
            }catch(FileNotFoundException){return false;}
            catch(DirectoryNotFoundException){return false;}
            catch(InvalidDataException){return false;}
        }
        internal static PythonRuntimeRouteState ReadInstalledRoute(string executable){
            var binding=Binding(executable);
            var current=ReadStatusFile(binding,"BF2.exe");
            if(current==null)throw new FileNotFoundException("读取 Python 版本时找不到 BF2.exe。");
            Bf2150Identity.Require(current);
            var application=ReadStatusFile(binding,PythonRuntimeContract.ApplicationManifestFile);
            var route=PythonRuntimeRouting.Recognize(current,application,null);
            if(route==PythonRuntimeRouteState.Disabled){
                if(!ReferenceEquals(application,PythonRuntimeRouting.DisablePrivateApplicationDependency(application)))
                    return PythonRuntimeRouteState.Conflict;
                var dll=ReadStatusFile(binding,"dice_py.dll");
                if(dll==null)throw new FileNotFoundException("当前游戏目录缺少原版 Python 2.3.4 文件：dice_py.dll");
                PythonRuntimeRouting.ValidateStockDice(current,dll);
                var library=ReadStatusFile(binding,"pylib-2.3.4.zip");
                if(library==null)throw new FileNotFoundException("当前游戏目录缺少原版 Python 2.3.4 文件：pylib-2.3.4.zip");
                StockPythonRuntime.ValidateLibrary(library);
                return route;
            }
            var assembly=ReadStatusFile(binding,PythonRuntimeContract.PrivateAssemblyManifestFile);
            route=PythonRuntimeRouting.Recognize(current,application,assembly);
            if(route!=PythonRuntimeRouteState.Enabled)return route;
            var privateDice=ReadStatusFile(binding,PythonRuntimeContract.DiceFile);
            var privateSqlite=ReadStatusFile(binding,PythonRuntimeContract.SqliteFile);
            if(privateDice==null||privateSqlite==null||!PrivateStatusLibraryReadable(Absolute(binding,PythonRuntimeContract.PrivateLibraryFile))||
                !PrivateStatusLibraryReadable(Absolute(binding,PythonRuntimeContract.DiceZipFile)))
                return PythonRuntimeRouteState.Conflict;
            PythonRuntimeRouting.ValidateHostApi(current,privateDice,privateSqlite);
            return route;
        }
        static bool VersionInRange(Version requested,string range){
            if(String.IsNullOrWhiteSpace(range))return false;string[] parts=range.Split('-');Version low,high;
            if(parts.Length==1)return Version.TryParse(parts[0],out low)&&requested==low;
            return parts.Length==2&&Version.TryParse(parts[0],out low)&&Version.TryParse(parts[1],out high)&&requested>=low&&requested<=high;
        }
        static bool HasAttribute(XmlNode node,string name,string value){var attribute=node==null?null:node.Attributes[name];return attribute!=null&&String.Equals(attribute.Value,value,StringComparison.OrdinalIgnoreCase);}
        static string FindVc90Redirect(){
            string windows=Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            string winsxs=Path.Combine(windows,"WinSxS"),manifests=Path.Combine(winsxs,"Manifests");
            if(!Directory.Exists(manifests))return null;
            Version requested=Version.Parse(PythonRuntimeContract.RequiredCrtVersion);
            foreach(string policy in Directory.GetFiles(manifests,"x86_policy.9.0.microsoft.vc90.crt_*.manifest")){
                try{
                    var document=new XmlDocument();document.XmlResolver=null;document.Load(policy);
                    var policyIdentity=document.SelectSingleNode("//*[local-name()='assemblyIdentity']");
                    if(!HasAttribute(policyIdentity,"name","policy.9.0.Microsoft.VC90.CRT")||!HasAttribute(policyIdentity,"processorArchitecture","x86")||!HasAttribute(policyIdentity,"publicKeyToken","1fc8b3b9a1e18e3b"))continue;
                    foreach(XmlNode redirect in document.SelectNodes("//*[local-name()='bindingRedirect']")){
                        var old=redirect.Attributes["oldVersion"];var next=redirect.Attributes["newVersion"];
                        Version redirected;if(old==null||next==null||!VersionInRange(requested,old.Value)||!Version.TryParse(next.Value,out redirected))continue;
                        string assemblyPattern="x86_microsoft.vc90.crt_1fc8b3b9a1e18e3b_"+next.Value+"_none_*.manifest";
                        string assemblyManifest=Directory.GetFiles(manifests,assemblyPattern).FirstOrDefault();if(assemblyManifest==null)continue;
                        var assemblyDocument=new XmlDocument();assemblyDocument.XmlResolver=null;assemblyDocument.Load(assemblyManifest);
                        var assemblyIdentity=assemblyDocument.SelectSingleNode("//*[local-name()='assemblyIdentity']");
                        if(!HasAttribute(assemblyIdentity,"name","Microsoft.VC90.CRT")||!HasAttribute(assemblyIdentity,"processorArchitecture","x86")||!HasAttribute(assemblyIdentity,"publicKeyToken","1fc8b3b9a1e18e3b")||!HasAttribute(assemblyIdentity,"version",next.Value))continue;
                        string assemblyDirectory=Path.Combine(winsxs,Path.GetFileNameWithoutExtension(assemblyManifest));
                        var files=assemblyDocument.SelectNodes("//*[local-name()='file']");var included=new HashSet<string>(StringComparer.OrdinalIgnoreCase);bool allFilesPresent=files!=null&&files.Count>0;
                        foreach(XmlNode file in files){var name=file.Attributes["name"];if(name==null||Path.GetFileName(name.Value)!=name.Value){allFilesPresent=false;continue;}included.Add(name.Value);if(!File.Exists(Path.Combine(assemblyDirectory,name.Value)))allFilesPresent=false;}
                        if(allFilesPresent&&included.Contains("msvcr90.dll")&&included.Contains("msvcp90.dll")&&included.Contains("msvcm90.dll"))return next.Value;
                    }
                }catch(Exception){}
            }
            return null;
        }
        internal static bool SupportsPrivateAssemblySubdirectory(Version version){return version!=null&&(version.Major>6||version.Major==6&&version.Minor>=1);}
        internal static PythonRuntimeStatus Inspect(string executable){return Inspect(executable,new PythonRuntimeInspectionContext(null,null));}
        internal static PythonRuntimeStatus Inspect(string executable,PythonRuntimeInspectionContext context){
            return Inspect(executable,context,null);
        }
        internal static PythonRuntimeStatus Inspect(string executable,PythonRuntimeInspectionContext context,Func<byte[],byte[]> buildWithPython){
            if(context==null)context=new PythonRuntimeInspectionContext(null,null);
            context.Check("Resolving the selected BF2.exe");var binding=Binding(executable);
            byte[] current;
            var snapshot=ReadTarget(binding,"BF2.exe",out current);
            if(!snapshot.Exists)throw new FileNotFoundException("BF2.exe is missing while reading its Python route.");
            var status=new PythonRuntimeStatus{Root=binding.Root,ExecutableSha256=SnapshotHash(snapshot),PrivateAssemblySubdirSupported=SupportsPrivateAssemblySubdirectory(Environment.OSVersion.Version)};
            try{
                FileSnapshot appSnapshot;
                byte[] app,disabledApp;
                if(PlanDisableRoute(binding,current,out appSnapshot,out app,out disabledApp)){
                    status.IsInstalled=true;
                    context.Check("Validating the game-local Python 2.3.4 runtime");
                    StockPythonRuntime.Read(binding,current);
                    status.CanRestore=true;
                    status.State="Private CPython 2.7 is already enabled or has a configured BF2OE route.";
                    status.Details="The game-local Python 2.3.4 runtime is available. Returning to it rebuilds BF2.exe with current settings and removes the identified BF2OE dependency. Existing private 2.7 cache files are left in place.";
                    return status;
                }
            }catch(Exception error){
                if(!IsDisableInspectionError(error))throw;
                status.State="Return to Python 2.3 is unavailable.";
                status.Details=error.Message;
                return status;
            }
            status.CrtRedirect=FindVc90Redirect();status.CrtReady=status.CrtRedirect!=null;
            status.State="Private CPython 2.7 is an optional upgrade.";
            bool libraryReady=true;string libraryProblem=null;
            try{
                context.Check("Checking x86 VC90 runtime");if(!status.CrtReady)throw new InvalidOperationException("The required x86 VC90 SxS redirect is unavailable.");
                context.Check("Validating pinned CPython assets");FileSnapshot legacyLibrarySnapshot;var bundle=ReadBundle(binding,out legacyLibrarySnapshot);
                context.Check("Previewing canonical BF2.exe with private Python route");var routing=PrepareCanonicalInstall(current,bundle,buildWithPython);
                context.Check("Validating private Python deployment targets");
                byte[] manifest;
                ReadTarget(binding,PythonRuntimeContract.ApplicationManifestFile,out manifest);
                PythonRuntimeRouting.EnablePrivateApplicationDependency(manifest,routing.ApplicationManifest);
                try{PlanCacheFiles(binding,CacheOutputs(bundle,routing),null,true);}
                catch(InvalidDataException){status.UnmanagedRuntimeAssets=true;throw;}
                status.RoutingReady=true;
            }catch(Exception error){libraryReady=false;libraryProblem=error.Message;}
            status.RoutingTestRequired=!PrivateLoaderRuntimeValidated;
            status.CanInstall=status.CrtReady&&status.PrivateAssemblySubdirSupported&&libraryReady&&PrivateLoaderRuntimeValidated&&BuildCurrentRouteIntegrationValidated;
            status.Details=status.CrtReady?"Found x86 VC90 policy redirect "+status.CrtRedirect+" for requested version "+PythonRuntimeContract.RequiredCrtVersion+"; no CRT DLL is copied.":"The optional Python 2.7 install requires a supported Microsoft VC++ 2008 x86 runtime with its SxS policy redirect.";
            status.Details+=" Ordinary Apply uses the original game Python while the upgrade is inactive. Select Install here to enable Python 2.7.";
            if(status.RoutingReady)status.Details+=" "+CompatibilityDetails;
            if(libraryProblem!=null)status.Details+=" "+libraryProblem;
            if(!status.PrivateAssemblySubdirSupported)status.Details+=" This private native SxS assembly uses an assembly-named subfolder, which Windows supports for native private assemblies starting with Windows 7; this optional feature stays disabled on older Windows.";
            if(status.RoutingReady&&!PrivateLoaderRuntimeValidated)status.Details+=" Static x86 imports/exports and private SxS manifests are ready; an isolated x86 static-import loader fixture must pass before install is enabled.";
            if(status.RoutingReady&&!BuildCurrentRouteIntegrationValidated)status.Details+=" The canonical CurrentPeBuilder/ApplyService path has not yet been wired to preserve this optional route before final PE/AI identity stamping; installation stays disabled until that integration is complete.";
            return status;
        }
        internal static string Install(string executable,bool confirmPrivateRuntime,string confirmedExecutableSha256){
            if(!PrivateLoaderRuntimeValidated)throw new InvalidOperationException("Private CPython is not installable yet: the isolated x86 SxS static-import fixture has not passed.");
            if(!BuildCurrentRouteIntegrationValidated)throw new InvalidOperationException("Private CPython is not installable yet: canonical build/Apply route preservation and final PE identity integration have not passed.");
            throw new InvalidOperationException("Private CPython install requires the canonical CurrentPeBuilder callback that composes the route before final PE/AI identity stamping.");
        }
        internal static string Install(string executable,bool confirmPrivateRuntime,string confirmedExecutableSha256,Func<byte[],byte[]> buildWithPython){
            if(!PrivateLoaderRuntimeValidated)throw new InvalidOperationException("Private CPython is not installable yet: the isolated x86 SxS static-import fixture has not passed.");
            if(!BuildCurrentRouteIntegrationValidated)throw new InvalidOperationException("Private CPython is not installable yet: canonical build/Apply route preservation and final PE identity integration have not passed.");
            if(buildWithPython==null)throw new ArgumentNullException("buildWithPython");
            return InstallCore(executable,confirmPrivateRuntime,confirmedExecutableSha256,false,buildWithPython);
        }
#if BF2OE_TEST
        internal static string InstallForTests(string executable){return InstallCore(executable,true,null,true,null);}
        internal static string InstallForTests(string executable,Func<byte[],byte[]> buildWithPython){return InstallCore(executable,true,null,true,buildWithPython);}
#endif
        static string InstallCore(string executable,bool confirmPrivateRuntime,string confirmedExecutableSha256,bool testOnly,Func<byte[],byte[]> buildWithPython){
            if(!confirmPrivateRuntime)throw new OperationCanceledException("The private CPython installation was not confirmed.");
            var binding=Binding(executable);
            using(var heldLock=new InstallationLock(binding))
                return InstallLocked(binding,confirmedExecutableSha256,testOnly,buildWithPython,new TransactionCoordinator(heldLock,null,null));
        }
        static string InstallLocked(InstallationBinding binding,string confirmedExecutableSha256,bool testOnly,Func<byte[],byte[]> buildWithPython,TransactionCoordinator coordinator){
            byte[] current,manifest,privateAssembly;
            var executable=ReadTarget(binding,"BF2.exe",out current);
            if(!testOnly&&String.IsNullOrEmpty(confirmedExecutableSha256))
                throw new OperationCanceledException("请重新读取并确认当前 BF2.exe 后再安装。");
            RequireConfirmedExecutable(executable,confirmedExecutableSha256);
            var application=ReadTarget(binding,PythonRuntimeContract.ApplicationManifestFile,out manifest);
            ReadTarget(binding,PythonRuntimeContract.PrivateAssemblyManifestFile,out privateAssembly);

            if(FindVc90Redirect()==null)throw new InvalidOperationException("The required x86 VC90 WinSxS redirect is missing.");
            FileSnapshot legacyLibrarySnapshot;var assets=ReadBundle(binding,out legacyLibrarySnapshot);
            var cache=PythonRuntimeRouting.CreateArtifacts(assets["dice_py.dll"],assets["sqlite3.dll"],assets[PythonRuntimeContract.LibraryFile]);
            var requests=new List<ParticipantRequest>();
            var reused=new Dictionary<string,FileSnapshot>(StringComparer.OrdinalIgnoreCase);
            PlanCacheFiles(binding,CacheOutputs(assets,cache),requests,true,reused);
            bool routeEnabled=PythonRuntimeRouting.Recognize(current,manifest,privateAssembly)==PythonRuntimeRouteState.Enabled;
            if(routeEnabled&&requests.Count==0)return "私有 Python 2.7 已启用。";

            var routing=routeEnabled?cache:testOnly&&buildWithPython==null
                ?PythonRuntimeRouting.Prepare(current,assets["dice_py.dll"],assets["sqlite3.dll"],assets[PythonRuntimeContract.LibraryFile])
                :PrepareCanonicalInstall(current,assets,buildWithPython);
            byte[] output=routeEnabled?current:routing.Executable;
            byte[] enabledManifest=PythonRuntimeRouting.EnablePrivateApplicationDependency(manifest,routing.ApplicationManifest);
            if(PythonRuntimeRouting.Recognize(output,enabledManifest,routing.PrivateAssemblyManifest)!=PythonRuntimeRouteState.Enabled)
                throw new InvalidDataException("BF2.exe 和应用清单未组成可用的私有 Python 路径。");
            if(!ReferenceEquals(enabledManifest,manifest))
                requests.Add(Request(PythonRuntimeContract.ApplicationManifestFile,application,enabledManifest));
            requests.Add(Request("BF2.exe",executable,output));

            var rootDice=ReadTarget(binding,"dice_py.dll");
            var rootSqlite=ReadTarget(binding,"sqlite3.dll");
            Action dependencies=()=>{
                if(FindVc90Redirect()==null)throw new InvalidOperationException("The reviewed x86 VC90 CRT SxS redirect changed during deployment.");
                RequireUnchanged(binding,"pylib2.7.12.zip",legacyLibrarySnapshot);
                RequireUnchanged(binding,"dice_py.dll",rootDice);
                RequireUnchanged(binding,"sqlite3.dll",rootSqlite);
                if(ReferenceEquals(enabledManifest,manifest))RequireUnchanged(binding,PythonRuntimeContract.ApplicationManifestFile,application);
                foreach(var item in reused)RequireUnchanged(binding,item.Key,item.Value);
            };
            string expected=PatchEngine.Hash(output);
            var result=coordinator.ExecuteWithStagedExe(binding,requests,PythonRuntimeContract.UpgradeKind,
                PatchEngine.Hash(assets["asset-manifest.json"]),"yossizap/BF2-CPython@v1.0/4ceb430f/private-sxs",
                (stage,bytes,sha256)=>{
                    if(sha256!=expected)throw new InvalidDataException("暂存的 BF2.exe 和已验证的 Python 2.7 输出不同。");
                    PatchEngine.VerifyWindowsImage(stage);
                },dependencies);
            RequireCommit(result);
            return result.Message+" 已启用私有 Python 2.7。游戏根目录的 dice_py.dll 和 sqlite3.dll 保留。";
        }
        // Ordinary Apply may rebuild BF2.exe while the private route is
        // active. Disable it through the same current image composition so
        // the current settings and final image identity are retained.
        internal static string DisablePrivateRoute(string executable,Func<byte[],byte[]> rebuildWithoutPython,string confirmedExecutableSha256=null){
            if(rebuildWithoutPython==null)throw new ArgumentNullException("rebuildWithoutPython","Disabling CPython requires a canonical route-free build callback.");
            var binding=Binding(executable);
            using(var heldLock=new InstallationLock(binding))
                return DisablePrivateRouteLocked(binding,rebuildWithoutPython,confirmedExecutableSha256,new TransactionCoordinator(heldLock,null,null));
        }
        static bool IsDisableInspectionError(Exception error){
            return error is IOException||error is UnauthorizedAccessException||error is InvalidDataException;
        }
        static bool PlanDisableRoute(InstallationBinding binding,byte[] executable,
                out FileSnapshot application,out byte[] manifest,out byte[] disabledManifest){
            Bf2150Identity.Require(executable);
            bool privateExe=PythonRuntimeRouting.HasExactPrivateExecutableRoute(executable);
            if(!privateExe&&PythonRuntimeRouting.Recognize(executable,null,null)!=PythonRuntimeRouteState.Disabled)
                throw new InvalidDataException("BF2.exe contains an unrecognized private Python route.");
            application=ReadTarget(binding,PythonRuntimeContract.ApplicationManifestFile,out manifest);
            disabledManifest=PythonRuntimeRouting.DisablePrivateApplicationDependency(manifest);
            return privateExe||!ReferenceEquals(manifest,disabledManifest);
        }
        static string DisablePrivateRouteLocked(InstallationBinding binding,Func<byte[],byte[]> rebuildWithoutPython,string confirmedExecutableSha256,TransactionCoordinator coordinator){
            byte[] current,manifest,disabledManifest;
            var before=ReadTarget(binding,"BF2.exe",out current);
            RequireConfirmedExecutable(before,confirmedExecutableSha256);
            FileSnapshot application;
            if(!PlanDisableRoute(binding,current,out application,out manifest,out disabledManifest))
                throw new InvalidOperationException("No BF2OE private Python route needs to be disabled.");
            var stock=StockPythonRuntime.Read(binding,current);
            byte[] routeFree;
            var reader=FeatureEngine.Embedded();
            using(reader.Store){
                var settings=reader.ReadInstalledSettings(current,PythonRuntimeUpgradeService.ResolveObservedApplyRoute(binding,current)).Copy();
                routeFree=BuildRouteFreeImage(rebuildWithoutPython,current);
                var written=reader.ReadInstalledSettings(routeFree,null);
                if(!written.Report.CurrentRuntimeDiagnostics||!SettingsRegistry.Equal(settings,written.Copy()))
                    throw new InvalidDataException("The route-free build did not preserve the current settings.");
            }

            var requests=new List<ParticipantRequest>();
            bool changeManifest=!ReferenceEquals(manifest,disabledManifest);
            if(changeManifest)requests.Add(Request(PythonRuntimeContract.ApplicationManifestFile,application,disabledManifest));
            requests.Add(Request("BF2.exe",before,routeFree));
            Action dependencies=()=>{
                stock.RequireUnchanged(binding);
                if(!changeManifest)WindowsFileOps.RequireMatch(Absolute(binding,PythonRuntimeContract.ApplicationManifestFile),application,MaxRuntimeFileBytes);
            };
            var result=coordinator.Execute(binding,requests,PythonRuntimeContract.RestoreKind,null,"python27-private-sxs-restore",
                PatchEngine.VerifyWindowsImage,dependencies);
            RequireCommit(result);
            return result.Message+" 已按当前设置恢复游戏目录的 Python 2.3.4 加载路径。2.7 私有缓存保留。";
        }
        static void RequireCommit(CommitResult result){
            if(!result.Success)throw new IOException(result.Message+(String.IsNullOrEmpty(result.JournalPath)?"":" 暂存记录："+result.JournalPath));
        }
        static void RequireConfirmedExecutable(FileSnapshot snapshot,string confirmedSha256){
            if(!snapshot.Exists)throw new FileNotFoundException("BF2.exe is missing.");
            if(!String.IsNullOrEmpty(confirmedSha256)&&!HasSnapshotHash(snapshot,confirmedSha256))
                throw new OperationCanceledException("BF2.exe changed after confirmation. Refresh its status and confirm again.");
        }
        static byte[] BuildRouteFreeImage(Func<byte[],byte[]> rebuildWithoutPython,byte[] current){
            byte[] restored=rebuildWithoutPython(current);
            if(restored==null||PythonRuntimeRouting.Recognize(restored,null,null)!=PythonRuntimeRouteState.Disabled)
                throw new InvalidDataException("The build callback did not return a route-free BF2.exe image.");
            Bf2150Identity.Require(restored);
            return restored;
        }
    }
}
