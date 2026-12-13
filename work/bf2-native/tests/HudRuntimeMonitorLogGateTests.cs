using System;
using BF2Patcher;

internal static class HudRuntimeMonitorLogGateTests {
 static int passed;
 static void Check(bool ok,string name){if(!ok)throw new Exception("FAIL "+name);++passed;Console.WriteLine("PASS "+name);}
 static void U32(byte[] b,int at,uint value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,b,at,4);}
 static void U64(byte[] b,int at,ulong value){Buffer.BlockCopy(BitConverter.GetBytes(value),0,b,at,8);}
 static HudRuntimeMonitorReader.Sample Sample(){
  var data=new byte[976];U32(data,0,976);U32(data,4,1);U32(data,8,0x314d4448);U32(data,12,6);U32(data,16,42752);
  U32(data,28,1);U32(data,32,2);U32(data,36,4);U32(data,40,1);U32(data,44,2);U32(data,88,unchecked((uint)Environment.TickCount));U32(data,96,1);U32(data,100,1);U32(data,112,1);
  return new HudRuntimeMonitorReader.Sample{Data=data,TransactionState=2,Installed=1,Epoch=1,CompletedEpoch=1,CurrentAuthority=1};
 }
 static string Event(HudMonitorLogGate gate,HudRuntimeMonitorReader.Sample sample,uint now){Check(gate.Due(now),"poll due "+now);return gate.LogChanged(sample,now);}
 public static int Main(){
  var gate=new HudMonitorLogGate();var sample=Sample();
  Check(sample.State=="installed; no-draw-observed","installation is not a draw");
  Check(sample.ShaderDetailSummary()=="shaderDetail=unknown-v1","old page shader detail is unknown");
  Check(Event(gate,sample,1000).Contains("stage=startup"),"startup snapshot");
  U64(sample.Data,128,1);
  Check(sample.State=="draw-observed; no-correction-submitted","draw is not correction");
  Check(Event(gate,sample,3000).Contains("first-observed-draw"),"first observed draw");
  U64(sample.Data,128,2);
  Check(Event(gate,sample,5000)==null,"ordinary draw polling stays memory-only");
  U64(sample.Data,144,1);U64(sample.Data,160,1);
  Check(sample.State=="correction-submitted; visual-unverified","submitted state retains visual boundary");
  Check(Event(gate,sample,7000).Contains("first-correction-submitted"),"first correction snapshot");
  U64(sample.Data,336,1);
  Check(Event(gate,sample,9000).Contains("new-skip-or-fault-reason"),"new protection reason snapshot");
  Check(Event(gate,sample,31000).Contains("periodic-snapshot"),"30 second periodic snapshot");
  Check(gate.LogEnd(sample,"process-not-running").Contains("stage=process-end"),"process exit snapshot");
  var sessionGate=new HudMonitorLogGate();var sessionSample=Sample();
  Event(sessionGate,sessionSample,1000);
  Check(sessionGate.LogEnd(sessionSample,"modifier-disposed").Contains("stage=session-end"),"host end snapshot label");
  var shaderGate=new HudMonitorLogGate();var shaderSample=Sample();
  shaderSample.V2Data=new byte[1344];shaderSample.V3Data=new byte[1888];
  Event(shaderGate,shaderSample,1000);
  U64(shaderSample.V3Data,1352+8*3,1);
  Check(Event(shaderGate,shaderSample,3000).Contains("new-shader-rejection-reason"),"first concrete shader reason logs");
  U64(shaderSample.V3Data,1352+8*3,2);
  Check(Event(shaderGate,shaderSample,5000)==null,"same shader reason stays memory-only");
  U64(shaderSample.V3Data,1352+8*5,1);
  Check(Event(shaderGate,shaderSample,7000).Contains("new-shader-rejection-reason"),"distinct concrete shader reason logs");
  shaderSample.V3Data=null;
  Check(shaderSample.ShaderDetailSummary()=="shaderDetail=unknown-v2","v2 does not claim zero shader reasons");
  var mapGate=new HudMonitorLogGate();var mapSample=Sample();var raw=new byte[2052];
  U32(raw,1892,64);U32(raw,1896,1);U32(raw,1900,0x31475148);U64(raw,1908,3);U64(raw,1932,3);
  U32(raw,1956,96);U32(raw,1960,1);U32(raw,1964,0x3141504d);
  HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(mapSample.CanvasPolicySummary().Contains("gui:3/3"),"optional canvas split counts parsed");
  Check(mapSample.MapSummary()=="mapSample=not-observed-in-paired-scope","absent map is explicit");
  Event(mapGate,mapSample,1000);
  U32(raw,1968,unchecked((uint)Environment.TickCount));U32(raw,1980,12);U32(raw,1984,12);U32(raw,1988,2);
  U32(raw,1992,12);U32(raw,1996,1);U32(raw,2000,511);U32(raw,2004,1600);U32(raw,2008,900);
  HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(Event(mapGate,mapSample,3000).Contains("map-evidence"),"first real map receipt persists immediately");
  Check(mapSample.MapSummary().Contains("count=12 fast6=2 slow3=0")&&mapSample.MapSummary().Contains("policy=general-gui"),"map append evidence and policy readable");
  Check(Event(mapGate,mapSample,5000)==null,"unchanged map receipt does not spam log");
  // The native Map batch receipt uses decisions 12..14 and flags through bit12.
  // Previously the optional-tail decoder silently discarded every such receipt.
  string[] policies={"map-height-preserving","map-fullscreen-preserved","map-receipt-preserved"};
  for(uint decision=12;decision<=14;++decision){
   U32(raw,1996,decision);U32(raw,2000,8191);HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
   Check(mapSample.MapData!=null&&mapSample.MapSummary().Contains("policy="+policies[decision-12]),"native map policy "+decision+" decodes");
   Check(mapSample.MapSummary().Contains("allMapScope=1 mapUploaded=1 mapBatchCandidate=1 coversViewport=1"),"native map flags readable "+decision);
  }
  U32(raw,1996,15);HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(mapSample.MapData==null,"unknown future map decision rejected");
  U32(raw,1996,12);U32(raw,2000,8192);HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(mapSample.MapData==null,"unknown future map flag rejected");
  U32(raw,1996,1);U32(raw,2000,511);HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  var beforeUpload=mapSample.MapEvidenceKey;U32(raw,2000,511+1024);HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(mapSample.MapEvidenceKey!=beforeUpload,"map upload transition changes persistence key");
  U32(mapSample.Data,20,0x12345678);U32(mapSample.Data,24,0x01dd0000);
  Check(mapSample.LogLine().Contains("creationTicks="+mapSample.CreationTicks)&&mapSample.LogLine().Contains("session=42752_"+mapSample.CreationTicks),"decimal process identity matches loader session key");
  U32(raw,1968,unchecked((uint)Environment.TickCount-6001));HudRuntimeMonitorReader.ReadOptionalDetails(raw,mapSample);
  Check(mapSample.MapSummary().Contains("stale-last-observed"),"old map not represented as current");
  Check(Event(mapGate,mapSample,7000).Contains("map-evidence"),"map staleness transition persists");
  var oldHelper=Sample();HudRuntimeMonitorReader.ReadOptionalDetails(new byte[2052],oldHelper);
  Check(oldHelper.CanvasData==null&&oldHelper.MapData==null,"old V3 zeros are unavailable not zero evidence");
  Console.WriteLine("HUD_MONITOR_GATE_TESTS="+passed);return 0;
 }
}
