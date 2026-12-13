param([Parameter(Mandatory=$true)][string]$HostPath,[Parameter(Mandatory=$true)][string]$FixturePath,[Parameter(Mandatory=$true)][string]$TemplatePath,[Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Collision.ps1')
$out=[IO.Path]::GetFullPath($OutputDirectory);$null=New-Item -ItemType Directory -Force -Path $out
$hostAssembly=[Reflection.Assembly]::LoadFrom([IO.Path]::GetFullPath($HostPath))
$flags=[Reflection.BindingFlags]'Static,NonPublic'
$dialog=$hostAssembly.GetType('BF2Patcher.AiPerformanceDialog',$true)
$readSize=$dialog.GetMethod('CaptureImageSize',$flags)
$routing=$hostAssembly.GetType('BF2Patcher.PythonRuntimeRouting',$true)
$route=$routing.GetMethod('AppendRouteDataAndRedirect',$flags)
$prelude=$routing.GetMethod('BuildLegacySourceCompatibilityPrelude',$flags)
$peType=$routing.GetNestedType('PeImage',[Reflection.BindingFlags]'NonPublic')
$checks=New-Object Collections.Generic.List[string]
function Check($v,[string]$name){if(-not $v){throw "FAIL $name"};$checks.Add($name);Write-Output "PASS $name"}
function Size([byte[]]$b){$p=[BitConverter]::ToInt32($b,60);return [BitConverter]::ToInt32($b,$p+24+56)}
function Put32([byte[]]$b,[int]$offset,[uint32]$value){[BitConverter]::GetBytes($value).CopyTo($b,$offset)}
function Align([int]$n,[int]$a){return [int]([Math]::Ceiling($n/[double]$a)*$a)}

# Exercise the real route transform against the actual current native template.
$assets=$hostAssembly.GetType('BF2Patcher.PythonRuntimeUpgradeService',$true).GetMethod('ReadEmbeddedBundleForApply',$flags).Invoke($null,@())
$template=[IO.File]::ReadAllBytes([IO.Path]::GetFullPath($TemplatePath))
$compose=$routing.GetMethod('ComposeForBuild',$flags)
$actual=$compose.Invoke($null,@($template,$true,$assets['dice_py.dll'],$assets['sqlite3.dll'],$assets['BF2OE.CPython27.Lib.zip']))
$actualBytes=[byte[]]$actual.GetType().GetField('Executable',[Reflection.BindingFlags]'Instance,NonPublic').GetValue($actual)
$actualPath=[string](Join-Path $out 'actual-template-routed.bin');[IO.File]::WriteAllBytes($actualPath,$actualBytes)
Check ((Size $actualBytes) -gt (Size $template) -and $readSize.Invoke($null,@($actualPath)) -eq (Size $actualBytes)) 'real template plus production private Python route grows and host reads final image size'

# Add a last owned config section to a self-owned runnable x86 fixture, then use
# the same production route-extension method and source prelude on that image.
$original=[IO.File]::ReadAllBytes([IO.Path]::GetFullPath($FixturePath));$pe=[BitConverter]::ToInt32($original,60);$opt=$pe+24
$count=[BitConverter]::ToUInt16($original,$pe+6);$table=$opt+[BitConverter]::ToUInt16($original,$pe+20);$newSection=$table+$count*40
if($newSection+40 -gt [BitConverter]::ToInt32($original,$opt+60)){throw 'fixture has no section header slot'}
$raw=Align $original.Length 512;$va=[BitConverter]::ToInt32($original,$opt+56)
$base=New-Object byte[] ($raw+512);[Array]::Copy($original,$base,$original.Length)
[Text.Encoding]::ASCII.GetBytes('.wfcfg').CopyTo($base,$newSection)
Put32 $base ($newSection+8) 512;Put32 $base ($newSection+12) $va;Put32 $base ($newSection+16) 512;Put32 $base ($newSection+20) $raw;Put32 $base ($newSection+36) 3221225536
[BitConverter]::GetBytes([uint16]($count+1)).CopyTo($base,$pe+6);Put32 $base ($opt+56) ($va+4096)
$basePath=[string](Join-Path $out 'OwnedTemplate.exe');[IO.File]::WriteAllBytes($basePath,$base)
$templateSize=$readSize.Invoke($null,@($basePath))
$source=[string]$prelude.Invoke($null,@());if($source.Length -lt 4096){$source=$source+('x'*(4096-$source.Length))}
Add-Type -TypeDefinition @'
using System;using System.Reflection;
public static class RouteFixtureBridge {
 public static byte[] Extend(Type peType,MethodInfo route,byte[] image,int offset,string source) {
  var ctor=peType.GetConstructor(BindingFlags.Instance|BindingFlags.NonPublic,null,new[]{typeof(byte[])},null);
  return (byte[])route.Invoke(null,new object[]{ctor.Invoke(new object[]{image}),offset,source});
 }
}
'@
$final=[RouteFixtureBridge]::Extend($peType,$route,$base,$raw,$source);$finalPath=[string](Join-Path $out 'OwnedFinal.exe');[IO.File]::WriteAllBytes($finalPath,$final)
$finalSize=$readSize.Invoke($null,@($finalPath))
Check ($finalSize -eq (Size $final) -and $finalSize -gt $templateSize) 'production route extension crosses a page on runnable owned fixture'
Check ($readSize.Invoke($null,@([string](Join-Path $out 'missing.exe'))) -eq 0) 'unreadable selected image leaves optional collision unavailable'
$layout=@{Rva=0;RawOffset=0;ImageSize=$finalSize}
for($i=0;$i -lt $count;$i++){$at=$table+$i*40;if([Text.Encoding]::ASCII.GetString($original,$at,8).Trim([char]0) -eq '.cbm'){$layout.Rva=[BitConverter]::ToInt32($original,$at+12);$layout.RawOffset=[BitConverter]::ToInt32($original,$at+20)}}
if($layout.Rva -eq 0){throw 'fixture has no collision section'}
$info=New-Object Diagnostics.ProcessStartInfo($finalPath);$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true
$process=New-Object Diagnostics.Process;$process.StartInfo=$info;$session=$null
function Command([string]$text){$process.StandardInput.WriteLine($text);$process.StandardInput.Flush();$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000)){throw 'owned command timed out'};return $task.Result}
try{
 if(-not $process.Start()){throw 'fixture did not start'};$ready=$process.StandardOutput.ReadLineAsync();if(-not $ready.Wait(3000) -or $ready.Result -ne 'ready'){throw 'fixture not ready'}
 $created=$process.StartTime.ToUniversalTime().ToFileTimeUtc();$old=$layout.Clone();$old.ImageSize=$templateSize
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $created -ExePath $finalPath @old
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'disk SizeOfImage' -and (Command 'state').StartsWith('0 ')) 'stale template size rejected before enabling'
 $badReport=Stop-Bf2CollisionCapture $bad (Join-Path $out 'rejected')
 $saved=Get-Content -LiteralPath $badReport.summaryPath -Raw|ConvertFrom-Json
 Check ($saved.exePath -eq $finalPath -and $saved.rva -eq $layout.Rva -and $saved.rawOffset -eq $layout.RawOffset -and $saved.imageSize -eq $templateSize -and $saved.reason -match "disk SizeOfImage=$finalSize") 'unavailable report retains requested layout and actual disk size'
 $wrong=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation ($created+1) -ExePath $finalPath @layout
 Check ($wrong.status -eq 'unavailable' -and (Command 'state').StartsWith('0 ')) 'wrong process identity cannot enable the routed fixture'
 $session=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $created -ExePath $finalPath @layout
 Check ($session.status -eq 'recording' -and (Command 'state').StartsWith('1 ')) 'final image size arms the real routed owned process'
 $null=Command 'sample';$summary=Stop-Bf2CollisionCapture $session (Join-Path $out 'capture')
 Check ($summary.status -eq 'complete' -and $summary.disableConfirmed -and $summary.bins[1].sumElapsedTscTicks -eq '17' -and (Command 'state').StartsWith('0 ')) 'capture reads real counters and disables on stop'
}finally{
 if($null -ne $session){$null=Stop-Bf2CollisionCapture $session (Join-Path $out 'cleanup')}
 if(-not $process.HasExited){$process.StandardInput.WriteLine('quit');$process.StandardInput.Flush();if(-not $process.WaitForExit(3000)){$process.Kill();$process.WaitForExit()}};$process.Dispose()
}
[pscustomobject]@{status='PASS';count=$checks.Count;checks=@($checks);templateImageSize=$templateSize;finalImageSize=$finalSize;scope='production Python route on current template and own x86 fixture; no game access'}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $out 'RESULT.json') -Encoding UTF8
