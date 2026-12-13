using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace BF2Patcher {
 internal static class AiServiceResources {
  internal const string Root="BF2OE/AIService";
  const string ManifestName="PRODUCT_RUNTIME_MANIFEST.json";
  const int MemberLimit=256*1024*1024;
  internal const string ManifestPath=Root+"/"+ManifestName;
  static readonly object gate=new object();
  static EmbeddedCatalog cached;
  static readonly JavaScriptSerializer json=new JavaScriptSerializer{MaxJsonLength=8*1024*1024};

  sealed class Row { internal string Path,SHA256; internal long Bytes; }
  sealed class EmbeddedCatalog {
   internal readonly byte[] Archive,Manifest;
   internal readonly Dictionary<string,Row> Rows;
   internal EmbeddedCatalog(byte[] archive,byte[] manifest,Dictionary<string,Row> rows){
    Archive=archive;Manifest=manifest;Rows=rows;
   }
  }
  static string Hash(byte[] bytes){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(bytes)).Replace("-","").ToLowerInvariant();}
  static byte[] ReadBounded(Stream stream,long maximum){
   using(var output=new MemoryStream()){
    byte[] buffer=new byte[65536];int read;long total=0;
    while((read=stream.Read(buffer,0,buffer.Length))!=0){total+=read;if(total>maximum)throw new InvalidDataException("AIService archive entry exceeds its size limit");output.Write(buffer,0,read);}
    return output.ToArray();
   }
  }
  static string SafeRelative(string value){
   if(String.IsNullOrEmpty(value)||value.Length>512||value[0]=='/'||value.IndexOf('\\')>=0||value.IndexOf(':')>=0)
    throw new InvalidDataException("Unsafe AIService manifest path");
   string[] pieces=value.Split('/');
   if(pieces.Any(x=>String.IsNullOrEmpty(x)||x=="."||x==".."))throw new InvalidDataException("Unsafe AIService manifest path");
   return String.Join("/",pieces);
  }
  static Row[] ParseRows(byte[] manifest){
   if(manifest==null||manifest.Length==0||manifest.Length>8*1024*1024)throw new InvalidDataException("AIService manifest size is invalid");
   var rootValue=json.Deserialize<Dictionary<string,object>>(Encoding.UTF8.GetString(manifest));
   if(rootValue==null||Convert.ToString(rootValue["schema"],CultureInfo.InvariantCulture)!="BF2OE_CANCELRACE_PRODUCT_RUNTIME_V1")throw new InvalidDataException("AIService manifest ABI mismatch");
   object raw;if(!rootValue.TryGetValue("files",out raw))throw new InvalidDataException("AIService manifest file list missing");
   var values=raw as IEnumerable;if(values==null||raw is string||raw is IDictionary)throw new InvalidDataException("AIService manifest file list invalid");
   var rows=new List<Row>();var names=new HashSet<string>(StringComparer.OrdinalIgnoreCase);long total=0;
   foreach(object item in values){
    var row=item as Dictionary<string,object>;if(row==null)throw new InvalidDataException("AIService manifest row invalid");
    string path=SafeRelative(Convert.ToString(row["path"],CultureInfo.InvariantCulture));
    string hash=Convert.ToString(row["sha256"],CultureInfo.InvariantCulture).ToLowerInvariant();
    long bytes=Convert.ToInt64(row["bytes"],CultureInfo.InvariantCulture);
    if(bytes<0||bytes>256L*1024*1024||hash.Length!=64||hash.Any(c=>!Uri.IsHexDigit(c))||!names.Add(path))throw new InvalidDataException("AIService manifest row identity invalid: "+path);
    total+=bytes;if(total>1024L*1024*1024)throw new InvalidDataException("AIService manifest total size exceeds limit");
    rows.Add(new Row{Path=path,SHA256=hash,Bytes=bytes});
   }
   if(rows.Count==0||rows.Count>20000)throw new InvalidDataException("AIService manifest file count is invalid");
   return rows.ToArray();
  }
  static EmbeddedCatalog CurrentCatalog(){
   lock(gate){return cached??(cached=ReadCatalog());}
  }
  static EmbeddedCatalog ReadCatalog(){
   byte[] archive;
   using(var resource=typeof(AiServiceResources).Assembly.GetManifestResourceStream("AIService.runtime.zip")){
    if(resource==null||resource.Length!=AiServiceInfo.ArchiveBytes)throw new InvalidDataException("Embedded AIService archive length mismatch");
    archive=ReadBounded(resource,AiServiceInfo.ArchiveBytes);
   }
   if(Hash(archive)!=AiServiceInfo.ArchiveSHA256)throw new InvalidDataException("Embedded AIService archive SHA256 mismatch");
   using(var input=new MemoryStream(archive,false))using(var zip=new ZipArchive(input,ZipArchiveMode.Read,false)){
    var entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);
    foreach(var entry in zip.Entries){
     if(String.IsNullOrEmpty(entry.Name))continue;
     string name=SafeRelative(entry.FullName);
     if(entry.Length>256L*1024*1024||entries.ContainsKey(name))throw new InvalidDataException("Duplicate or oversized AIService archive entry: "+name);
     entries.Add(name,entry);
    }
    ZipArchiveEntry manifestEntry;
    if(!entries.TryGetValue(ManifestName,out manifestEntry))throw new InvalidDataException("Embedded AIService manifest is missing");
    byte[] manifest;
    using(var stream=manifestEntry.Open())manifest=ReadBounded(stream,8*1024*1024);
    if(Hash(manifest)!=AiServiceInfo.ManifestSHA256)throw new InvalidDataException("Embedded AIService manifest identity mismatch");
    Row[] rows=ParseRows(manifest);
    if(entries.Count!=rows.Length+1)throw new InvalidDataException("AIService archive does not exactly match its manifest");
    var identities=new Dictionary<string,Row>(StringComparer.OrdinalIgnoreCase);
    foreach(var row in rows){
     ZipArchiveEntry entry;
     if(String.Equals(row.Path,ManifestName,StringComparison.OrdinalIgnoreCase)||!entries.TryGetValue(row.Path,out entry)||entry.Length!=row.Bytes)
      throw new InvalidDataException("AIService embedded file identity mismatch: "+row.Path);
     identities.Add(Root+"/"+row.Path,new Row{Path=entry.FullName,Bytes=row.Bytes,SHA256=row.SHA256});
    }
    identities.Add(ManifestPath,new Row{Path=manifestEntry.FullName,Bytes=manifest.Length,SHA256=AiServiceInfo.ManifestSHA256});
    if(!new HashSet<string>(Paths,StringComparer.OrdinalIgnoreCase).SetEquals(identities.Keys))
     throw new InvalidDataException("Generated AIService path list differs from manifest");
    return new EmbeddedCatalog(archive,manifest,identities);
   }
  }
  // The generator includes the runtime manifest alongside the members.
  internal static string[] Paths { get { return AiServiceInfo.Paths; } }
  internal static bool IsManagedPath(string path){return path!=null&&path.StartsWith(Root+"/",StringComparison.OrdinalIgnoreCase);}
  // The installed manifest is only a list of obsolete members to retire.
  // Its old hashes or schema must not prevent replacing current managed outputs.
  static IEnumerable<string> ExistingPaths(InstallationBinding binding,byte[] content){
   var result=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
   if(content==null||content.Length>8*1024*1024)return result;
   Dictionary<string,object> manifest;
   try{
    using(var stream=new MemoryStream(content,false))
    using(var reader=new StreamReader(stream,Encoding.UTF8))manifest=json.Deserialize<Dictionary<string,object>>(reader.ReadToEnd());
   }catch(ArgumentException){return result;}catch(InvalidOperationException){return result;}
   object raw;var rows=manifest!=null&&manifest.TryGetValue("files",out raw)?raw as IEnumerable:null;
   if(rows==null)return result;
   foreach(object item in rows){
    var row=item as Dictionary<string,object>;object value;
    if(row==null||!row.TryGetValue("path",out value)||!(value is string))continue;
    try{string relative=Root+"/"+SafeRelative((string)value);WindowsFileOps.ValidateRelativeSyntax(binding,relative);result.Add(relative);}
    catch(IOException){continue;}catch(ArgumentException){continue;}
   }
   return result;
  }
  static IEnumerable<string> TrackedPaths(InstallationBinding binding,byte[] manifest){return Paths.Concat(ExistingPaths(binding,manifest)).Distinct(StringComparer.OrdinalIgnoreCase);}
  internal static FileSnapshot ReadMember(string path,out byte[] bytes){
   HostOperationTiming.Count("ai-service-member-probes",1);
   HostOperationTiming.Count("ai-service-content-probes",1);
   var snapshot=WindowsFileOps.Read(path,MemberLimit,out bytes);
   if(snapshot.Exists)HostOperationTiming.Count("ai-service-content-bytes",bytes.LongLength);
   return snapshot;
  }
  internal static void RequireUnchangedMember(string path,FileSnapshot expected,bool verifyContent){
   if(verifyContent){
    byte[] bytes;
    WindowsFileOps.RequireSnapshot(path,expected,ReadMember(path,out bytes),true);
   }else{
    HostOperationTiming.Count("ai-service-member-probes",1);
    HostOperationTiming.Count("ai-service-metadata-probes",1);
    WindowsFileOps.RequireMetadataMatch(path,expected,MemberLimit);
   }
  }
  static FileIdentity ReadRoot(InstallationBinding binding){
   HostOperationTiming.Count("ai-service-directory-probes",1);
   return WindowsFileOps.ObserveDirectory(binding,Root);
  }
  internal static string[] ObservePaths(TargetSnapshot snapshot){
   try{
    snapshot.AiServiceRootIdentity=ReadRoot(snapshot.Binding);
    snapshot.AiServiceRootObserved=true;
    if(snapshot.AiServiceRootIdentity==null)return new string[0];
    byte[] manifest;
    snapshot.Companions[ManifestPath]=ReadMember(WindowsFileOps.ValidateRelative(snapshot.Binding,ManifestPath,true),out manifest);
    return TrackedPaths(snapshot.Binding,manifest).Where(path=>!String.Equals(path,ManifestPath,StringComparison.OrdinalIgnoreCase)).ToArray();
   }catch(Exception e){
    if(!(e is IOException)&&!(e is UnauthorizedAccessException)&&!(e is System.ComponentModel.Win32Exception))throw;
    snapshot.ObservationErrors[Root]=e.Message;
    return new string[0];
   }
  }
  internal static void RequireObservedRoot(TargetSnapshot snapshot){
   string error;
   if(snapshot.ObservationErrors.TryGetValue(Root,out error))throw new IOException("无法核对 AI 异步资源目录："+error);
   if(!snapshot.AiServiceRootObserved)throw new IOException("AI 异步资源目录快照缺失，请重新读取。");
   var expected=snapshot.AiServiceRootIdentity;var observed=ReadRoot(snapshot.Binding);
   if(expected==null?observed!=null:!expected.Same(observed))
    throw new IOException("AI 异步资源目录在预览后已改变，请重新读取。");
  }
  static bool Matches(FileSnapshot current,Row desired){
   return current.Exists&&current.Length==desired.Bytes&&String.Equals(current.SHA256,desired.SHA256,StringComparison.OrdinalIgnoreCase);
  }
  internal static List<ParticipantRequest> Plan(InstallationBinding binding,bool enabled,TargetSnapshot snapshot=null){
   var result=new List<ParticipantRequest>();
   if(snapshot!=null){
    RequireObservedRoot(snapshot);
    foreach(var error in snapshot.ObservationErrors.Where(pair=>IsManagedPath(pair.Key)))
     throw new IOException("无法核对 AI 异步资源："+error.Key+"。"+error.Value);
   }
   bool absent=(snapshot==null?ReadRoot(binding):snapshot.AiServiceRootIdentity)==null;
   if(absent&&!enabled)return result;
   var catalog=enabled?CurrentCatalog():null;
   FileSnapshot installedManifest=null;
   IEnumerable<string> paths;
   if(absent)paths=Paths;
   else if(snapshot!=null)paths=snapshot.Companions.Keys.Where(IsManagedPath);
   else{
    byte[] manifest;
    installedManifest=ReadMember(WindowsFileOps.ValidateRelative(binding,ManifestPath,true),out manifest);
    paths=TrackedPaths(binding,manifest);
   }
   ZipArchive zip=null;
   try{
    foreach(string relative in paths.OrderBy(x=>x,StringComparer.OrdinalIgnoreCase)){
     FileSnapshot before;
     if(absent)before=new FileSnapshot{Exists=false};
     else if(snapshot!=null){
      before=snapshot.Companions[relative];
      HostOperationTiming.Count("ai-service-planning-snapshot-reuses",1);
     }else if(String.Equals(relative,ManifestPath,StringComparison.OrdinalIgnoreCase))before=installedManifest;
     else{
      byte[] bytes;
      before=ReadMember(WindowsFileOps.ValidateRelative(binding,relative,true),out bytes);
     }
     Row desired;
     if(catalog==null||!catalog.Rows.TryGetValue(relative,out desired)){
      if(before.Exists)result.Add(new ParticipantRequest("resource",relative,before,null));
      continue;
     }
     if(Matches(before,desired))continue;
     byte[] next=catalog.Manifest;
     if(!String.Equals(relative,ManifestPath,StringComparison.OrdinalIgnoreCase)){
      if(zip==null)zip=new ZipArchive(new MemoryStream(catalog.Archive,false),ZipArchiveMode.Read,false);
      using(var stream=zip.GetEntry(desired.Path).Open())next=ReadBounded(stream,desired.Bytes);
      if(next.LongLength!=desired.Bytes||Hash(next)!=desired.SHA256)throw new InvalidDataException("AIService embedded file identity mismatch: "+relative);
     }
     result.Add(new ParticipantRequest("resource",relative,before,next));
    }
   }finally{
    if(zip!=null)zip.Dispose();
   }
   return result;
  }
  internal static bool Pending(TargetSnapshot snapshot,bool enabled){
   if(snapshot==null)return false;
   if(!snapshot.AiServiceRootObserved||snapshot.ObservationErrors.Keys.Any(path=>path==Root||IsManagedPath(path)))return true;
   if(snapshot.AiServiceRootIdentity==null)return enabled;
   var catalog=enabled?CurrentCatalog():null;
   foreach(var pair in snapshot.Companions.Where(p=>IsManagedPath(p.Key))){
    Row expected;
    if(catalog!=null&&catalog.Rows.TryGetValue(pair.Key,out expected)){
     if(!Matches(pair.Value,expected))return true;
    }else if(pair.Value.Exists)return true;
   }
   return catalog!=null&&catalog.Rows.Keys.Any(path=>!snapshot.Companions.ContainsKey(path));
  }
 }
}
