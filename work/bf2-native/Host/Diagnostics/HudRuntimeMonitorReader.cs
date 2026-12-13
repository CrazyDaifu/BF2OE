// Source-only adapter for the EXISTING product worker/status poll. No timer,
// injection, remote call, Config ABI, D3D call, or logging service is created.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;
namespace BF2Patcher {
 internal sealed class HudRuntimeMonitorReader {
  const int PageBytes=1028, SnapshotBytes=976, PageV2Bytes=1540, SnapshotV2Bytes=1344, PageV3Bytes=2052, SnapshotV3Bytes=1888;
  const uint Magic=0x314d4448;
  static readonly string[] Reasons={"none","not-applicable","provenance","math","geometry","shader","device","stream-unsupported","device-unavailable","protection-skip","setup-failed","draw-failed","restore-failed","callback-busy","acquisition-fault","quarantined","stop-requested","drained","device-lost-observed","device-recovery-observed","before-reset-called","before-reset-drained"};
  static readonly string[] Protections={"admitted","missing-device","device-not-ready","caps-unreadable","caps-unsupported","target-unreadable","swapchain-unreadable","backbuffer-unreadable","identity-unreadable","not-primary-backbuffer","mrt-unreadable","extra-mrt","depth-unreadable","depth-write","stencil-unreadable","stencil-mask-unreadable","stencil-write","driver-fault"};
  static string ReasonName(uint n){return n<Reasons.Length?Reasons[n]:"unknown-reason";}
  [DllImport("kernel32.dll", SetLastError=true)]
  [return: MarshalAs(UnmanagedType.Bool)]
  static extern bool ReadProcessMemory(SafeProcessHandle process, IntPtr address, byte[] buffer, UIntPtr count, out UIntPtr read);
  static bool Read(SafeProcessHandle p, uint address, byte[] b) {
   UIntPtr n; return ReadProcessMemory(p,new IntPtr(unchecked((long)address)),b,(UIntPtr)b.Length,out n)&&n.ToUInt64()==(ulong)b.Length;
  }
  static uint U32(byte[] b,int at) { return BitConverter.ToUInt32(b,at); }
  static ulong U64(byte[] b,int at) { return BitConverter.ToUInt64(b,at); }
  internal sealed class Sample {
   internal byte[] Data,V2Data,V3Data,CanvasData,MapData;
   internal ulong CanvasPolicyMask {get{ulong mask=0;if(CanvasData!=null)for(int i=0;i<3;++i)if(U64(CanvasData,40+8*i)>0)mask|=1UL<<i;
    if(CanvasData!=null&&MapData!=null&&U32(CanvasData,12)>0)mask|=8;return mask;}}
   internal string CanvasPolicySummary(){
    if(CanvasData==null)return "canvasPolicy=unknown-old-helper";
    return String.Format(CultureInfo.InvariantCulture,"canvasPolicy=gui:{0}/{1},full:{2}/{3},overscan:{4}/{5} slowGuiPreserved={6}",
     U64(CanvasData,16),U64(CanvasData,40),U64(CanvasData,24),U64(CanvasData,48),U64(CanvasData,32),U64(CanvasData,56),
     MapData==null?"unknown":U32(CanvasData,12).ToString(CultureInfo.InvariantCulture));
   }
   internal string MapEvidenceKey {
    get {if(MapData==null)return "unavailable";if(U32(MapData,24)==0)return "not-observed";
     return U32(MapData,24)+"/"+U32(MapData,28)+"/"+U32(MapData,32)+"/"+U32(MapData,40)+"/"+(U32(MapData,44)&8177)+"/"+
      (unchecked((uint)Environment.TickCount-U32(MapData,12))>5000?"stale":"last-observed");}
   }
   internal string MapSummary(){
    if(MapData==null)return "mapSample=unavailable-old-helper";
    if(U32(MapData,24)==0)return "mapSample=not-observed-in-paired-scope";
    string[] decisions={"not-observed","general-gui","fullscreen","overscan","slow-preserved","mixed-preserved","geometry-preserved","provenance-missing","source-missing","admission-rejected","not-candidate","native-tick","map-height-preserving","map-fullscreen-preserved","map-receipt-preserved"};
    uint age=unchecked((uint)Environment.TickCount-U32(MapData,12)),packed=U32(MapData,32),decision=U32(MapData,40),flags=U32(MapData,44);
    var text=new StringBuilder(String.Format(CultureInfo.InvariantCulture,
     "mapSample={0} ageMs={1} draw={2} generationLow={3} scopeMask={4} count={5} fast6={6} slow3={7} mapVertices={8} policy={9} flags=0x{10:x} provenance={11} submitted={12} restored={13} viewport={14}x{15}",
     age>5000?"stale-last-observed":"last-observed",age,U32(MapData,16),U32(MapData,20),U32(MapData,24),U32(MapData,28),packed&65535,packed>>16,U32(MapData,36),
     decision<decisions.Length?decisions[decision]:"unknown",flags,(flags&1)!=0?1:0,(flags&16)!=0?1:0,(flags&64)!=0?1:0,U32(MapData,48),U32(MapData,52)));
    text.AppendFormat(CultureInfo.InvariantCulture," allMapScope={0} mapUploaded={1} mapBatchCandidate={2} coversViewport={3}",
     (flags&512)!=0?1:0,(flags&1024)!=0?1:0,(flags&2048)!=0?1:0,(flags&4096)!=0?1:0);
    if((flags&8)!=0)text.AppendFormat(CultureInfo.InvariantCulture," rawXY={0},{1}..{2},{3}",BitConverter.ToSingle(MapData,56),BitConverter.ToSingle(MapData,60),BitConverter.ToSingle(MapData,64),BitConverter.ToSingle(MapData,68));
    if((flags&2)!=0)text.AppendFormat(CultureInfo.InvariantCulture," sourceXY={0},{1}",BitConverter.ToSingle(MapData,72),BitConverter.ToSingle(MapData,76));
    if((flags&128)!=0)text.AppendFormat(CultureInfo.InvariantCulture," selectedXY={0},{1},offset:{2},{3}",BitConverter.ToSingle(MapData,80),BitConverter.ToSingle(MapData,84),BitConverter.ToSingle(MapData,88),BitConverter.ToSingle(MapData,92));
    return text.ToString();
   }
   static readonly string[] ShaderReasons={"accepted","invalid-capture","unsupported-caps","bytecode-rejected","already-patched","no-unused-temp","no-four-constants","slot-budget","token-budget","exception"};
   internal string LogVersion {get{return V3Data!=null?"v3":V2Data!=null?"v2":"v1";}}
   internal ulong ShaderReasonMask {
    get {ulong mask=0;if(V3Data!=null)for(int k=0;k<2;++k)for(int r=1;r<10;++r)if(U64(V3Data,1352+8*(k*10+r))!=0)mask|=1UL<<(k*10+r);return mask;}
   }
   internal string ShaderDetailSummary(){
    if(V3Data==null)return "shaderDetail=unknown-"+(V2Data==null?"v1":"v2");
    var text=new StringBuilder("shaderDetail=v3");string[] kinds={"tick","canvas"};
    for(int k=0;k<2;++k){
     text.Append(" shader-").Append(kinds[k]).Append("-reasons=");bool any=false;
     for(int r=1;r<10;++r){ulong n=U64(V3Data,1352+8*(k*10+r));if(n==0)continue;if(any)text.Append(',');any=true;text.Append(ShaderReasons[r]).Append('=').Append(n.ToString(CultureInfo.InvariantCulture));}
     if(!any)text.Append("none-observed");
     int at=1512+k*188;if(U32(V3Data,at+184)==0)continue;
     uint reason=U32(V3Data,at+20),offset=U32(V3Data,at+44),count=U32(V3Data,at+52);
     text.Append(" shader-").Append(kinds[k]).Append("-first=").Append(reason<ShaderReasons.Length?ShaderReasons[reason]:"unknown");
     text.Append("@draw").Append(U64(V3Data,at).ToString(CultureInfo.InvariantCulture)).Append("/generation").Append(U64(V3Data,at+8).ToString(CultureInfo.InvariantCulture));
     text.Append("/shader0x").Append(U32(V3Data,at+16).ToString("x8",CultureInfo.InvariantCulture));
     text.Append("/version0x").Append(U32(V3Data,at+24).ToString("x8",CultureInfo.InvariantCulture)).Append("/words").Append(U32(V3Data,at+28).ToString(CultureInfo.InvariantCulture));
     text.Append("/caps").Append(U32(V3Data,at+32).ToString(CultureInfo.InvariantCulture)).Append(',').Append(U32(V3Data,at+36).ToString(CultureInfo.InvariantCulture)).Append(',').Append(U32(V3Data,at+40).ToString(CultureInfo.InvariantCulture));
     text.Append("/offset").Append(offset==uint.MaxValue?"unknown":offset.ToString(CultureInfo.InvariantCulture));
     int length=0;while(length<96&&V3Data[at+88+length]!=0)++length;
     text.Append("/error:").Append(length==0?"none":Encoding.ASCII.GetString(V3Data,at+88,length));
     text.Append("/snippet@").Append(U32(V3Data,at+48).ToString(CultureInfo.InvariantCulture)).Append(':');
     if(count==0)text.Append("none");
     for(uint i=0;i<count;++i){if(i!=0)text.Append(',');text.Append(U32(V3Data,at+56+(int)i*4).ToString("x8",CultureInfo.InvariantCulture));}
    }
    return text.ToString();
   }
   static readonly string[] CertificateNames={"admitted","source-read","emission-missing","emission-changed","generation-mismatch","viewport-missing","binding-missing","layout-missing","math-rejected"};
   static readonly string[] MathFailureNames={"none","missing-observation","target-unestablished","effect-semantics","source-binding-mismatch","nonfinite","camera-domain","projection-mismatch","view-changed","target-relation","layout-active-or-unknown","emission-changed","w-not-one","unsupported-world-scale"};
   string Histogram(int offset,string[] names){string result="";for(int i=0;i<names.Length;++i){ulong n=U64(V2Data,offset+i*8);if(n!=0)result+=(result.Length==0?"":",")+names[i]+"="+n.ToString(CultureInfo.InvariantCulture);}return result.Length==0?"none":result;}
   internal string DetailSummary(){
    if(V2Data==null)return "detail=unknown-v1";
    uint cls=U32(V2Data,1336),math=U32(V2Data,1340);
    string[] classes={"unknown","full-target","offset","size-mismatch","offset-and-size-mismatch"};
    string viewport=cls<classes.Length?classes[cls]:"unknown-class";
    string mathName=math<MathFailureNames.Length?MathFailureNames[math]:"unknown-math";
    return string.Format(CultureInfo.InvariantCulture,
      "detail=v2 producer={0}/{1}/{2}/{3} gui={4}/{5} axis={6}/{7} coord={8} source={9}/{10} viewport={11}/{12} full={13} offset={14} sizeMismatch={15} tickMath={16}/{17} certReasons={18} mathFailures={19} lastViewport={20},{21},{22},{23} target={24},{25} viewportClass={26} lastMath={27}",
      U64(V2Data,984),U64(V2Data,992),U64(V2Data,1000),U64(V2Data,1008),U64(V2Data,1016),U64(V2Data,1024),
      U64(V2Data,1032),U64(V2Data,1040),U64(V2Data,1048),U64(V2Data,1056),U64(V2Data,1064),
      U64(V2Data,1072),U64(V2Data,1080),U64(V2Data,1088),U64(V2Data,1096),U64(V2Data,1104),
      U64(V2Data,1112),U64(V2Data,1120),Histogram(1128,CertificateNames),Histogram(1200,MathFailureNames),
      U32(V2Data,1312),U32(V2Data,1316),U32(V2Data,1320),U32(V2Data,1324),U32(V2Data,1328),U32(V2Data,1332),viewport,mathName);
   }
   internal uint TransactionState,TransactionError,Installed,Epoch,CompletedEpoch,CurrentAuthority;
   internal uint Pid { get {return U32(Data,16);} }
   internal ulong CreationTicks { get {return U64(Data,20);} }
   internal uint Mode { get {return U32(Data,32);} }
   internal uint Backend { get {return U32(Data,36);} }
   internal bool ModeKnown { get {return U32(Data,28)!=0;} }
   internal uint Renderer { get {return U32(Data,44);} }
   internal bool MetricsAvailable { get {return U32(Data,112)!=0&&ModeKnown&&Backend==4;} }
   internal uint AgeMs { get {return unchecked((uint)Environment.TickCount-U32(Data,88));} }
   internal uint FirstError { get {return U32(Data,688);} }
  internal ulong OrdinaryDraws { get {return U64(Data,128);} }
  internal ulong NotApplicable { get {return U64(Data,136);} }
  internal ulong TickCorrected { get {return U64(Data,144);} }
  internal ulong CanvasCorrected { get {return U64(Data,152);} }
  internal ulong Submitted { get {return U64(Data,160);} }
  internal ulong ProtectedSkips { get {return U64(Data,168);} }
  internal ulong Unsupported { get {return U64(Data,176);} }
  internal ulong CorrectionFailures { get {return U64(Data,184);} }
  internal bool HooksPublished { get {return U32(Data,96)!=0;} }
  internal bool PublishedAuthority { get {return U32(Data,100)!=0;} }
  internal uint DrawMetricsFlag { get {return U32(Data,112);} }
  internal ulong AdmissionRejectMask {
   get {ulong mask=0;for(int kind=0;kind<2;++kind)for(int reason=1;reason<6;++reason)if(U64(Data,232+8*(kind*6+reason))!=0)mask|=1UL<<(kind*6+reason);return mask;}
  }
  internal ulong ProtectionMask {
   get {ulong mask=0;for(int reason=1;reason<18;++reason)if(U64(Data,328+8*reason)!=0)mask|=1UL<<reason;return mask;}
  }
  internal ulong RuntimeReasonMask {
   get {ulong mask=0;for(int reason=2;reason<Reasons.Length;++reason)if(U64(Data,472+8*reason)!=0)mask|=1UL<<reason;return mask;}
  }
   internal string Build { get {return U32(Data,40)==0?"unknown":BitConverter.ToString(Data,48,32).Replace("-","").ToLowerInvariant();} }
   // Not "enabled" merely because the persisted mode is nonzero. This is a
   // last-render-observation + independent current transaction evidence summary.
   internal string State {
    get {
     if(ModeKnown&&Mode==0)return "disabled";
     if(U32(Data,104)!=0)return "quarantined";
     if(U32(Data,108)!=0)return "stopping-or-drained";
     if(Installed==0||TransactionState!=2)return "not-installed";
     if(Renderer!=2)return "renderer-not-verified";
     if(CurrentAuthority==0)return "authority-not-observed";
     if(AgeMs>5000)return "installed; render-sample-stale";
     if(!MetricsAvailable)return "installed; mode-unverified";
     if(Submitted>0)return "correction-submitted; visual-unverified";
     return OrdinaryDraws>0?"draw-observed; no-correction-submitted":"installed; no-draw-observed";
    }
   }
   internal string ProtectionSummary() {
    string result="";for(int i=1;i<18;++i){ulong n=U64(Data,328+8*i);if(n!=0)result+=(result.Length==0?"":",")+Protections[i]+"="+n.ToString(CultureInfo.InvariantCulture);}
    return result.Length==0?"none-observed":result;
   }
  internal string AdmissionSummary() {
   string[] kinds={"tick","canvas"};string[] names={"admitted","provenance","math","geometry","shader","device"};string result="";
   for(int k=0;k<2;++k)for(int r=0;r<6;++r){ulong n=U64(Data,232+8*(k*6+r));if(n!=0)result+=(result.Length==0?"":",")+kinds[k]+"-"+names[r]+"="+n.ToString(CultureInfo.InvariantCulture);}
   return result.Length==0?"none-observed":result;
  }
  internal string RuntimeReasonSummary() {
   string result="";for(int i=2;i<Reasons.Length;++i){ulong n=U64(Data,472+8*i);if(n!=0)result+=(result.Length==0?"":",")+Reasons[i]+"="+n.ToString(CultureInfo.InvariantCulture);}
   return result.Length==0?"none-observed":result;
  }
   internal string LogLine() {
    string counters=string.Format(CultureInfo.InvariantCulture,
      "metrics={0} ordinary={1} notApplicable={2} tick={3} canvas={4} submitted={5} protected={6} unsupported={7} failures={8} drawFailed={9} restoreFailed={10} busy={11} acquisitionFaults={12}",
      MetricsAvailable?"available":"unavailable",OrdinaryDraws,NotApplicable,TickCorrected,CanvasCorrected,Submitted,ProtectedSkips,Unsupported,CorrectionFailures,U64(Data,200),U64(Data,208),U64(Data,216),U64(Data,224));
    return string.Format(CultureInfo.InvariantCulture,
      "hudmon/"+LogVersion+" pid={0} creation={1:x8}{2:x8} build={3} protocol=6 mode={4} backend={5} rendererIdentity={6} hooks={7} authorityPublished={8} currentAuthority={9} quarantined={10} stopped={11} sampleRecords={12} state={13} tx={14}/{15} txError={16} sampleAgeMs={17} {18} admission={19} runtimeReasons={20} protectionReasons={21} firstError={22}/0x{23:x8}@draw{24} lostObserved={25} recoveryObserved={26} beforeResetHookWired={27}",
      Pid,U32(Data,24),U32(Data,20),Build,ModeKnown?Mode.ToString(CultureInfo.InvariantCulture):"unknown",Backend,Renderer,HooksPublished?1:0,PublishedAuthority?1:0,CurrentAuthority,U32(Data,104),U32(Data,108),U32(Data,116),State,
      Epoch,CompletedEpoch,TransactionError,AgeMs,counters,AdmissionSummary(),RuntimeReasonSummary(),ProtectionSummary(),ReasonName(FirstError),U32(Data,692),U64(Data,704),U64(Data,648),U64(Data,656),U32(Data,124))+" creationTicks="+CreationTicks.ToString(CultureInfo.InvariantCulture)+" session="+Pid.ToString(CultureInfo.InvariantCulture)+"_"+CreationTicks.ToString(CultureInfo.InvariantCulture)+" "+DetailSummary()+" "+ShaderDetailSummary()+" "+CanvasPolicySummary()+" "+MapSummary();
   }
  }
  // Optional same-seqlock tail. Old V3 prefix remains 1888 bytes and fully readable.
  internal static void ReadOptionalDetails(byte[] raw,Sample sample){
   sample.CanvasData=null;sample.MapData=null;
   if(raw==null||raw.Length!=PageV3Bytes)return;
   const int canvas=1892,map=1956;
   if(U32(raw,canvas)==64&&U32(raw,canvas+4)==1&&U32(raw,canvas+8)==0x31475148){sample.CanvasData=new byte[64];Buffer.BlockCopy(raw,canvas,sample.CanvasData,0,64);}
   if(U32(raw,map)!=96||U32(raw,map+4)!=1||U32(raw,map+8)!=0x3141504d||U32(raw,map+24)>15||U32(raw,map+28)>=0x6000||U32(raw,map+40)>14||(U32(raw,map+44)&~8191u)!=0)return;
   for(int at=56;at<96;at+=4){float value=BitConverter.ToSingle(raw,map+at);if(Single.IsNaN(value)||Single.IsInfinity(value))return;}
   sample.MapData=new byte[96];Buffer.BlockCopy(raw,map,sample.MapData,0,96);
  }
  static bool ValidShaderDetails(byte[] data){
   for(int k=0;k<2;++k){
    if(U64(data,1352+8*(k*10))!=0)return false;
    bool any=false;for(int r=1;r<10;++r)any|=U64(data,1352+8*(k*10+r))!=0;
    int at=1512+k*188;uint valid=U32(data,at+184);if(valid>1||(valid!=0)!=any)return false;if(valid==0)continue;
    uint reason=U32(data,at+20),words=U32(data,at+28),offset=U32(data,at+44),start=U32(data,at+48),count=U32(data,at+52);
    if(reason==0||reason>=10||U64(data,1352+8*(k*10+(int)reason))==0||words>4096||count>8||start>words||count>words-start||
       (offset!=uint.MaxValue&&offset>=words))return false;
    bool terminated=false;for(int i=0;i<96;++i){byte c=data[at+88+i];if(c==0){terminated=true;break;}if(c<32||c>126)return false;}
    if(!terminated)return false;
   }
   return true;
  }
  // Resolve versioned DATA exports through the verified same-build helper image.
  // V1 remains readable; its V2-only detail is explicitly UNKNOWN.
  internal static bool TryRead(SafeProcessHandle process,uint verifiedHelperBase,uint monitorDataRva,
    uint expectedPid,ulong expectedCreation,string expectedBuildHex,out Sample sample,out string reason) {
   return TryRead(process,verifiedHelperBase,monitorDataRva,0,expectedPid,expectedCreation,expectedBuildHex,out sample,out reason);
  }
  internal static bool TryRead(SafeProcessHandle process,uint verifiedHelperBase,uint monitorDataRvaV1,uint monitorDataRvaV2,
    uint expectedPid,ulong expectedCreation,string expectedBuildHex,out Sample sample,out string reason) {
   return TryRead(process,verifiedHelperBase,monitorDataRvaV1,monitorDataRvaV2,0,expectedPid,expectedCreation,expectedBuildHex,out sample,out reason);
  }
  internal static bool TryRead(SafeProcessHandle process,uint verifiedHelperBase,uint monitorDataRvaV1,uint monitorDataRvaV2,uint monitorDataRvaV3,
    uint expectedPid,ulong expectedCreation,string expectedBuildHex,out Sample sample,out string reason) {
   sample=null;reason="unavailable";
   if(monitorDataRvaV1==0){reason="v1-export-unavailable";return false;}
   bool useV3=monitorDataRvaV3!=0,useV2=useV3||monitorDataRvaV2!=0;
   uint rva=useV3?monitorDataRvaV3:useV2?monitorDataRvaV2:monitorDataRvaV1;
   int pageBytes=useV3?PageV3Bytes:useV2?PageV2Bytes:PageBytes;
   int snapshotBytes=useV3?SnapshotV3Bytes:useV2?SnapshotV2Bytes:SnapshotBytes;
   if((ulong)verifiedHelperBase+rva+(ulong)pageBytes>uint.MaxValue){reason="address-overflow";return false;}
   uint address=verifiedHelperBase+rva;
   for(int attempt=0;attempt<3;++attempt) {
    var raw=new byte[pageBytes];var end=new byte[4];
    if(!Read(process,address,raw)||!Read(process,address,end)){reason="page-unreadable";return false;}
    uint seq=U32(raw,0);if(seq==0||(seq&1)!=0||seq!=U32(end,0))continue;
    var snapshot=new byte[snapshotBytes];Buffer.BlockCopy(raw,4,snapshot,0,snapshot.Length);
    byte[] data;byte[] detail=null;byte[] shaderDetail=null;
    if(useV3){
     if(U32(snapshot,1344)!=SnapshotV3Bytes||U32(snapshot,1348)!=3){reason="v3-schema-mismatch";return false;}
     if(!ValidShaderDetails(snapshot)){reason="v3-shader-detail-invalid";return false;}
     shaderDetail=snapshot;
    }
    if(useV2){
     if(U32(snapshot,976)!=SnapshotV2Bytes||U32(snapshot,980)!=2){reason="v2-schema-mismatch";return false;}
     detail=new byte[SnapshotV2Bytes];Buffer.BlockCopy(snapshot,0,detail,0,SnapshotV2Bytes);
     data=new byte[SnapshotBytes];Buffer.BlockCopy(snapshot,0,data,0,SnapshotBytes);
    } else data=snapshot;
    if(U32(data,0)!=SnapshotBytes||U32(data,4)!=1||U32(data,8)!=Magic||U32(data,12)!=6){reason="protocol-mismatch";return false;}
    if(U32(data,16)!=expectedPid||U64(data,20)!=expectedCreation||expectedCreation==0){reason="process-identity-mismatch";return false;}
    var candidate=new Sample {Data=data,V2Data=detail,V3Data=shaderDetail};
    if(useV3)ReadOptionalDetails(raw,candidate);
    if(expectedBuildHex!=null&&!string.Equals(candidate.Build,expectedBuildHex,StringComparison.OrdinalIgnoreCase)){reason="build-mismatch";return false;}
    uint status=U32(data,84);var tx=new byte[68];var txAgain=new byte[68];
    if(status==0||!Read(process,status,tx)||!Read(process,status,txAgain)){reason="status-unavailable";return false;}
    bool equal=true;for(int i=0;i<tx.Length;++i)equal&=tx[i]==txAgain[i];if(!equal)continue;
    if((U32(tx,4)!=2&&U32(tx,4)!=3)||U32(tx,0)<68){reason="transaction-version-mismatch";return false;}
    candidate.TransactionState=U32(tx,8);candidate.TransactionError=U32(tx,12);candidate.Epoch=U32(tx,16);
    candidate.CompletedEpoch=U32(tx,20);candidate.Installed=U32(tx,24);
    var auth=new byte[4];uint authorityAddress=U32(tx,60);
    if(authorityAddress==0||!Read(process,authorityAddress,auth)){reason="authority-unavailable";return false;}
    candidate.CurrentAuthority=U32(auth,0);
    sample=candidate;reason=useV3?"ok-v3":useV2?"ok-v2":"ok-v1-detail-unknown";return true;
   }
   reason="publication-in-progress";return false;
  }
 }
 // Instance per verified PID+creation+build session. Existing background poll
 // calls Due then TryRead then LogChanged. Counters stay in memory; callers
 // persist only lifecycle milestones, new aggregate reasons, and 30s snapshots.
 internal sealed class HudMonitorLogGate {
  uint lastPoll,lastSnapshotMs;bool polled,started,firstDraw,firstCorrection,ended;int lines;string lastKey;
  ulong admissionMask,protectionMask,reasonMask,shaderMask,canvasPolicyMask;string mapEvidenceKey;
  internal bool Due(uint nowMs){if(polled&&unchecked(nowMs-lastPoll)<2000)return false;polled=true;lastPoll=nowMs;return true;}
  internal string LogUnavailable(string reason){
   string key="unavailable|"+reason;if(lines>=256||key==lastKey)return null;
   lastKey=key;++lines;return "hudmon/v2 stage=unavailable reason="+reason;
  }
  internal string LogChanged(HudRuntimeMonitorReader.Sample s,uint nowMs){
   if(ended||lines>=256)return null;
   var stages=new List<string>();
   if(!started){started=true;stages.Add("startup");lastSnapshotMs=nowMs;}
   if(s.MetricsAvailable&&!firstDraw&&s.OrdinaryDraws>0){firstDraw=true;stages.Add("first-observed-draw");}
   if(s.MetricsAvailable&&!firstCorrection&&(s.Submitted>0)){firstCorrection=true;stages.Add("first-correction-submitted");}
   ulong newAdmission=s.AdmissionRejectMask&~admissionMask,newProtection=s.ProtectionMask&~protectionMask,newReason=s.RuntimeReasonMask&~reasonMask;
   if(newAdmission!=0||newProtection!=0||newReason!=0)stages.Add("new-skip-or-fault-reason");
   admissionMask|=s.AdmissionRejectMask;protectionMask|=s.ProtectionMask;reasonMask|=s.RuntimeReasonMask;
   if((s.ShaderReasonMask&~shaderMask)!=0)stages.Add("new-shader-rejection-reason");shaderMask|=s.ShaderReasonMask;
   if((s.CanvasPolicyMask&~canvasPolicyMask)!=0)stages.Add("new-gui-policy");canvasPolicyMask|=s.CanvasPolicyMask;
   if(s.MapData!=null&&s.MapEvidenceKey!=mapEvidenceKey){stages.Add("map-evidence");mapEvidenceKey=s.MapEvidenceKey;}
   string key=s.State+"|"+s.FirstError+"|"+s.TransactionError+"|"+s.Renderer+"|"+s.HooksPublished+"|"+s.PublishedAuthority;
   if(lastKey!=null&&key!=lastKey)stages.Add("state-change");lastKey=key;
   if(unchecked(nowMs-lastSnapshotMs)>=30000){stages.Add("periodic-snapshot");lastSnapshotMs=nowMs;}
   if(stages.Count==0)return null;
   ++lines;return "hudmon/"+s.LogVersion+" stage="+String.Join(",",stages.ToArray())+" "+s.LogLine();
  }
  internal string LogEnd(HudRuntimeMonitorReader.Sample s,string reason){
   if(ended||s==null)return null;ended=true;++lines;string stage=reason=="process-not-running"?"process-end":"session-end";return "hudmon/"+s.LogVersion+" stage="+stage+" reason="+reason+" "+s.LogLine();
  }
 }
}
