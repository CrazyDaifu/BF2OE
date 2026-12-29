using System;using System.IO;using System.Linq;using System.Collections.Generic;
namespace BF2Patcher {
 internal static class ResourcePackService {
  internal static byte[] ReadEmbedded(){return EmbeddedExternalPack.Read("BF2OE.resources.zip",ResourcePackInfo.SHA256,ResourcePackInfo.Length);}
 }
 internal static class EmbeddedExternalPack {
  internal static byte[] Read(string name,string hash,int length){using(var stream=typeof(EmbeddedExternalPack).Assembly.GetManifestResourceStream(name)){if(stream==null||stream.Length!=length)throw new InvalidDataException("内置资源包长度无效："+name);using(var m=new MemoryStream()){stream.CopyTo(m);var bytes=m.ToArray();if(!String.Equals(PatchEngine.Hash(bytes),hash,StringComparison.OrdinalIgnoreCase))throw new InvalidDataException("内置资源包身份不符："+name);return bytes;}}}
 }
 internal static class ResourcePlanner {
  internal const string ResourcePack="BF2OE/resources/BF2OE.resources.zip",MenuPack="BF2OE/resources/BF2OEMenu.zip",CustomKitPack="BF2OE/resources/BF2OE.CustomKit.Experimental.zip",LensMvpDll="BF2OE/bin/BF2OE.LensMVP.dll",AiEnhancementDll="BF2OE/bin/AIDLL.dll",AiAsyncDll="BF2OE/bin/ai-async/AIDLL.dll";
  const string EmbeddedLensMvp="BF2OE.LensMVP.dll",EmbeddedCustomKit="BF2OE.CustomKit.Experimental.zip",EmbeddedMenuPack="BF2OEMenu.zip";
  internal const string CustomKitPackSHA256="272e8b2f943e3cea38c4851bd9fced961a06e2e0700e142c8381868a011d266f";
  internal static readonly string[] TrackedResourcePaths=new[]{HudBackendResources.Dll,HudBackendResources.Loader,ResourcePack,MenuPack,CustomKitPack,LensMvpDll,AiEnhancementDll,AiAsyncDll}.Concat(AudioEnhancementComponents.Paths).Concat(new[]{AudioEnhancementComponents.ReceiptPath}).ToArray();
  internal static IEnumerable<string> TrackedPaths(TargetSnapshot snapshot){return TrackedResourcePaths.Concat(AiServiceResources.ObservePaths(snapshot));}
  internal static bool IsManagedResourcePath(string path){return TrackedResourcePaths.Contains(path,StringComparer.OrdinalIgnoreCase)||AiServiceResources.IsManagedPath(path);}
  sealed class PreparedCustomKit {
   internal readonly string Editor,Unlock,SHA256;internal readonly int OffsetX,OffsetY;internal readonly byte[] Bytes;
   internal PreparedCustomKit(Settings settings){Editor=settings.CustomKitEditorDocument;Unlock=settings.CustomKitUnlockRules;OffsetX=settings.CustomKitPanelOffsetX;OffsetY=settings.CustomKitPanelOffsetY;Bytes=CustomKitEditorPack.Prepare(ReadCustomKitBase(),settings);SHA256=PatchEngine.Hash(Bytes);}
   internal bool Matches(Settings settings){return Editor==settings.CustomKitEditorDocument&&Unlock==settings.CustomKitUnlockRules&&OffsetX==settings.CustomKitPanelOffsetX&&OffsetY==settings.CustomKitPanelOffsetY;}
  }
  static readonly object customKitPreparationLock=new object();static PreparedCustomKit preparedCustomKit;
  // Target observation and Apply can share the same prepared package. Its inputs
  // are the two documents and panel offsets against this host's embedded base.
  static PreparedCustomKit PrepareCustomKit(Settings settings){
   lock(customKitPreparationLock){
    if(preparedCustomKit==null||!preparedCustomKit.Matches(settings)){
     HostOperationTiming.Count("custom-kit-pack-builds",1);
     using(HostOperationTiming.Measure("custom-kit-pack-build"))preparedCustomKit=new PreparedCustomKit(settings);
    }
    return preparedCustomKit;
   }
  }
  internal static List<ParticipantRequest> Plan(InstallationBinding binding,Settings after,bool repairAudio=false,TargetSnapshot snapshot=null,List<string> overwrite=null){
   AudioEnhancementReadiness.RequireForApply(after);
   var audio=snapshot==null?null:snapshot.Audio;
   var result=PlanAudioEnhancement(audio??AudioEnhancementCompatibility.Capture(binding),after.AudioEnhancementEnabled,repairAudio);
   PlanAiEnhancement(result,binding,after);
   result.AddRange(AiServiceResources.Plan(binding,after.AiServiceRequired,snapshot));
   PlanManagedFile(result,binding,LensMvpDll,after.LensComponentRequired?EmbeddedExternalPack.Read(EmbeddedLensMvp,LensMvpComponentInfo.SHA256,LensMvpComponentInfo.Length):null);
   bool pack=ResourceRequirements.PackRequired(after),kit=after.CustomKitEnabled;
   GestureResourcePack.Plan(binding,result,pack,overwrite);
   // F-00 fixed behavior: always deploy the reviewed mainMenu.swf overlay.
   PlanManagedFile(result,binding,MenuPack,EmbeddedExternalPack.Read(EmbeddedMenuPack,MenuPackInfo.SHA256,MenuPackInfo.Length));
   PlanManagedFile(result,binding,CustomKitPack,kit?DesiredCustomKitPack(after):null);
   result.AddRange(HudBackendResources.Plan(binding,after.HudWidescreenMode));
   return result;
  }
  static bool Matches(FileSnapshot file,int length,string sha256){
   return file.Exists&&file.Length==length&&String.Equals(file.SHA256,sha256,StringComparison.OrdinalIgnoreCase);
  }
  internal static bool ManagedFilePending(TargetSnapshot snapshot,string path,bool enabled,int length,string sha256){
   FileSnapshot file;
   return snapshot.ObservationErrors.ContainsKey(path)||!snapshot.Companions.TryGetValue(path,out file)||
    (enabled?!Matches(file,length,sha256):file.Exists);
  }
  internal static bool LensLayoutPending(TargetSnapshot snapshot,bool enabled){
   return snapshot!=null&&ManagedFilePending(snapshot,LensMvpDll,enabled,LensMvpComponentInfo.Length,LensMvpComponentInfo.SHA256);
  }
  internal static bool AiLayoutPending(TargetSnapshot snapshot,bool enabled,bool asyncRequested){
   if(snapshot==null)return false;
   bool bridge=Settings.RequiresAiService(enabled,asyncRequested);
   return ManagedFilePending(snapshot,AiEnhancementDll,enabled&&!bridge,AiEnhancementComponentInfo.Length,AiEnhancementComponentInfo.SHA256)||
    ManagedFilePending(snapshot,AiAsyncDll,bridge,AiEnhancementComponentInfo.AsyncLength,AiEnhancementComponentInfo.AsyncSHA256)||
    AiServiceResources.Pending(snapshot,bridge);
  }
  internal static bool LayoutPending(TargetSnapshot snapshot,Settings settings){
   if(snapshot==null)return false;
   if(HudBackendResources.Pending(snapshot,settings.HudWidescreenMode))return true;
   if(snapshot.ObservationErrors.Keys.Any(p=>TrackedResourcePaths.Contains(p,StringComparer.OrdinalIgnoreCase)))return true;
   if(AudioLayoutPending(snapshot,settings.AudioEnhancementEnabled)||AiLayoutPending(snapshot,settings.AiEnhancementEnabled,settings.AiAsyncEnabled)||
      LensLayoutPending(snapshot,settings.LensComponentRequired))return true;
   FileSnapshot pack;
   bool packRequired=ResourceRequirements.PackRequired(settings);
   if(!snapshot.Companions.TryGetValue(ResourcePack,out pack)||pack.Exists!=packRequired||
      packRequired&&!(pack.SHA256==ResourcePackInfo.SHA256||snapshot.GesturePackCurrent))return true;
   FileSnapshot customKit;
   if(!snapshot.Companions.TryGetValue(CustomKitPack,out customKit)||customKit.Exists!=settings.CustomKitEnabled)return true;
   FileSnapshot menuPack;
   if(!snapshot.Companions.TryGetValue(MenuPack,out menuPack)||!Matches(menuPack,MenuPackInfo.Length,MenuPackInfo.SHA256))return true;
   return settings.CustomKitEnabled&&!String.Equals(customKit.SHA256,PrepareCustomKit(settings).SHA256,StringComparison.OrdinalIgnoreCase);
  }
  static byte[] ReadCustomKitBase(){return EmbeddedExternalPack.Read(EmbeddedCustomKit,CustomKitPackSHA256,9643314);}
  static byte[] DesiredCustomKitPack(Settings settings){return PrepareCustomKit(settings).Bytes;}
  internal static FileSnapshot ExistingManagedOutput(InstallationBinding binding,string relative){
   HostOperationTiming.Count("managed-resource-snapshot-reads",1);
   return WindowsFileOps.Read(WindowsFileOps.ValidateRelative(binding,relative,true),256*1024*1024);
  }
  static void Retire(List<ParticipantRequest> result,string relative,FileSnapshot before){if(before.Exists)result.Add(new ParticipantRequest("resource",relative,before,null));}
  internal static bool AudioLayoutPending(TargetSnapshot snapshot,bool enabled){
   if(snapshot==null)return false;var audio=snapshot.Audio;
   return audio==null|| (enabled ? !audio.Compatible : audio.Owned);
  }
  internal static List<ParticipantRequest> PlanAudioEnhancement(AudioEnhancementPreview current,bool enabled,bool repair){
   var result=new List<ParticipantRequest>();
   if(!enabled){
    if(current.Owned){
     foreach(string path in AudioEnhancementComponents.Paths)Retire(result,path,current.Files[path]);
     Retire(result,AudioEnhancementComponents.ReceiptPath,current.Files[AudioEnhancementComponents.ReceiptPath]);
    }
    return result;
   }
   // Compatible custom/old groups are not an implicit upgrade request.
   if(!repair&&current.Compatible)return result;
   if(!repair&&(current.Present!=0||current.Error!=null))throw new InvalidDataException("音频修复增强："+(current.Error??"现有组件不兼容")+"。未覆盖文件；请使用升级 / 修复音频组件。");
   // Publish the installation receipt with the three matched components.
   for(int i=0;i<3;i++){
    string path=AudioEnhancementComponents.Paths[i];FileSnapshot before;
    if(!current.Files.TryGetValue(path,out before))throw new IOException("音频组件快照不可用："+path);
    result.Add(new ParticipantRequest("resource",path,before,AudioEnhancementComponents.Read(i)));
   }
   FileSnapshot receipt;
   if(!current.Files.TryGetValue(AudioEnhancementComponents.ReceiptPath,out receipt))
    throw new IOException("无法读取私有音频安装记录。");
   byte[] installed=AudioEnhancementCompatibility.Receipt();
   if(!receipt.Exists||receipt.SHA256!=PatchEngine.Hash(installed))
    result.Add(new ParticipantRequest("resource",AudioEnhancementComponents.ReceiptPath,receipt,installed));
   return result;
  }
  static void PlanAiEnhancement(List<ParticipantRequest> result,InstallationBinding binding,Settings settings){
   // These two nested paths are modifier outputs. Updating them does not
   // require an old release identity or ownership journal. Root AIDLL is separate.
   bool bridge=settings.AiServiceRequired;
   foreach(string relative in new[]{AiEnhancementDll,AiAsyncDll}){
    bool needed=relative==AiAsyncDll?bridge:settings.AiEnhancementEnabled&&!bridge;
    byte[] bytes=needed?(relative==AiAsyncDll?EmbeddedExternalPack.Read("BF2OE.AIDLL.Async004E.dll",AiEnhancementComponentInfo.AsyncSHA256,AiEnhancementComponentInfo.AsyncLength):EmbeddedExternalPack.Read("BF2OE.AIDLL.V022.dll",AiEnhancementComponentInfo.SHA256,AiEnhancementComponentInfo.Length)):null;
    PlanManagedFile(result,binding,relative,bytes);
   }
  }
  internal static void PlanManagedFile(List<ParticipantRequest> result,InstallationBinding binding,string relative,byte[] bytes){
   var before=ExistingManagedOutput(binding,relative);
   if(bytes==null){Retire(result,relative,before);return;}
   if(!before.Exists||!Matches(before,bytes.Length,PatchEngine.Hash(bytes)))
    result.Add(new ParticipantRequest("resource",relative,before,bytes));
  }
 }
}
