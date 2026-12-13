using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;

namespace BF2Patcher {
 internal static class GestureResourcePack {
  const int MaxGestureBytes=80000;
  static readonly Lazy<Dictionary<string,byte[]>> DefaultEntries=
   new Lazy<Dictionary<string,byte[]>>(ReadDefaults);
  static readonly Lazy<HashSet<string>> GestureSlots=new Lazy<HashSet<string>>(()=>
   new HashSet<string>(DefaultEntries.Value.Keys
    .Where(name=>name.StartsWith("gestures/",StringComparison.Ordinal)&&name.EndsWith("1.baf",StringComparison.Ordinal))
    .SelectMany(name=>Enumerable.Range(1,9).Select(slot=>name.Substring(0,name.Length-5)+slot+".baf")),StringComparer.Ordinal));

  sealed class ObservedPack {
   internal readonly Dictionary<string,byte[]> Gestures=new Dictionary<string,byte[]>(StringComparer.Ordinal);
   internal bool Current,Unmerged;
  }

  static Dictionary<string,byte[]> ReadDefaults(){
   using(var stream=new MemoryStream(ResourcePackService.ReadEmbedded(),false))
   using(var zip=new ZipArchive(stream,ZipArchiveMode.Read))
    return zip.Entries.ToDictionary(entry=>entry.FullName,entry=>ReadEntry(entry,(int)entry.Length),StringComparer.Ordinal);
  }

  static byte[] ReadEntry(ZipArchiveEntry entry,int expected){
   var bytes=new byte[expected];
   using(var input=entry.Open()){
    for(int at=0;at<bytes.Length;){
     int read=input.Read(bytes,at,bytes.Length-at);
     if(read==0)throw new InvalidDataException("资源包条目截断："+entry.FullName);
     at+=read;
    }
    if(input.ReadByte()!=-1)throw new InvalidDataException("资源包条目长度不符："+entry.FullName);
   }
   return bytes;
  }

  // Keep the BAF4 format bounds aligned with GestureBafSource.h. Pose
  // evaluation remains the engine's job when it reads the resulting ZIP.
  static bool ValidGesture(byte[] data){
   int tracks=BitConverter.ToUInt16(data,4),header=6+tracks*2;
   if(tracks<1||tracks>128||header+5>data.Length)return false;
   var ids=new HashSet<int>();
   for(int i=0;i<tracks;i++)if(!ids.Add(BitConverter.ToUInt16(data,6+i*2)))return false;
   if(!ids.Any(id=>id>=2&&id<=27))return false;
   uint frames=BitConverter.ToUInt32(data,header);
   if(frames<1||frames>1024||data[header+4]<1||data[header+4]>15)return false;
   int cursor=header+5;
   for(int track=0;track<tracks;track++){
    if(cursor>data.Length-2)return false;
    int declared=BitConverter.ToUInt16(data,cursor),total=0;cursor+=2;
    for(int component=0;component<7;component++){
     if(cursor>data.Length-2)return false;
     int words=BitConverter.ToUInt16(data,cursor);cursor+=2;
     if(words<1||words>4096||words>(data.Length-cursor)/2)return false;
     total+=words;
     int end=cursor+words*2,covered=0;
     while(cursor<end){
      int head=data[cursor],run=head&127,skip=data[cursor+1];
      if(run==0||skip!=((head&128)!=0?2:run+1)||skip>(end-cursor)/2)return false;
      covered+=run;cursor+=skip*2;
     }
     if(covered!=frames)return false;
    }
    if(total!=declared)return false;
   }
   return cursor==data.Length;
  }

  // Only the two superseded bundled spot poses are upgraded. A custom pose
  // at either filename is carried forward like any other valid gesture.
  static bool IsSupersededSpotPose(string name,byte[] data){
   if(name=="gestures/spotted1.baf"&&data.Length==2281)
    return PatchEngine.Hash(data)=="1a9028a1b582faae791ba6f2d0fb8477257f251d3e563278be39035196888f58";
   if(name=="gestures/spotted2.baf"&&data.Length==2063)
    return PatchEngine.Hash(data)=="f8b2883e1784d931fec10027e9a0f6ae80245954fde522b2546b2575e11b25b5";
   return false;
  }

