param([Parameter(Mandatory=$true)][string]$Capture)
$ErrorActionPreference="Stop"
function Float-Word($Word){return [double][BitConverter]::ToSingle([BitConverter]::GetBytes([uint32]$Word),0)}
$crossReasons=@{};$lastCross=-1;$crossApplied=0;$crossLast=$null;
$groups=@{};$previous=$null;$lastSample=-1;$unique=0;$positionPairs=0;$invalidPosition=0
foreach($line in [System.IO.File]::ReadLines((Resolve-Path -LiteralPath $Capture))){
 $row=$line|ConvertFrom-Json
 if($row.event -ne "sample"){continue}
 $c=$row.blocks.crosshair
 if($c -and $c.coherent -and $c.calls -ne $lastCross){
  $lastCross=$c.calls;$key=[string]$c.reason;if(-not $crossReasons.ContainsKey($key)){$crossReasons[$key]=0};$crossReasons[$key]++
  if($c.reason -eq 0){$crossApplied++;$crossLast=[ordered]@{clock=$c.clock;weapon=$c.weapon;gui=$c.gui;deviation=(Float-Word $c.deviationBits);effectiveVerticalFov=(Float-Word $c.fovBits);heightOverWidth=(Float-Word $c.aspectBits);hudWidth=(Float-Word $c.widthBits);hudHeight=(Float-Word $c.heightBits);hudRadiusX=(Float-Word $c.radiusXBits);hudRadiusY=(Float-Word $c.radiusYBits);up=$c.up;down=$c.down;left=$c.left;right=$c.right}}
 }
 $f=$row.blocks.frame
 if(-not $f -or -not $f.coherent -or $f.samples -eq $lastSample){continue}
 $lastSample=$f.samples;$unique++
 $key=@($f.mode,$f.stance,$f.adsMode,$f.adsPercent,$f.zoom,$f.strafeBits,$f.forwardBits,$f.slideLease,$f.slideReleasing) -join ":"
 if(-not $groups.ContainsKey($key)){
  $groups[$key]=[ordered]@{mode=$f.mode;stance=$f.stance;adsMode=$f.adsMode;adsPercent=$f.adsPercent;zoom=$f.zoom;strafe=(Float-Word $f.strafeBits);forward=(Float-Word $f.forwardBits);slideLease=$f.slideLease;slideReleasing=$f.slideReleasing;snapshots=0;rawGear=$f.rawGear;selectedGear=$f.selectedGear;finalGear=$f.finalGear;table=(Float-Word $f.tableBits);speed=(Float-Word $f.speedBits);factorSeen=$f.factorSeen;nativeFactor=(Float-Word $f.nativeFactorBits);effectiveFactor=(Float-Word $f.factorBits);nativeFinalSpeed=New-Object 'System.Collections.Generic.List[double]';horizontalSpeeds=New-Object 'System.Collections.Generic.List[double]'}
 }
 $g=$groups[$key];$g.snapshots++
 if($f.finalSeen){$g.nativeFinalSpeed.Add((Float-Word $f.finalSpeedBits))}
 if(-not $f.positionValid){$invalidPosition++}
 if($previous -and $f.positionValid -and $previous.positionValid -and $f.actor -eq $previous.actor -and $f.weapon -eq $previous.weapon -and $f.mode -eq $previous.mode -and $f.stance -eq $previous.stance -and $f.strafeBits -eq $previous.strafeBits -and $f.forwardBits -eq $previous.forwardBits){
  $seconds=([double]$(if($f.endClock){$f.endClock}else{$f.clock})-[double]$(if($previous.endClock){$previous.endClock}else{$previous.clock}))/1000.0
  if($seconds -gt 0 -and $seconds -le 1 -and ([Math]::Abs($g.strafe)+[Math]::Abs($g.forward)) -gt 0.01){
   $dx=(Float-Word $f.positionX)-(Float-Word $previous.positionX);$dz=(Float-Word $f.positionZ)-(Float-Word $previous.positionZ);$speed=[Math]::Sqrt($dx*$dx+$dz*$dz)/$seconds
   if(-not [double]::IsNaN($speed) -and -not [double]::IsInfinity($speed) -and $speed -le 50){$g.horizontalSpeeds.Add($speed);$positionPairs++}
  }
 }
 $previous=$f
}
$out=@()
foreach($g in $groups.Values){
 $speeds=@($g.horizontalSpeeds|Sort-Object);$final=@($g.nativeFinalSpeed|Sort-Object)
 $g.horizontalPairs=$speeds.Count;$g.horizontalMedian=if($speeds.Count){$speeds[[int][Math]::Floor($speeds.Count/2)]}else{$null}
 $g.nativeFinalMin=if($final.Count){$final[0]}else{$null};$g.nativeFinalMax=if($final.Count){$final[-1]}else{$null}
 $g.Remove("horizontalSpeeds");$g.Remove("nativeFinalSpeed");$out+=,$g
}
$path=[IO.Path]::ChangeExtension((Resolve-Path -LiteralPath $Capture),"summary.json")
$result=[ordered]@{candidate="U11-source-candidate";capture=(Resolve-Path -LiteralPath $Capture).Path;uniqueFrames=$unique;positionPairs=$positionPairs;dirtyPositionFrames=$invalidPosition;modes="0 HIP; 1 native MAIN/dedicated; 2 manual default SIDE; 3 active slide";scope="Read-only snapshots. Horizontal deltas use clean identified native WS caches and native timestamps. Collision, acceleration, prediction and zero-input intervals can affect results; no claim of in-game acceptance.";crosshair=[ordered]@{appliedSnapshots=$crossApplied;reasonSnapshots=$crossReasons;lastApplied=$crossLast;reasonLegend="0 applied;1 disabled;2 owner;3 optic/HUD ABI;4 non-four-line style;5 unknown/subprojectile spread;6 camera/view unavailable;7 unrepresentable projection;8 native spread table not ready/invalid or ballistic offset invalid"};groups=$out}
[IO.File]::WriteAllText($path,($result|ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
Write-Output ("Saved summary: "+$path)
