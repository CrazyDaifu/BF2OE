using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace BF2Patcher {
    // Resources are prepared globally and owned independently by each mod.
    internal static class SmokeResourceService {
        sealed class PendingMemo {
            internal string Stamp,Status;internal string[] SourcePaths;internal bool Pending;internal int Tick,MaxAgeMs;
        }
        sealed class SourceRow { internal string Path,Entry;internal byte[] Original; }
        struct ZipSourceMatch { internal ZipArchiveEntry Entry;internal bool Duplicate; }
        sealed class SourceProbe { internal string Path;internal bool Exists; }
        sealed class RuntimeSource { internal string Path;internal bool Exists;internal ulong Size,WriteTime; }
        sealed class ArchiveState { internal SourceRow[] Sources;internal SourceProbe[] Probes;internal RuntimeSource[] RuntimeSources;internal string[] Paths; }
        static readonly object pendingLock=new object();
        static readonly Dictionary<string,PendingMemo> pendingMemos=new Dictionary<string,PendingMemo>(StringComparer.OrdinalIgnoreCase);
        static string pendingScope;

        internal static void InvalidatePendingCache() { lock(pendingLock)pendingMemos.Clear(); }

        static string Quote(string value) {
            if (value.IndexOf('"') >= 0) throw new ArgumentException("无效的烟幕资源路径。");
            return "\"" + value + "\"";
        }

        // The native startup path uses the game's byte-string FileManager ABI.
        // Reject unsupported names before extracting the private runtime; do not
        // silently create an archive that the game cannot select.
        internal static bool ValidRuntimeModName(string name) {
            if (!SmokeNamesDocument.IsValidModName(name) || name.Length>128 || name.EndsWith(".") || name.EndsWith(" ")) return false;
            foreach(char c in name) if(c<32||c>126||"<>:\"/\\|?*".IndexOf(c)>=0)return false;
            string stem=name.Split('.')[0].ToUpperInvariant();
            if(stem=="CON"||stem=="PRN"||stem=="AUX"||stem=="NUL"||stem=="CONIN$"||stem=="CONOUT$")return false;
            if(stem.Length==4&&(stem.StartsWith("COM",StringComparison.Ordinal)||stem.StartsWith("LPT",StringComparison.Ordinal))&&stem[3]>='1'&&stem[3]<='9')return false;
            return true;
        }

        // Global enable enumerates eligible installed mods. The saved name
        // only anchors readback and cleanup for older installations.
        internal static string NormalizeEnabledTarget(bool enabled,string name) {
            return enabled&&!ValidRuntimeModName(name)?"bf2":name;
        }
        static bool MissingModDirectory(string root,string name) {
            try { return (File.GetAttributes(Path.Combine(root,"mods",name))&FileAttributes.Directory)==0; }
            catch(FileNotFoundException) { return true; }
            catch(DirectoryNotFoundException) { return true; }
        }

        static bool EqualFiles(string first,string second) {
            const long maximum=64L*1024*1024;
            using(var a=new FileStream(first,FileMode.Open,FileAccess.Read,FileShare.Read))
            using(var b=new FileStream(second,FileMode.Open,FileAccess.Read,FileShare.Read)) {
                if(a.Length<=0||a.Length>maximum||a.Length!=b.Length)return false;
                byte[] left=new byte[65536],right=new byte[65536];
                while(true) {
                    int x=a.Read(left,0,left.Length),y=b.Read(right,0,right.Length);
                    if(x!=y)return false;
                    if(x==0)return true;
                    for(int i=0;i<x;i++)if(left[i]!=right[i])return false;
                }
            }
        }

        static bool StreamMatches(Stream stream,byte[] expected) {
            byte[] buffer=new byte[65536];int offset=0;
            while(true) {
                int count=stream.Read(buffer,0,buffer.Length);
                if(count==0)return offset==expected.Length;
                if(count>expected.Length-offset)return false;
                for(int i=0;i<count;i++)if(buffer[i]!=expected[offset+i])return false;
                offset+=count;
            }
        }

        static bool ProbeExists(string path) {
            try { return (File.GetAttributes(path)&FileAttributes.Directory)==0; }
            catch(FileNotFoundException) { return false; }
            catch(DirectoryNotFoundException) { return false; }
        }

        static bool ZipSourcesMatch(IEnumerable<ZipArchiveEntry> entries,SourceRow[] sources) {
            var matches=new Dictionary<string,ZipSourceMatch>(StringComparer.OrdinalIgnoreCase);
            foreach(var row in sources)matches[row.Entry]=new ZipSourceMatch();
            foreach(var entry in entries) {
                ZipSourceMatch match;
                if(!matches.TryGetValue(entry.FullName,out match))continue;
                if(match.Entry==null)match.Entry=entry;
                else match.Duplicate=true;
                matches[entry.FullName]=match;
            }
            foreach(var row in sources) {
                var match=matches[row.Entry];
                if(match.Entry==null||match.Duplicate||match.Entry.Length!=row.Original.Length)return false;
                using(var stream=match.Entry.Open())if(!StreamMatches(stream,row.Original))return false;
            }
            return true;
        }

        static bool SourcesMatch(ArchiveState state,out string reason) {
            // The native startup gate checks existence, size and FILETIME for
            // every runtime.sources row, not only the referenced ZIP entries.
            // A ZIP update that leaves those entries unchanged still makes the
            // native gate reject it and therefore must remain pending here.
            // Even if the entries recorded from the previous scan match, an
            // archive can now contain a new competing definition. Therefore a
            // metadata change still requires a fresh complete scan on Apply.
            reason=null;string metadataChanged=null;
            foreach(var row in state.RuntimeSources) {
                FileAttributes attributes;
                try { attributes=File.GetAttributes(row.Path); }
                catch(FileNotFoundException) { if(row.Exists){reason="烟雾来源文件缺失："+Path.GetFileName(row.Path)+"；请检查模组后重新应用。";return false;}continue; }
                catch(DirectoryNotFoundException) { if(row.Exists){reason="烟雾来源文件缺失："+Path.GetFileName(row.Path)+"；请检查模组后重新应用。";return false;}continue; }
                if(!row.Exists){reason="烟雾来源搜索路径发生变化；请重新应用以重新扫描。";return false;}
                if((attributes&(FileAttributes.Directory|FileAttributes.ReparsePoint))!=0){reason="烟雾来源不是受支持的普通文件："+Path.GetFileName(row.Path)+"。";return false;}
                var info=new FileInfo(row.Path);
                if(info.Length<0||(ulong)info.Length!=row.Size||(ulong)info.LastWriteTimeUtc.ToFileTimeUtc()!=row.WriteTime)
                    if(metadataChanged==null)metadataChanged=Path.GetFileName(row.Path);
            }
            foreach(var probe in state.Probes)if(ProbeExists(probe.Path)!=probe.Exists){reason="烟雾来源搜索路径发生变化；请重新应用以重新扫描。";return false;}
            foreach(var group in state.Sources.GroupBy(x=>x.Path,StringComparer.OrdinalIgnoreCase)) {
                if(!FilePresent(group.Key)){reason="烟雾来源文件缺失："+Path.GetFileName(group.Key)+"；请检查模组后重新应用。";return false;}
                var plain=group.Where(x=>x.Entry==null).ToArray();
                var zipped=group.Where(x=>x.Entry!=null).ToArray();
                if(plain.Length>1||(plain.Length!=0&&zipped.Length!=0)){reason="烟雾来源记录不一致；请重新应用。";return false;}
                if(plain.Length==1) {
                    using(var stream=new FileStream(group.Key,FileMode.Open,FileAccess.Read,FileShare.Read))
                        if(!StreamMatches(stream,plain[0].Original)){reason="烟雾来源内容已变化："+Path.GetFileName(group.Key)+"；请重新应用。";return false;}
                    continue;
                }
                using(var file=new FileStream(group.Key,FileMode.Open,FileAccess.Read,FileShare.Read))
                using(var archive=new ZipArchive(file,ZipArchiveMode.Read))
                    if(!ZipSourcesMatch(archive.Entries,zipped)){reason="烟雾来源条目已变化："+Path.GetFileName(group.Key)+"；请重新应用。";return false;}
            }
            if(metadataChanged!=null){reason="烟雾来源的大小或时间已变化："+metadataChanged+"；已记录的条目未变，请重新应用以重扫来源并更新启动检查。";return false;}
            return true;
        }

        static string SafeSourcePath(string root,string relative) {
            if(String.IsNullOrWhiteSpace(relative)||Path.IsPathRooted(relative)||relative.IndexOf(':')>=0||relative.IndexOf('\0')>=0)
                throw new InvalidDataException("烟雾来源路径无效。");
            string[] parts=relative.Replace('\\','/').Split('/');
            if(parts.Any(x=>String.IsNullOrEmpty(x)||x=="."||x==".."))throw new InvalidDataException("烟雾来源路径无效。");
            string full=Path.GetFullPath(Path.Combine(root,String.Join(Path.DirectorySeparatorChar.ToString(),parts)));
            if(!full.StartsWith(root.TrimEnd(Path.DirectorySeparatorChar)+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))
                throw new InvalidDataException("烟雾来源路径超出游戏目录。");
            return full;
        }

        static RuntimeSource[] ReadRuntimeSources(ZipArchive archive,string root,string modName,IEnumerable<string> expectedPaths) {
            const string name="BF2OE_Smoke/runtime.sources";
            var matches=archive.Entries.Where(e=>String.Equals(e.FullName,name,StringComparison.OrdinalIgnoreCase)).ToArray();
            if(matches.Length!=1||matches[0].FullName!=name||matches[0].Length<12||matches[0].Length>65536||matches[0].CompressedLength!=matches[0].Length)
                throw new InvalidDataException("烟雾启动来源校验记录缺失或无效。");
            byte[] data;
            using(var input=matches[0].Open())using(var output=new MemoryStream()) { input.CopyTo(output);data=output.ToArray(); }
            return ParseRuntimeSources(data,root,modName,expectedPaths);
        }

        static RuntimeSource[] ParseRuntimeSources(byte[] data,string root,string modName,IEnumerable<string> expectedPaths) {
            var magic=new byte[]{(byte)'S',(byte)'M',(byte)'K',(byte)'S',(byte)'R',(byte)'C',(byte)'1',0};
            if(data.Length<12||!data.Take(8).SequenceEqual(magic))throw new InvalidDataException("烟雾启动来源校验格式无效。");
            uint count=BitConverter.ToUInt32(data,8);if(count==0||count>512)throw new InvalidDataException("烟雾启动来源数量无效。");
            int pos=12;var rows=new List<RuntimeSource>();var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var encoding=new UnicodeEncoding(false,false,true);
            string rootPrefix=root.EndsWith("\\",StringComparison.Ordinal)?root:root+"\\";
            for(uint i=0;i<count;i++) {
                if(pos>data.Length-20)throw new InvalidDataException("烟雾启动来源记录不完整。");
                int units=BitConverter.ToUInt16(data,pos),flags=BitConverter.ToUInt16(data,pos+2);
                ulong size=BitConverter.ToUInt64(data,pos+4),time=BitConverter.ToUInt64(data,pos+12);pos+=20;
                if(units<1||units>500||flags>1||rootPrefix.Length+units>=511||units>(data.Length-pos)/2)
                    throw new InvalidDataException("烟雾启动来源记录越界。");
                string relative;try { relative=encoding.GetString(data,pos,units*2); }
                catch(DecoderFallbackException) { throw new InvalidDataException("烟雾启动来源路径编码无效。"); }
                pos+=units*2;
                if(relative.Any(c=>c<32||"<>:\\|?*\"".IndexOf(c)>=0))throw new InvalidDataException("烟雾启动来源路径无效。");
                string path=SafeSourcePath(root,relative);
                if(!seen.Add(path)||(flags==0&&(size!=0||time!=0)))throw new InvalidDataException("烟雾启动来源记录重复或无效。");
                rows.Add(new RuntimeSource{Path=path,Exists=flags==1,Size=size,WriteTime=time});
            }
            string server=Path.GetFullPath(Path.Combine(root,"mods",modName,"ServerArchives.con"));
            string client=Path.GetFullPath(Path.Combine(root,"mods",modName,"ClientArchives.con"));
            if(pos!=data.Length||(expectedPaths!=null&&!seen.SetEquals(expectedPaths))||
               !rows.Any(x=>x.Exists&&String.Equals(x.Path,server,StringComparison.OrdinalIgnoreCase))||
               !rows.Any(x=>x.Exists&&String.Equals(x.Path,client,StringComparison.OrdinalIgnoreCase)))
                throw new InvalidDataException("烟雾启动来源记录与所用模组资源不一致。");
            return rows.ToArray();
        }

        static ArchiveState ReadEmptyScan(string archivePath,string root,string modName,IList<string> names,int minMs,int axisMm) {
            string cache=Path.Combine(Path.GetDirectoryName(archivePath),"_receipts",modName.ToLowerInvariant()+".empty");
            if(!FilePresent(cache))return null;
            var info=new FileInfo(cache);
            if((info.Attributes&FileAttributes.ReparsePoint)!=0||info.Length>102400)return null;
            byte[] data=File.ReadAllBytes(cache);
            var prefix=Encoding.ASCII.GetBytes("BF2OE-EMPTY-7\0"+modName.ToLowerInvariant()+"\0"+
                String.Join(",",names.Select(n=>n.ToLowerInvariant()).OrderBy(n=>n,StringComparer.Ordinal))+"\0");
            if(data.Length<prefix.Length+20||!data.Take(prefix.Length).SequenceEqual(prefix)||
               BitConverter.ToInt32(data,prefix.Length)!=minMs||BitConverter.ToInt32(data,prefix.Length+4)!=axisMm)return null;
            var rows=ParseRuntimeSources(data.Skip(prefix.Length+8).ToArray(),root,modName,null);
            return new ArchiveState{RuntimeSources=rows,Paths=rows.Select(r=>r.Path).ToArray(),Probes=new SourceProbe[0],Sources=new SourceRow[0]};
        }
        static ArchiveState ReadArchiveState(string archivePath,string root,string modName,IList<string> requestedNames,int minLifetimeMs,int minAxisMm) {
            using(var archive=ZipFile.OpenRead(archivePath)) {
                var found=archive.Entries.Where(e=>String.Equals(e.FullName,"BF2OE_Smoke/runtime.marker",StringComparison.OrdinalIgnoreCase)).ToArray();
                if(found.Length!=1||found[0].FullName!="BF2OE_Smoke/runtime.marker"||found[0].Length!=23)throw new InvalidDataException("烟雾资源标记无效。");
                using(var stream=found[0].Open())using(var memory=new MemoryStream()) {
                    stream.CopyTo(memory);
                    if(Encoding.ASCII.GetString(memory.ToArray())!="BF2OE_SMOKE_OVERLAY_V1\n")throw new InvalidDataException("烟雾资源标记无效。");
                }
                var configs=archive.Entries.Where(e=>String.Equals(e.FullName,"BF2OE_Smoke/host-settings.json",StringComparison.OrdinalIgnoreCase)).ToArray();
                if(configs.Length!=1||configs[0].FullName!="BF2OE_Smoke/host-settings.json"||configs[0].Length<=0||configs[0].Length>16*1024*1024)
                    throw new InvalidDataException("烟雾来源记录缺失或过大。");
                string json;using(var reader=new StreamReader(configs[0].Open(),Encoding.UTF8,true))json=reader.ReadToEnd();
                var map=new JavaScriptSerializer{MaxJsonLength=16*1024*1024}.DeserializeObject(json) as Dictionary<string,object>;
                if(map!=null&&map.ContainsKey("schema")&&Object.Equals(map["schema"],2)&&
                   (!map.ContainsKey("generatorRevision")||!Object.Equals(map["generatorRevision"],6)))
                    throw new InvalidDataException("烟雾资源生成规则版本已变更，请重新应用。");
                if(map==null||map.Count!=8||!map.ContainsKey("schema")||!(map["schema"] is int)||(int)map["schema"]!=2||
                   !map.ContainsKey("mod")||!String.Equals(map["mod"] as string,modName,StringComparison.OrdinalIgnoreCase)||
                   !map.ContainsKey("names")||!map.ContainsKey("sources")||!map.ContainsKey("probes"))throw new InvalidDataException("烟雾资源配置与当前模组不一致。");
                if(!map.ContainsKey("minLifetimeMs")||!Object.Equals(map["minLifetimeMs"],minLifetimeMs)||!map.ContainsKey("minAxisMm")||!Object.Equals(map["minAxisMm"],minAxisMm))throw new InvalidDataException("烟雾生成条件已改变，请重新应用。");
                var raw=map["names"] as object[];if(raw==null||raw.Any(x=>!(x is string)))throw new InvalidDataException("烟雾名称记录无效。");
                var actual=new HashSet<string>(raw.Cast<string>(),StringComparer.OrdinalIgnoreCase);
                if(actual.Count!=raw.Length||!actual.SetEquals(requestedNames))throw new InvalidDataException("烟雾名称已改变，需要重新应用。");
                var sourceValues=map["sources"] as object[];var probeValues=map["probes"] as object[];
                if(sourceValues==null||sourceValues.Length==0||sourceValues.Length>1024||probeValues==null||probeValues.Length>4096)
                    throw new InvalidDataException("烟雾来源记录数量无效。");
                var sources=new List<SourceRow>();long total=0;var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach(object value in sourceValues) {
                    var row=value as Dictionary<string,object>;
                    if(row==null||row.Count!=3||!row.ContainsKey("file")||!row.ContainsKey("entry")||!row.ContainsKey("data")||!(row["file"] is string)||!(row["data"] is string)||
                       (row["entry"]!=null&&!(row["entry"] is string)))throw new InvalidDataException("烟雾来源记录无效。");
                    string path=SafeSourcePath(root,(string)row["file"]),entry=row["entry"] as string;
                    if(entry!=null&&(entry.Length==0||entry.Length>=512||entry.IndexOf('\0')>=0))throw new InvalidDataException("烟雾来源条目名称无效。");
                    if(!seen.Add(path+"\0"+(entry??"")))throw new InvalidDataException("烟雾来源条目重复。");
                    byte[] bytes;try{bytes=Convert.FromBase64String((string)row["data"]);}catch(FormatException){throw new InvalidDataException("烟雾来源内容无效。");}
                    total+=bytes.Length;if(total>8L*1024*1024)throw new InvalidDataException("烟雾来源记录过大。");
                    sources.Add(new SourceRow{Path=path,Entry=entry,Original=bytes});
                }
                var probes=new List<SourceProbe>();var seenProbes=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach(object value in probeValues) {
                    var row=value as Dictionary<string,object>;
                    if(row==null||row.Count!=2||!row.ContainsKey("file")||!(row["file"] is string)||!row.ContainsKey("exists")||!(row["exists"] is bool))throw new InvalidDataException("烟雾搜索路径记录无效。");
                    string path=SafeSourcePath(root,(string)row["file"]);if(!seenProbes.Add(path))throw new InvalidDataException("烟雾搜索路径重复。");
                    probes.Add(new SourceProbe{Path=path,Exists=(bool)row["exists"]});
                }
                string[] paths=sources.Select(x=>x.Path).Concat(probes.Select(x=>x.Path)).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
                return new ArchiveState{Sources=sources.ToArray(),Probes=probes.ToArray(),RuntimeSources=ReadRuntimeSources(archive,root,modName,paths),Paths=paths};
            }
        }

        // File preparation is not proof of native mount or gameplay success.
        // Unreadable/conflicting state stays pending rather than looking ready.
        static bool FilePresent(string path) {
            try { var attributes=File.GetAttributes(path);if((attributes&FileAttributes.Directory)!=0)throw new IOException("烟雾资源路径是目录："+path);return true; }
            catch(FileNotFoundException) { return false; }
            catch(DirectoryNotFoundException) { return false; }
        }

        static string PathStamp(string path,bool directory,out long length) {
            length=0;
            try {
                var attributes=File.GetAttributes(path);
                if(directory)return ((int)attributes).ToString()+":"+Directory.GetCreationTimeUtc(path).Ticks;
                if((attributes&FileAttributes.Directory)!=0)throw new IOException("烟雾资源路径是目录："+path);
                var info=new FileInfo(path);length=info.Length;
                return ((int)attributes).ToString()+":"+length+":"+info.CreationTimeUtc.Ticks+":"+info.LastWriteTimeUtc.Ticks;
            } catch(FileNotFoundException) { return "missing"; }
              catch(DirectoryNotFoundException) { return "missing"; }
        }

        static string PendingStamp(string gameExePath,string modName,string[] sourcePaths,out int maxAgeMs) {
            string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
            string privateRoot=Path.Combine(root,"BF2OE"),resources=Path.Combine(privateRoot,"resources"),smoke=Path.Combine(resources,"smoke"),receipts=Path.Combine(smoke,"_receipts");
            string name=modName.ToLowerInvariant()+".zip",archive=Path.Combine(smoke,name),receipt=Path.Combine(receipts,name);
            var stamp=new StringBuilder();long length=0,largest=0;
            stamp.Append(PathStamp(Path.Combine(receipts,modName.ToLowerInvariant()+".empty"),false,out length)).Append('|');
            foreach(string path in new[]{privateRoot,resources,smoke,receipts})stamp.Append(PathStamp(path,true,out length)).Append('|');
            stamp.Append(PathStamp(Path.Combine(smoke,"_pending",modName.ToLowerInvariant()+".pending"),true,out length)).Append('|');
            foreach(string path in new[]{archive,receipt}){stamp.Append(PathStamp(path,false,out length)).Append('|');largest=Math.Max(largest,length);}
            if(sourcePaths!=null)foreach(string path in sourcePaths)stamp.Append(PathStamp(path,false,out length)).Append('|');
            // Large archives are revisited less often when metadata is stable;
            // any existence/size/time/attribute change invalidates immediately.
            maxAgeMs=largest>1024*1024||(sourcePaths!=null&&sourcePaths.Length>0)?30000:2000;
            return stamp.ToString();
        }

        internal static bool Pending(string gameExePath,string modName,string userNamesJson,bool enabled,out string status) {
            return PendingFiltered(gameExePath,modName,userNamesJson,enabled,out status,4000,3000);
        }
        static string[] InstalledRuntimeMods(string root,string referenceMod) {
            return Directory.EnumerateDirectories(Path.Combine(root,"mods")).Select(Path.GetFileName)
                .Where(m=>ValidRuntimeModName(m)&&
                    File.Exists(Path.Combine(root,"mods",m,"ServerArchives.con"))&&File.Exists(Path.Combine(root,"mods",m,"ClientArchives.con")))
                .OrderByDescending(m=>String.Equals(m,referenceMod,StringComparison.OrdinalIgnoreCase))
                .ThenBy(m=>m,StringComparer.OrdinalIgnoreCase).ToArray();
        }
        internal static bool PendingInstalledFiltered(string gameExePath,string referenceMod,string userNamesJson,bool enabled,out string status,int minLifetimeMs,int minAxisMm) {
            if(!enabled||String.IsNullOrWhiteSpace(gameExePath)||!File.Exists(gameExePath))
                return PendingFiltered(gameExePath,referenceMod,userNamesJson,enabled,out status,minLifetimeMs,minAxisMm);
            try{
                string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
                var installed=InstalledRuntimeMods(root,NormalizeEnabledTarget(true,referenceMod));
                if(installed.Length==0){status="没有找到包含客户端和服务端归档配置的模组。";return true;}
                foreach(string mod in installed){
                    string detail;
                    if(PendingFiltered(gameExePath,mod,userNamesJson,true,out detail,minLifetimeMs,minAxisMm)){
                        status="模组“"+mod+"”："+detail;return true;
                    }
                }
                status="已核对 "+installed.Length+" 个模组的烟雾资源；游戏挂载和遮蔽效果待验证。";
                return false;
            }catch(IOException error){status="烟雾资源状态未知："+error.Message;return true;}
             catch(UnauthorizedAccessException error){status="烟雾资源状态未知："+error.Message;return true;}
        }
        internal static bool PendingFiltered(string gameExePath,string modName,string userNamesJson,bool enabled,out string status,int minLifetimeMs,int minAxisMm) {
            modName=NormalizeEnabledTarget(enabled,modName);
            // Invalid paths and unreadable metadata use the noncached path so
            // uncertainty never becomes an affirmative readiness result.
            if(String.IsNullOrWhiteSpace(gameExePath)||!File.Exists(gameExePath)||!ValidRuntimeModName(modName))
                return ComputePending(gameExePath,modName,userNamesJson,enabled,null,out status);
            if(!enabled){
                try{
                    if(MissingModDirectory(Path.GetDirectoryName(Path.GetFullPath(gameExePath)),modName)){
                        status="烟雾设置已关闭。旧参考模组目录已不存在，保留此前资源缓存。";return false;
                    }
                }catch(IOException error){status="烟雾资源状态未知："+error.Message;return true;}
                 catch(UnauthorizedAccessException error){status="烟雾资源状态未知："+error.Message;return true;}
            }
            string scope=Path.GetFullPath(gameExePath).ToUpperInvariant()+"\0"+(userNamesJson??"<retain>")+"\0"+(enabled?"1":"0")+"|"+minLifetimeMs+"|"+minAxisMm;
            lock(pendingLock) {
                try {
                    if(pendingScope!=scope){pendingMemos.Clear();pendingScope=scope;}
                    int now=Environment.TickCount,age;
                    PendingMemo pendingMemo;
                    if(pendingMemos.TryGetValue(modName,out pendingMemo)) {
                        string cachedStamp=PendingStamp(gameExePath,modName,pendingMemo.SourcePaths,out age);
                        if(pendingMemo.Stamp==cachedStamp&&unchecked((uint)(now-pendingMemo.Tick))<(uint)pendingMemo.MaxAgeMs) {
                            status=pendingMemo.Status;return pendingMemo.Pending;
                        }
                    }
                    string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
                    string archive=Path.Combine(root,"BF2OE","resources","smoke",modName.ToLowerInvariant()+".zip");
                    string archiveStamp=PendingStamp(gameExePath,modName,null,out age);
                    ArchiveState state=enabled&&FilePresent(archive)?ReadArchiveState(archive,root,modName,SmokeNamesDocument.Read(userNamesJson),minLifetimeMs,minAxisMm):null;
                    if(enabled&&state==null)state=ReadEmptyScan(archive,root,modName,SmokeNamesDocument.Read(userNamesJson),minLifetimeMs,minAxisMm);
                    string[] sources=state==null?new string[0]:state.Paths;
                    string stamp=PendingStamp(gameExePath,modName,sources,out age);
                    bool pending=ComputePending(gameExePath,modName,userNamesJson,enabled,state,out status);
                    int secondAge;string after=PendingStamp(gameExePath,modName,sources,out secondAge);
                    if(stamp!=after||archiveStamp!=PendingStamp(gameExePath,modName,null,out age)) {
                        pendingMemos.Remove(modName);status="烟雾资源检查期间发生变化，请重试。";return true;
                    }
                    pendingMemos[modName]=new PendingMemo{Stamp=after,Status=status,SourcePaths=sources,Pending=pending,Tick=now,MaxAgeMs=secondAge};
                    return pending;
                } catch(Exception error) {
                    if(!(error is IOException||error is InvalidDataException||error is UnauthorizedAccessException||error is ArgumentException||error is NotSupportedException||error is InvalidOperationException))throw;
                    pendingMemos.Remove(modName);status="烟雾资源状态未知："+error.Message;return true;
                }
            }
        }

        static bool ComputePending(string gameExePath,string modName,string userNamesJson,bool enabled,ArchiveState state,out string status) {
            status="烟雾资源状态未知。";
            try {
                if(String.IsNullOrWhiteSpace(gameExePath)||!File.Exists(gameExePath)) {
                    status="游戏文件不可用；请重新选择 BF2.exe。";return true;
                }
                if(!ValidRuntimeModName(modName)) {
                    if(!enabled&&SmokeNamesDocument.IsValidModName(modName)) {
                        status="烟雾设置已关闭。此模组需要受支持的 ASCII 目录名才能管理烟雾资源。";return false;
                    }
                    status="烟雾运行时暂不支持该模组目录名；请使用安全的 ASCII 单级目录名。";return true;
                }
                string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
                string rootWithSlash=root.EndsWith("\\",StringComparison.Ordinal)?root:root+"\\";
                string privateRoot=Path.Combine(root,"BF2OE"),resources=Path.Combine(privateRoot,"resources"),smoke=Path.Combine(resources,"smoke"),receipts=Path.Combine(smoke,"_receipts");
                string name=modName.ToLowerInvariant()+".zip",archive=Path.Combine(smoke,name),receipt=Path.Combine(receipts,name);
                if(rootWithSlash.Length>379||archive.Length>511||rootWithSlash.Any(c=>c<32||c>126)) {
                    status="烟雾运行时暂不支持非 ASCII 或过长的游戏路径。";return true;
                }
                foreach(string path in new[]{privateRoot,resources,smoke,receipts})
                    if(Directory.Exists(path)&&(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0) {
                        status="烟雾私有资源目录存在重定向，状态未知。";return true;
                    }
                if(Directory.Exists(Path.Combine(smoke,"_pending",modName.ToLowerInvariant()+".pending"))) {
                    status="所选模组有未完成的烟雾资源事务，请重试。";return true;
                }
                bool hasArchive=FilePresent(archive),hasReceipt=FilePresent(receipt);
                foreach(string path in new[]{archive,receipt})
                    if(File.Exists(path)&&(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0) {
                        status="烟雾私有资源文件存在重定向，状态未知。";return true;
                    }
                if(!hasArchive&&!hasReceipt) {
                    if(enabled&&state!=null){
                        if(!SourcesMatch(state,out status))return true;
                        status="已扫描此模组，没有符合条件的全局烟雾模板。";return false;
                    }
                    status=enabled?"尚未准备所选模组的烟雾资源。":"修改器管理的烟雾资源已关闭；手工资源不受控制。";
                    return enabled;
                }
                if(!enabled) {status="仍有修改器管理的烟雾资源待清理。";return true;}
                if(!hasArchive||!hasReceipt||!EqualFiles(archive,receipt)||state==null) {
                    status="烟雾资源与收据缺失、不匹配或无效；请检查后重试。";return true;
                }
                string sourceReason;if(!SourcesMatch(state,out sourceReason)){status=sourceReason;return true;}
                status="烟雾资源已准备；游戏挂载和遮蔽效果待验证。";
                return false;
            } catch(Exception error) {
                if(!(error is IOException||error is InvalidDataException||error is UnauthorizedAccessException||error is ArgumentException||error is NotSupportedException||error is InvalidOperationException))throw;
                status="烟雾资源状态未知："+error.Message;return true;
            }
        }

        internal static void ExtractResource(string resourceName,string destinationRoot,string prefix) {
            using(Stream stream=typeof(SmokeResourceService).Assembly.GetManifestResourceStream(resourceName)) {
                if(stream==null)throw new InvalidDataException("内置烟幕工具或 Python 运行组件缺失："+resourceName);
                using(var archive=new ZipArchive(stream,ZipArchiveMode.Read,false)) {
                    foreach(var entry in archive.Entries) {
                        if(String.IsNullOrEmpty(entry.Name)||!entry.FullName.StartsWith(prefix,StringComparison.Ordinal))continue;
                        string name=entry.FullName.Substring(prefix.Length).Replace('/',Path.DirectorySeparatorChar);
                        if(Path.IsPathRooted(name)||name.IndexOf(':')>=0)throw new InvalidDataException("烟幕工具路径无效。");
                        string destination=Path.GetFullPath(Path.Combine(destinationRoot,name));
                        if(!destination.StartsWith(destinationRoot+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("烟幕工具路径越界。");
                        Directory.CreateDirectory(Path.GetDirectoryName(destination));
                        using(Stream input=entry.Open())using(Stream output=new FileStream(destination,FileMode.CreateNew,FileAccess.Write,FileShare.None))input.CopyTo(output);
                    }
                }
            }
        }

        internal static string Apply(string gameExePath,string modName,string userNamesJson,bool enabled) {
            return ApplyFiltered(gameExePath,modName,userNamesJson,enabled,4000,3000);
        }
        internal static string ApplyFiltered(string gameExePath,string modName,string userNamesJson,bool enabled,int minLifetimeMs,int minAxisMm) {
            InvalidatePendingCache();
            if (String.IsNullOrWhiteSpace(gameExePath) || !File.Exists(gameExePath))
                throw new IOException("请选择有效的 BF2.exe。");
            modName=NormalizeEnabledTarget(enabled,modName);
            if(!SmokeNamesDocument.IsValidModName(modName))throw new ArgumentException("请选择有效的目标模组。");
            // Legacy settings could persist an unsupported name even though
            // the resource writer would reject it. Let users turn that setting
            // off without using the unsupported name as a managed file path.
            if(!enabled&&!ValidRuntimeModName(modName))return "模组“"+modName+"”的目录名不受烟雾运行时支持。本次继续关闭设置，未处理资源文件。";
            string root=Path.GetDirectoryName(Path.GetFullPath(gameExePath));
            if(!enabled&&MissingModDirectory(root,modName))
                return "旧参考模组“"+modName+"”的目录已不存在。关闭设置，保留此前资源缓存。";
            List<string> names=SmokeNamesDocument.Read(userNamesJson);
            string rootWithSlash=root.EndsWith("\\",StringComparison.Ordinal)?root:root+"\\";
            string runtimeZip=Path.Combine(root,"BF2OE","resources","smoke",modName.ToLowerInvariant()+".zip");
            if(rootWithSlash.Length>379||runtimeZip.Length>511||rootWithSlash.Any(c=>c<32||c>126))
                throw new IOException("当前烟雾运行时暂不支持含非 ASCII 字符或过长的游戏安装路径；未准备资源。");
            var needed=new List<string>();
            if(enabled) {
                var installed=InstalledRuntimeMods(root,modName);
                if(installed.Length==0)throw new IOException("没有找到包含客户端和服务端归档配置的模组。");
                foreach(string m in installed){
                    string status;
                    if(PendingFiltered(gameExePath,m,userNamesJson,true,out status,minLifetimeMs,minAxisMm))
                        needed.Add(m);
                }
                if(needed.Count==0)return "已安装模组的烟雾私有资源均为最新。";
            }else{
                string status;
                if(!PendingFiltered(gameExePath,modName,userNamesJson,false,out status,minLifetimeMs,minAxisMm))return status;
            }
            GameProcess.PrepareForModification(gameExePath);
            string privateRoot=Path.Combine(root,"BF2OE");
            string parent=Path.Combine(privateRoot,"SmokeWork");
            foreach(string path in new[]{privateRoot,parent})
                if(Directory.Exists(path)&&(File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0)
                    throw new IOException("烟雾私有工作目录存在重定向，未修改文件："+path);
            Directory.CreateDirectory(parent);
            string work=Path.Combine(parent,Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(work);
            try {
                ExtractResource("SmokeSupport.zip",work,"");
                // Run the matching interpreter from this package. An installed
                // AI service can be incomplete or belong to a different build.
                string runtime=Path.Combine(work,"python");Directory.CreateDirectory(runtime);
                ExtractResource("AIService.runtime.zip",runtime,"runtime/python/");
                string python=Path.Combine(runtime,"python.exe");
                if(!File.Exists(python))throw new IOException("内置 Python 运行组件不可用，无法处理烟幕资源。");
                string request=Path.Combine(work,"request.json"),script=Path.Combine(work,"smoke_service.py");
                if(!File.Exists(script))throw new InvalidDataException("烟幕资源工具入口缺失。");
                var data=new Dictionary<string,object>{{"game_root",root},{"mod",modName},{"names",names},{"enabled",enabled},{"min_lifetime_ms",minLifetimeMs},{"min_axis_mm",minAxisMm}};
                if(enabled)data.Add("mods_to_prepare",needed);
                File.WriteAllText(request,new JavaScriptSerializer().Serialize(data),new UTF8Encoding(false));
                const string bootstrap="import runpy,sys;sys.path.insert(0,sys.argv[1]);sys.argv=sys.argv[2:];runpy.run_path(sys.argv[0],run_name='__main__')";
                var start=new ProcessStartInfo(python,"-X utf8 -I -B -c "+Quote(bootstrap)+" "+Quote(work)+" "+Quote(script)+" "+Quote(request)+" "+Quote(work)) {
                    WorkingDirectory=work, UseShellExecute=false, CreateNoWindow=true,
                    RedirectStandardOutput=true,RedirectStandardError=true,
                    StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8
                };
                using(var process=Process.Start(start)) {
                    var errors=new StringBuilder();
                    process.ErrorDataReceived+=(sender,line)=>{if(line.Data!=null)errors.AppendLine(line.Data);};
                    process.BeginErrorReadLine();
                    string stdout=process.StandardOutput.ReadToEnd();
                    process.WaitForExit();
                    string stderr=errors.ToString();
                    if(process.ExitCode!=0)throw new IOException((enabled?"烟幕私有资源未准备成功：":"烟幕私有资源未清理成功，旧文件可能仍保留；请检查状态后重试：")+(String.IsNullOrWhiteSpace(stderr)?stdout:stderr).Trim());
                    return String.IsNullOrWhiteSpace(stdout)?"烟幕资源未产生更改。":stdout.Trim();
                }
            } finally {
                InvalidatePendingCache();
                try { if(Directory.Exists(work))Directory.Delete(work,true); }
                catch(IOException) {} catch(UnauthorizedAccessException) {}
                try { if(Directory.Exists(parent)&&Directory.GetFileSystemEntries(parent).Length==0)Directory.Delete(parent); }
                catch(IOException) {} catch(UnauthorizedAccessException) {}
            }
        }
    }
}
