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

  // Match by slot and exact previous content so edited poses and extra variants survive.
  static readonly Dictionary<string,string[]> PreviousGestureHashes=new Dictionary<string,string[]>(StringComparer.Ordinal){
    {"gestures/backup1.baf",new[]{"3cbfd58cf6aefe94b17fc5d1c49575eaad7814f8aedf7aed8bc7d6259b197adc","9526c2821389b631f004200921f6d031d2ee6eedad2a4edc58321acace2126a9","df1a3f304ec3a9a87d7a3bac9e716c1e9c8b5738ccf768ff80565a862a416c11"}},
    {"gestures/backup2.baf",new[]{"dc29b52cce0a1b4c5e5f222e97c989bb49be6fda35a0726e016bb6ccdb11a832","7400df29f31eab66dd3d34f7edc8a2d880e39988072975415c2c918149314088","5aff39f9a224ae1fa43d770344d73e0b044a1c627e1b99cd028604943d1b223f"}},
    {"gestures/medic1.baf",new[]{"889de31e71dfe7c8a68ec153a4bf20598644f426158891745eede4e708b3119f","f471b14bd146959567251890285c76d1700e93d4dd4af0e6b064e13530e2f807","0e5e6fdc101eb43a1c6c0c59a643ab1d0a8c95c8d99485c68a573c6df484f8a8"}},
    {"gestures/medic2.baf",new[]{"929bcc7d010c05f7429a210ef1fb4241bb4c1b362009e3c6020c5b848d48ba79","2400130a6d11949803877ea54a6844a17bcf8441ccf3a369fd81e2b929881bdb"}},
    {"gestures/need_ammo1.baf",new[]{"dc9a38df80aafa7905659b13a66d391a9ca0f116bdfe201810148185991a45a1","514d6ebfa57df8a8c842e7b7f08587c76c516c86cfa229f11ac5f1bf1956e371","e5046e185c8330e5c8d555819f45b748c65cad9dead230fd3eb44245be8642cb"}},
    {"gestures/need_ammo2.baf",new[]{"3d06111a2d02a8fda7155e71560a737a7f4f788d7e4d9e5cdc03bf561e77bcc5","5a533435cf4814d5a6d7e96c42172daa2274f57f241be60b79655284b64a5128","93c0fba85decb93751cafffa036cac62ec528b345fcaf7450c48f4f1b3ce36e1"}},
    {"gestures/negative1.baf",new[]{"06a81041d91205d826aaec3b6708192051a19d4c3bbc18efec8c51e446a95616","7e58894e0c4a1d248a15939717f682a3e2f063b89f2b35096dc8d9fd7609cc34","8066c709c7764d7d2cb04cfc4d9689922d05863dd2161ba41e58cb98d03ceeed"}},
    {"gestures/negative2.baf",new[]{"5654df24fa93c90c09934e2aad86b73758cf62de9f75b6726df4de512884e0d5","8be4aee07d5daf537dadcf34d255da7b71564518cd0e71e7cabded238fa9fc4d","c0b259718e3c8a4fc560eca43b760f7ff86c63c86396c6e947431a0385023d26"}},
    {"gestures/PLAYER_CONFIRM_sorry1.baf",new[]{"9b35a858a3cb57072ced954bdf246efd38bf7d61e1101a20b2ff9e064ce15f08","4ba4fbb6ba44f1ad051c057ca2d9ada0f47d2cef65799bae8112ad50eecc7762","d0c45e6c9b23957efafd37f912d9617fef5bbda9ee47a4c62f5f972fbaab9bba"}},
    {"gestures/PLAYER_CONFIRM_sorry2.baf",new[]{"47c474e6ebeac87cea303a913f0741966480ecff4c47dd052cb08f6c4f794fb6","3a6fb875ca78bdb63762802f89dcfca4d8425fd00d966f37ac02b1c5537f5475","03d162f54d4fcb977c70b6a6d29a72d6b58e43f5fc163d4c5d3ec6dcf752f729"}},
    {"gestures/PLAYER_CONFIRM_thankyou1.baf",new[]{"1baecbe8082f44a5f0bc3689f452a9cb9d3956a08f03fd534437387767a14ed7","d6dd783d869069a3963ff91df610096dbb9e2e9e0791e1313b730dd8f27c7515"}},
    {"gestures/PLAYER_CONFIRM_thankyou2.baf",new[]{"fa50ea9e2185c39813d76997a677955bb17d2c7f7fee6adbf25178d6ca5ef1bf","3cd4c193fc7023c72517e903cda3f1a3be2c76535da2eaa4599162257b667215"}},
    {"gestures/PLAYER_TACTICS_followme1.baf",new[]{"2faa6b1ff1735a139e319a46ee9efcef926d3f96d7601f80a4face669ced8d8f","e04088d3b0b89f3136575a39f605101908de5dd4e1e0aef6fb36de0c0b7841e6","91aa4115ce7bdde0db8e2688455bb3670c2d9b023c888b4a7ffbcb4c7932dffe"}},
    {"gestures/PLAYER_TACTICS_followme2.baf",new[]{"2baf85b1d0150a31bbe6fe46250588e3fa7e3193dd1e63497be1e5fbc4f6ea5c","ceefec89c4575abf320a1b434b5cd38e7d2a6e9f4e9778e7d63196305d3af7eb","87ff711bab3d589e8e49293b39786f202be32db7da548abf21ff0f3db6c130dd"}},
    {"gestures/PLAYER_TACTICS_gogogo1.baf",new[]{"1c7a5fc60031a626a1ffdee486ac1cdc951396982116643ee65105e5672669e4","941a3a82221ef4722ab464b7f25f8f6558f29230b00d8882d393c3c75a09b6ce","60fd27750cb62ed86f7dba0b0a42eeb42f98a2ad687e51552e1ce1d08c1849b2"}},
    {"gestures/PLAYER_TACTICS_gogogo2.baf",new[]{"15230199adc9beac067e9d387a087803270b775d56a81b5c6a7f196e1ab3dae6","f219b011c4b5a6a3418a946bf797d19018f38d7565696fb264b423bda6a6aed0","5795cf7ecaaba69511be8265ee07361b8e3739fca880b98aad0ff4f036b62a55"}},
    {"gestures/req_pickup1.baf",new[]{"8701d8f56f5ca4f52b3c45eef7ab223093464a09cfe83cd23e0e859009f938e4","425cd012ed78ef66baac83f4d79a607abaa6b19cf6abb2654367d63f905c5386","040e5223f95a80bf4d223a547c24ce69f967569880c7b1e53158c6d423b0d9f1"}},
    {"gestures/req_pickup2.baf",new[]{"c9ed34464beb4e55fdd470b6f126f085eafe58bdc6ab83da5539245eb216b823","72a894988fb910f5f634208525a32c5242d926cba907b6849d56d88dae8088d7"}},
    {"gestures/roger_that1.baf",new[]{"f475f1363a222fa0cf50a57c5c1acf971f531543154b29e5a02c5c9bc8bb6cf2","a40070b3c79092ff3dbf2a34d627597f6250dbec84a81086a1d6225d9764266b","ccc844c576710b72f1920835bd97d2c9e080af29d5c16eef166cc6704cceefef"}},
    {"gestures/roger_that2.baf",new[]{"b2fbfe00fa9bc5f1debd8d8dda31c63b24ef945528fdbd6dea0df3c445da432f","0c304485d04940005ab17c7c6aaae2578c18dfaeb9e82758103c233bdcb73f14","cb93caee9b8adc464066cb627cc342633d89a7f756d6d814ab9996ca1c2ec37b"}},
    {"gestures/spotted1.baf",new[]{"f700b0b2abd3930a216f346f6c75cef04d6d57172cae10689938c5b2c0473fc4","acc8227e96b2c81b0d13d90bf0a809fa0151939be38b9bb639a1a1ebae31ed47","1a9028a1b582faae791ba6f2d0fb8477257f251d3e563278be39035196888f58"}},
    {"gestures/spotted2.baf",new[]{"644acf9dc0dba77628ae28088621e78bbcdb1671ff02968ac8f5df7a42ef8ddb","a666129abdae95af81d60daa91e6c829db951f25e6fcafe0169555b1750e4c19","f8b2883e1784d931fec10027e9a0f6ae80245954fde522b2546b2575e11b25b5"}},
    {"gestures/spotted3.baf",new[]{"8bdc3e99bce0909817deef2711a4b43e4859cc0299eff5f51d8df00d8f746c22","ca82313fb13048c195ee0b86d3a262246cce7295f22710abe0645de93e8e6bf1"}}
  };

  static bool IsPreviousDefault(string name,byte[] data){
   string[] hashes;
   return PreviousGestureHashes.TryGetValue(name,out hashes)&&hashes.Contains(PatchEngine.Hash(data));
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
        if(!different||!IsPreviousDefault(group.Key,data))pack.Gestures.Add(group.Key,data);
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