  static ObservedPack Observe(byte[] bytes){
   var pack=new ObservedPack();
   if(bytes==null)return pack;
   var defaults=DefaultEntries.Value;
   try{
    using(var stream=new MemoryStream(bytes,false))
    using(var zip=new ZipArchive(stream,ZipArchiveMode.Read)){
     var entries=zip.Entries.ToLookup(entry=>entry.FullName,StringComparer.Ordinal);
     foreach(var group in entries.Where(group=>GestureSlots.Value.Contains(group.Key))){
      byte[] standard;defaults.TryGetValue(group.Key,out standard);
      bool unique=group.Count()==1;
      foreach(var entry in group){
       if(entry.Length<63||entry.Length>MaxGestureBytes){pack.Unmerged=true;continue;}
       byte[] data;
       try{data=ReadEntry(entry,(int)entry.Length);}
       catch(InvalidDataException){pack.Unmerged=true;continue;}
       bool different=standard==null||!standard.SequenceEqual(data);
       if(unique&&BitConverter.ToUInt32(data,0)==4&&ValidGesture(data)){
        if(!IsSupersededSpotPose(group.Key,data))pack.Gestures.Add(group.Key,data);
       }
       else if(different)pack.Unmerged=true;
      }
     }
     if(pack.Unmerged)return pack;
     foreach(var item in defaults){
      if(GestureSlots.Value.Contains(item.Key)){
       if(!pack.Gestures.ContainsKey(item.Key))return pack;
      }else{
       var matches=entries[item.Key];
       if(matches.Count()!=1)return pack;
       var entry=matches.First();
       if(entry.Length!=item.Value.Length||!item.Value.SequenceEqual(ReadEntry(entry,item.Value.Length)))return pack;
      }
     }
     pack.Current=true;
    }
   }catch(InvalidDataException){
    // Already read valid entries can still move into a working current archive.
   }
   return pack;
  }

  internal static bool IsCurrent(FileSnapshot file,byte[] bytes){
   return file.Exists&&(file.SHA256==ResourcePackInfo.SHA256||Observe(bytes).Current);
  }

  static bool IsCustom(string name,byte[] data){
   byte[] standard;
   return !DefaultEntries.Value.TryGetValue(name,out standard)||!data.SequenceEqual(standard);
  }

  static byte[] Build(IDictionary<string,byte[]> gestures){
   if(!gestures.Any(item=>IsCustom(item.Key,item.Value)))return ResourcePackService.ReadEmbedded();
   var entries=new Dictionary<string,byte[]>(DefaultEntries.Value,StringComparer.Ordinal);
   foreach(var item in gestures)entries[item.Key]=item.Value;
   using(var stream=new MemoryStream()){
    using(var zip=new ZipArchive(stream,ZipArchiveMode.Create,true))
     foreach(var item in entries.OrderBy(item=>item.Key,StringComparer.Ordinal)){
      var entry=zip.CreateEntry(item.Key,CompressionLevel.Optimal);
      entry.LastWriteTime=new DateTimeOffset(1980,1,1,0,0,0,TimeSpan.Zero);
      using(var output=entry.Open())output.Write(item.Value,0,item.Value.Length);
     }
    return stream.ToArray();
   }
  }

  internal static void Plan(InstallationBinding binding,List<ParticipantRequest> requests,bool needed,List<string> overwrite){
   string path=ResourcePlanner.ResourcePack;
   byte[] installed;
   var before=WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,path,true),256*1024*1024,out installed);
   if(needed&&before.Exists&&before.SHA256==ResourcePackInfo.SHA256)return;

   var current=Observe(installed);
   if(needed){
    if(!current.Current)requests.Add(new ParticipantRequest("resource",path,before,Build(current.Gestures)));
    if(current.Unmerged&&overwrite!=null)overwrite.Add(path);
   }else{
    if(before.Exists)requests.Add(new ParticipantRequest("resource",path,before,null));
    if(overwrite!=null&&(current.Unmerged||current.Gestures.Any(item=>IsCustom(item.Key,item.Value))))overwrite.Add(path);
   }
  }
 }
}
