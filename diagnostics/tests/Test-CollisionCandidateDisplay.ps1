param([Parameter(Mandatory=$true)][string]$MeasuredSummary,[Parameter(Mandatory=$true)][string]$UnavailableSummary)
$ErrorActionPreference='Stop'
$stub=@'
namespace BF2Patcher {
 internal sealed class ClickToEditNumericUpDown : System.Windows.Forms.NumericUpDown {}
 internal sealed class ClickToEditComboBox : System.Windows.Forms.ComboBox {}
 internal static class AiPerformanceText {internal static string Get(string text){return text;}}
 internal static class UiLanguage {
  internal static bool IsEnglish {get{return false;}}
  internal static System.Windows.Forms.DialogResult MessageBox(System.Windows.Forms.IWin32Window owner,string text,string caption,System.Windows.Forms.MessageBoxButtons buttons,System.Windows.Forms.MessageBoxIcon icon){return System.Windows.Forms.DialogResult.OK;}
 }
 internal static class CollisionDiagnosticInfo {internal const int Rva=1,RawOffset=2;}
 internal static class CollisionCandidateDiagnosticInfo {internal const int Rva=3,RawOffset=4;}
 internal sealed class StubTarget {internal int Id {get{return 1;}}internal long StartTicks {get{return 1;}}}
 internal sealed class StubObserved {internal System.Collections.Generic.List<int> Unknown=new System.Collections.Generic.List<int>();internal System.Collections.Generic.List<StubTarget> Matches=new System.Collections.Generic.List<StubTarget>();}
 internal static class GameProcess {internal static StubObserved Inspect(string path){return new StubObserved();}}
}
'@
$path=Join-Path $PSScriptRoot '../../work/bf2-native/AiPerformanceDialog.cs'
$source=[IO.File]::ReadAllText([IO.Path]::GetFullPath($path)) + "`r`n" + $stub
Add-Type -TypeDefinition $source -ReferencedAssemblies @('System.Windows.Forms','System.Drawing','System.Web.Extensions')
$serializer=New-Object System.Web.Script.Serialization.JavaScriptSerializer;$serializer.MaxJsonLength=1024*1024
$dialog=[BF2Patcher.AiPerformanceDialog];$method=$dialog.GetMethod('FormatCollisionSummary',[Reflection.BindingFlags]'Static,NonPublic')
$deserialize=$serializer.GetType().GetMethods() | Where-Object { $_.Name -eq 'Deserialize' -and $_.IsGenericMethodDefinition }
$dictionary=[System.Collections.Generic.Dictionary[string,object]]
$typed=$deserialize.MakeGenericMethod($dictionary)
function ReadReport([string]$path){$json=[IO.File]::ReadAllText([IO.Path]::GetFullPath($path));return $typed.Invoke($serializer,@($json))}
$good=ReadReport $MeasuredSummary;$rendered=[string]$method.Invoke($null,@($good))
if($good['candidates']['probeHistogram'] -isnot [System.Collections.ArrayList]){throw 'test must exercise the production Deserialize<T> ArrayList path'}
if($rendered -notmatch '完整 5 探针抽样批次 1' -or $rendered -notmatch '未知批次：缺失 2' -or $rendered -notmatch '256-511:2' -or $rendered -notmatch '768-1023:1' -or $rendered -notmatch '每批最大候选数分布'){throw 'measured candidate counts not displayed'}
$three=@($good['bins'] | Where-Object { $_['probes'] -eq '3' })
if($three.Count -ne 1){throw 'expected exactly one three-probe bin'}
$three[0]['farBotReducedBatches']=42;$rendered=[string]$method.Invoke($null,@($good))
if($rendered -notmatch '其中远距降级批次 42'){throw 'far bot reduced batch delta not displayed'}
$null=$three[0].Remove('farBotReducedBatches');$rendered=[string]$method.Invoke($null,@($good))
if($rendered -notmatch '其中远距降级批次 未知'){throw 'legacy missing far bot count must remain unknown'}
$bad=ReadReport $UnavailableSummary;$rendered=[string]$method.Invoke($null,@($bad))
if($rendered -notmatch '候选面数：未知' -or $rendered -match '每批最大候选数分布'){throw 'unavailable candidate counts misrepresented'}
$bad.Remove('candidates');$rendered=[string]$method.Invoke($null,@($bad))
if($rendered -notmatch '候选面数：未知'){throw 'legacy summary missing candidate counts not rendered unknown'}
$objectArray=$serializer.DeserializeObject([IO.File]::ReadAllText([IO.Path]::GetFullPath($MeasuredSummary)));$rendered=[string]$method.Invoke($null,@($objectArray))
if($rendered -notmatch '256-511:2'){throw 'DeserializeObject object[] compatibility lost'}
if($env:BF2OE_ACTUAL_COLLISION_SUMMARY){
 $actual=ReadReport $env:BF2OE_ACTUAL_COLLISION_SUMMARY;$rendered=[string]$method.Invoke($null,@($actual))
 if($rendered -notmatch '完整 5 探针抽样批次 142998' -or $rendered -notmatch '各探针候选数分布：0:403290' -or $rendered -notmatch '每批最大候选数分布：0:48915' -or $rendered -notmatch '32-63:20' -or $rendered -notmatch '32-63:16'){throw 'actual user report did not render both histograms'}
}
Write-Output 'PASS production Deserialize<T>, object[] compatibility, unknown generation, legacy and actual report formatting'
