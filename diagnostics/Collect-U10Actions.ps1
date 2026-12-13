param(
 [Parameter(Mandatory=$true)][int]$GameProcessId,
 [ValidateRange(2,60)][int]$Seconds=25,
 [ValidateRange(50,1000)][int]$SampleMs=100,
 [string]$Label="side",
 [string]$OutputDirectory
)
$ErrorActionPreference="Stop"
if(-not $PSScriptRoot){throw "Run this saved script file; script directory is unavailable."}
$layout=Get-Content -LiteralPath (Join-Path $PSScriptRoot "u10-layout.json") -Raw | ConvertFrom-Json
if(-not $OutputDirectory){$OutputDirectory=Join-Path $PSScriptRoot "captures"}
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
if(-not ("BF2OEU10ReadOnly" -as [type])){
 Add-Type -TypeDefinition @"
using System;using System.Runtime.InteropServices;
public static class BF2OEU10ReadOnly {
 [DllImport("kernel32.dll",SetLastError=true)]public static extern IntPtr OpenProcess(uint a,bool inherit,int id);
 [DllImport("kernel32.dll",SetLastError=true)]public static extern bool ReadProcessMemory(IntPtr h,IntPtr a,byte[] b,UIntPtr n,out UIntPtr read);
 [DllImport("kernel32.dll")]public static extern bool CloseHandle(IntPtr h);
}
"@
}
$game=Get-Process -Id $GameProcessId
$base=$game.MainModule.BaseAddress.ToInt64()
$handle=[BF2OEU10ReadOnly]::OpenProcess(0x410,$false,$GameProcessId)
if($handle -eq [IntPtr]::Zero){throw "Read-only process access was denied. No elevation or settings change attempted."}
function Read-U10Bytes([Int64]$Address,[int]$Count){
 $b=New-Object byte[] $Count;$got=[UIntPtr]::Zero
 if(-not [BF2OEU10ReadOnly]::ReadProcessMemory($handle,[IntPtr]$Address,$b,[UIntPtr]$Count,[ref]$got) -or $got.ToUInt64() -ne $Count){throw "Diagnostic memory unavailable at the current owner/frame."}
 return ,$b
}
function Read-U10Words([Int64]$Rva,[int]$Count){
 $b=Read-U10Bytes ($base+$Rva) ($Count*4);$w=@();for($i=0;$i -lt $Count;$i++){$w+= [BitConverter]::ToUInt32($b,$i*4)};return ,$w
}
try{
 $identity=Read-U10Words $layout.identityRva 4
 if(($identity -join ",") -ne ($layout.identity -join ",")){throw "This running image is not the matching U10 diagnostic build. Apply U10 and restart by your normal workflow."}
 $cv=Read-U10Words $layout.configRva 2
 if($cv[0] -ne 0x32434642 -or $cv[1] -ne 120){throw "Native configuration identity mismatch; capture stopped."}
 $tag=$Label -replace '[^a-zA-Z0-9_-]','_'
 $file=Join-Path $OutputDirectory ((Get-Date -Format "yyyyMMdd-HHmmss")+"-"+$tag+".jsonl")
 $writer=New-Object System.IO.StreamWriter($file,$false,(New-Object System.Text.UTF8Encoding($false)))
 try{
  $writer.WriteLine((@{event="identity";candidate="U10";nativeSHA256=$layout.nativeSHA256;label=$Label;processId=$GameProcessId;readOnly=$true;seconds=$Seconds;sampleMs=$SampleMs}|ConvertTo-Json -Compress))
  $watch=[Diagnostics.Stopwatch]::StartNew()
  while($watch.Elapsed.TotalSeconds -lt $Seconds){
   $row=[ordered]@{event="sample";elapsedMs=$watch.ElapsedMilliseconds;blocks=[ordered]@{}}
   foreach($block in $layout.blocks){
    try{
     $words=Read-U10Words $block.rva $block.fields.Count;$record=[ordered]@{}
     for($i=0;$i -lt $block.fields.Count;$i++){$record[$block.fields[$i]]=$words[$i]}
     if($block.sequence){$after=(Read-U10Words $block.rva 1)[0];$record["coherent"]=($after -eq $words[0] -and ($after -band 1) -eq 0)}
     $row.blocks[$block.name]=$record
    }catch{$row.blocks[$block.name]=@{unavailable=$true}}
   }
   $writer.WriteLine(($row|ConvertTo-Json -Depth 8 -Compress));$writer.Flush();Start-Sleep -Milliseconds $SampleMs
  }
 }finally{$writer.Dispose()}
 Write-Output ("Saved read-only capture: "+$file)
 & (Join-Path $PSScriptRoot "Summarize-U10Movement.ps1") -Capture $file
}finally{[void][BF2OEU10ReadOnly]::CloseHandle($handle)}
