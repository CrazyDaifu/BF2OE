param([string]$OutputDirectory=(Join-Path $PSScriptRoot '../../temp/ai-monitor-r22-20261030/cpu'))
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Cpu.ps1')
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
$testRoot=[IO.Path]::GetFullPath($OutputDirectory)
$source=Join-Path $testRoot 'OwnCpu.cs';$helper=Join-Path $testRoot 'OwnCpu.exe'
@'
using System;
using System.Diagnostics;
using System.Threading;
class OwnCpu {
 static void Main(string[] args) {
  var done=new ManualResetEvent(false); var watch=Stopwatch.StartNew(); double seconds=double.Parse(args[0]);
  Thread busy=new Thread(delegate(){double v=1;while(!done.WaitOne(0)){for(int i=0;i<10000;i++)v=Math.Sqrt(v+i);}});
  busy.Start();while(watch.Elapsed.TotalSeconds<seconds)Thread.Sleep(10);done.Set();busy.Join();
 }
}
'@ | Set-Content -LiteralPath $source -Encoding ascii
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:exe /platform:x64 "/out:$helper" $source
if($LASTEXITCODE){throw 'Owned helper compile failed'}
$checks=New-Object Collections.Generic.List[string]
function Check($condition,[string]$name) {if(-not $condition){throw ('FAIL '+$name)};$checks.Add($name);Write-Output ('PASS '+$name)}
function New-Output([string]$name) {
    $path=Join-Path $testRoot ($name+'-'+[Guid]::NewGuid().ToString('N'));return $path
}
$child=Start-Process -FilePath $helper -ArgumentList '5' -WindowStyle Hidden -PassThru
try {
    $creation=$child.StartTime.ToUniversalTime().ToFileTimeUtc()
    $result=Invoke-Bf2AiCpuCapture -TargetPid $child.Id -ExpectedCreation $creation -OutputDirectory (New-Output 'cpu') -Seconds 3 -IntervalSeconds 1 -SessionRoot (Join-Path $testRoot 'no-ai-session') -Label 'owned CPU helper'
    Check ($result.status -eq 'completed') 'controlled process completes requested capture'
    $cpu=@($result.processes|Where-Object{$_.role -eq 'bf2'})[0]
    Check ($null -ne $cpu -and $cpu.averageCoreEquivalents -gt 0.01 -and $cpu.averageCoreEquivalents -lt 1.5) 'one busy owned thread measured in logical-core equivalents'
    Check (@($result.hottestThreads).Count -gt 0) 'hottest surviving threads retained'
    Check ((Get-Content -LiteralPath $result.samplesPath|Measure-Object -Line).Lines -ge 3) 'bounded interval samples persisted'
    Check ($result.collectorCpuSeconds -ge 0) 'collector overhead retained'
    $mismatch=Invoke-Bf2AiCpuCapture -TargetPid $child.Id -ExpectedCreation ($creation+1) -OutputDirectory (New-Output 'mismatch') -Seconds 2 -IntervalSeconds 1 -SessionRoot (Join-Path $testRoot 'no-ai-session')
    Check ($mismatch.status -eq 'target-identity-changed' -and $mismatch.samples -eq 0) 'PID identity mismatch never produces CPU attribution'
} finally {$child.WaitForExit(7000)|Out-Null;$child.Dispose()}
$short=Start-Process -FilePath $helper -ArgumentList '1' -WindowStyle Hidden -PassThru
try {
    $exitResult=Invoke-Bf2AiCpuCapture -TargetPid $short.Id -ExpectedCreation $short.StartTime.ToUniversalTime().ToFileTimeUtc() -OutputDirectory (New-Output 'exit') -Seconds 4 -IntervalSeconds 1 -SessionRoot (Join-Path $testRoot 'no-ai-session')
    Check ($exitResult.targetExited -and $exitResult.status -eq 'target-exited') 'target exit returns a normal terminal report'
} finally {$short.WaitForExit(4000)|Out-Null;$short.Dispose()}
$cancel=New-Output 'cancel.marker';[IO.File]::WriteAllText($cancel,'cancel')
$own=[Diagnostics.Process]::GetCurrentProcess()
try {
    $cancelResult=Invoke-Bf2AiCpuCapture -TargetPid $own.Id -ExpectedCreation $own.StartTime.ToUniversalTime().ToFileTimeUtc() -OutputDirectory (New-Output 'cancelled') -Seconds 2 -CancellationPath $cancel
    Check ($cancelResult.status -eq 'cancelled' -and -not $cancelResult.targetExited) 'cancellation is distinct from game exit'
} finally {$own.Dispose()}
$before=[pscustomobject]@{Pid=42;CreationTicks=1L;UserTicks=100L;KernelTicks=100L;MonotonicTicks=100L;Threads=@();Status='available';Error=0;ImagePath='';MissingThreads=0}
$after=[pscustomobject]@{Pid=42;CreationTicks=2L;UserTicks=1000L;KernelTicks=1000L;MonotonicTicks=10000L;Threads=@();Status='available';Error=0;ImagePath='';MissingThreads=0}
$reused=ConvertTo-Bf2AiCpuDelta $after $before 'unknown'
Check ($null -eq $reused.coreEquivalents) 'same PID with a new creation does not bridge process counters'
$roleSource=Join-Path $testRoot 'RoleTree.cs';$roleHelper=Join-Path $testRoot 'RoleTree.exe'
@'
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
class RoleTree {
 static string Identity(Process p) { return "{\"pid\":"+p.Id+",\"creation_ticks\":"+p.StartTime.ToUniversalTime().ToFileTimeUtc()+"}"; }
 static Process Start(string path,string args) { return Process.Start(new ProcessStartInfo(path,args){UseShellExecute=false,CreateNoWindow=true}); }
 static void Main(string[] args) {
  if(args[0]=="leaf"){Thread.Sleep(4500);return;}
  string folder=args[1], exe=Process.GetCurrentProcess().MainModule.FileName;
  if(args[0]=="supervisor") {
   using(var p=Start(exe,"lane \""+folder+"\"")) {
    File.WriteAllText(Path.Combine(folder,"supervisor.json"),Identity(Process.GetCurrentProcess()));p.WaitForExit();
   }
  } else {
   using(var a=Start(Path.Combine(folder,"observer_timed.exe"),"leaf"))
   using(var b=Start(Path.Combine(folder,"local_worker.exe"),"leaf")) {
    File.WriteAllText(Path.Combine(folder,"lane.json"),Identity(Process.GetCurrentProcess()));a.WaitForExit();b.WaitForExit();
   }
  }
 }
}
'@ | Set-Content -LiteralPath $roleSource -Encoding ascii
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:exe /platform:x64 "/out:$roleHelper" $roleSource
if($LASTEXITCODE){throw 'Role fixture compile failed'}
$roleFolder=New-Output 'roles';$null=New-Item -ItemType Directory -Path $roleFolder
Copy-Item -LiteralPath $roleHelper -Destination (Join-Path $roleFolder 'observer_timed.exe')
Copy-Item -LiteralPath $roleHelper -Destination (Join-Path $roleFolder 'local_worker.exe')
$tree=Start-Process -FilePath $roleHelper -ArgumentList @('supervisor',('"'+$roleFolder+'"')) -WindowStyle Hidden -PassThru
try {
    $ready=Join-Path $roleFolder 'lane.json';$deadline=[DateTime]::UtcNow.AddSeconds(3)
    while(-not (Test-Path -LiteralPath $ready) -and [DateTime]::UtcNow -lt $deadline){Start-Sleep -Milliseconds 30}
    $supervisor=Get-Content -LiteralPath (Join-Path $roleFolder 'supervisor.json') -Raw|ConvertFrom-Json
    $controller=Get-Content -LiteralPath $ready -Raw|ConvertFrom-Json
    $own=[Diagnostics.Process]::GetCurrentProcess()
    try {
        $creation=$own.StartTime.ToUniversalTime().ToFileTimeUtc()
        $sessionRoot=Join-Path $roleFolder 'sessions-fixture'
        $generation=Join-Path $sessionRoot ($own.Id.ToString()+'_'+$creation.ToString()+'\sessions\g0000000000000001_0000000000000001')
        $null=New-Item -ItemType Directory -Path (Join-Path $generation 'local') -Force
        @{pid=$own.Id;creation_ticks=$creation;controller=$supervisor}|ConvertTo-Json -Depth 4|Set-Content -LiteralPath (Join-Path $generation 'SESSION.json') -Encoding utf8
        $controller|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $generation 'local/PUBLISHER_IDENTITY.json') -Encoding utf8
        @{local=@{pid=$controller.pid}}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $generation 'CHILDREN.json') -Encoding utf8
        $roles=Get-Bf2AiCaptureRoles -TargetPid $own.Id -ExpectedCreation $creation -SessionRoot $sessionRoot
        $names=@($roles.roles|ForEach-Object{$_.role})
        Check (@('bf2','watcher-supervisor','local.controller','local.native-owner','local.worker'|Where-Object{$_ -notin $names}).Count -eq 0) 'live role discovery covers supervisor controller native owner and worker'
        $controller.creation_ticks=[long]$controller.creation_ticks+1
        $controller|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $generation 'local/PUBLISHER_IDENTITY.json') -Encoding utf8
        $roles=Get-Bf2AiCaptureRoles -TargetPid $own.Id -ExpectedCreation $creation -SessionRoot $sessionRoot
        $lane=@($roles.roles|Where-Object{$_.role -eq 'local.controller'})[0]
        Check ($lane.proof -eq 'CHILDREN PID plus live supervisor ancestry') 'PID-only CHILDREN uses verified live parent creation instead of stale publisher identity'
    } finally {$own.Dispose()}
} finally {$tree.WaitForExit(8000)|Out-Null;$tree.Dispose()}
$report=[pscustomobject]@{status='PASS';scope='owned OS process/thread samples only; no BF2 access';count=$checks.Count;checks=@($checks)}
$report|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $testRoot 'RESULT.json') -Encoding utf8
