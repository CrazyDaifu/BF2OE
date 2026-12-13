using System;using System.IO;using System.Collections.Generic;
namespace BF2Patcher {
 internal static class HudBackendResources {
  internal const string Dll="BF2OE/bin/hud/HudCorrective.dll",Loader="BF2OE/bin/hud/HudCorrectiveLoader.exe";
  internal static bool Private(int mode){if(mode!=0&&mode!=2)throw new InvalidDataException("Invalid HUD mode");return mode==2;}
  internal static int UiChoice(int mode){return Private(mode)?1:0;}
  internal static int DraftMode(int choice){if(choice<0||choice>1)throw new InvalidDataException("Invalid HUD choice");return choice==0?0:2;}
  static byte[] Desired(bool enabled,bool dll){return !enabled?null:EmbeddedExternalPack.Read(dll?"BF2OE.HudCorrective.dll":"BF2OE.HudCorrectiveLoader.exe",dll?HudProductComponentInfo.DllSHA256:HudProductComponentInfo.LoaderSHA256,dll?HudProductComponentInfo.DllLength:HudProductComponentInfo.LoaderLength);}
  internal static bool EmbeddedReady {get{return HudRuntimeMonitorController.EmbeddedReady;}}
  internal static List<ParticipantRequest> Plan(InstallationBinding binding,int mode){
   bool enabled=Private(mode);var result=new List<ParticipantRequest>();
   foreach(bool dll in new[]{true,false}){
    // Fixed BF2OE-managed destinations use the shared transactional update path.
    ResourcePlanner.PlanManagedFile(result,binding,dll?Dll:Loader,Desired(enabled,dll));
   }return result;
  }
  internal static bool Pending(TargetSnapshot snapshot,int mode){
   bool enabled=Private(mode);
   return ResourcePlanner.ManagedFilePending(snapshot,Dll,enabled,HudProductComponentInfo.DllLength,HudProductComponentInfo.DllSHA256)||
    ResourcePlanner.ManagedFilePending(snapshot,Loader,enabled,HudProductComponentInfo.LoaderLength,HudProductComponentInfo.LoaderSHA256);
  }
  internal static string Status(TargetSnapshot snapshot,int mode){
   return Private(mode)?
    (Pending(snapshot,mode)?"HUD 统一纠正组件待应用。":"HUD 统一纠正组件已部署；实际绘制接管情况由运行状态显示。"):
    "HUD 修正关闭。";
  }
 }
}
