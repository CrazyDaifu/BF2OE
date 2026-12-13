param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
. (Join-Path $root 'AIPerformance.Frames.ps1')
if(-not $OutputDirectory){$OutputDirectory=Join-Path (Split-Path $root -Parent) 'temp/ai-r35-feedback-20261103/frame-monitor/fixture'}
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
$script:checks=0
function Assert-Frame($Condition,[string]$Message){if(-not $Condition){throw $Message};$script:checks++;Write-Output ('PASS '+$Message)}
$values=New-Object double[] 1000
for($i=0;$i -lt 999;$i++){$values[$i]=10};$values[999]=100
$stats=Get-Bf2FrameStatistics $values
Assert-Frame ([Math]::Abs($stats.averageFps-(1000000/10090.0)) -lt 0.000001) 'average FPS is reciprocal arithmetic mean of frame durations'
Assert-Frame ([Math]::Abs($stats.low1Fps-(10000/190.0)) -lt 0.000001 -and $stats.low1TailIntervals -eq 10) '1% Low uses mean of slowest ceil(N/100) intervals'
Assert-Frame ($stats.low01Fps -eq 10 -and $stats.low01TailIntervals -eq 1) '0.1% Low uses slowest tail rather than percentile reciprocal'
Assert-Frame ($stats.p99Ms -eq 10 -and $stats.p999Ms -eq 10 -and $stats.maxMs -eq 100) 'frame quantiles use nearest rank'
$short=Get-Bf2FrameStatistics ([double[]]@(10,20,30))
Assert-Frame ($null -eq $short.low1Fps -and $null -eq $short.low01Fps) 'short windows do not manufacture low statistics'
Assert-Frame ($null -eq (Get-Bf2FrameNumber 'NA') -and $null -eq (Get-Bf2FrameNumber 'NaN') -and $null -eq (Get-Bf2FrameNumber 'Infinity')) 'missing and nonfinite metric fields remain unknown'
$frequency=1000000L;$first=1000000L;$identity='134379000000000000';$epoch=[DateTime]'2026-11-03T00:00:00Z'
$cpu=Join-Path $OutputDirectory 'cpu-samples.jsonl';$csv=Join-Path $OutputDirectory 'presentmon.csv'
$samples=@(foreach($second in @(0,10,20,22,40,60)){
    $phase=if($second -ge 22){'error'}else{'running'};$emitted=if($second -ge 22){21}else{$second}
    [pscustomobject]@{utc=$epoch.AddSeconds($second).ToString('o');qpc=[string]($first+$second*$frequency);targetQpc=[string]($first+$second*$frequency);qpcFrequency=[string]$frequency;
        targetPid=1234;targetCreationTicks=$identity;processes=@([pscustomobject]@{pid=1234;creationTicks=$identity;status='available'});
        aiActivity=[pscustomobject]@{status=if($phase -eq 'running'){'available'}else{'unavailable'};reason=if($phase -eq 'running'){$null}else{'state_not_running'};
            serviceStatus=[pscustomobject]@{identityVerified=$true;state=$phase;emittedUtc=$epoch.AddSeconds($emitted).ToString('o');sessionId='fixture_session';generation='g1'}}}
})
($samples|ForEach-Object{$_|ConvertTo-Json -Depth 7 -Compress})|Set-Content -LiteralPath $cpu -Encoding UTF8
$rows=@(foreach($i in 1..600){foreach($stream in @('0x100','0x200')){
    [pscustomobject]@{Application='BF2.exe';ProcessID=1234;SwapChainAddress=$stream;PresentRuntime=if($stream -eq '0x100'){'D3D9'}else{'Other'};
        TimeInQPC=[string]($first+$i*100000);CPUStartQPC=[string]($first+$i*100000-110000);MsBetweenPresents=100;
        MsBetweenAppStart=110;MsCPUBusy=95;MsCPUWait=15}
}})
# Foreign PID, invalid number, duplicate, pre-window and post-window rows.
$rows+=@([pscustomobject]@{ProcessID=7777;SwapChainAddress='0x100';PresentRuntime='D3D9';TimeInQPC=2000000;MsBetweenPresents=100},
    [pscustomobject]@{ProcessID=1234;SwapChainAddress='0x100';PresentRuntime='D3D9';TimeInQPC=2000000;MsBetweenPresents='NaN'},
    $rows[0],
    [pscustomobject]@{ProcessID=1234;SwapChainAddress='0x100';PresentRuntime='D3D9';TimeInQPC=1000001;MsBetweenPresents=100},
    [pscustomobject]@{ProcessID=1234;SwapChainAddress='0x100';PresentRuntime='D3D9';TimeInQPC=62000000;MsBetweenPresents=100})
$rows|Export-Csv -LiteralPath $csv -NoTypeInformation -Encoding UTF8
$result=ConvertFrom-Bf2PresentMonCsv -CsvPath $csv -CpuSamplesPath $cpu -TargetPid 1234 -ExpectedCreation ([long]$identity) -OutputDirectory $OutputDirectory
Assert-Frame ($result.status -eq 'measured' -and $result.excludedRows -eq 5) 'only exact PID, valid, unique, whole-window present intervals are admitted'
$whole=@($result.streams|Where-Object{$_.segment -eq -1})
Assert-Frame ($whole.Count -eq 2 -and $whole[0].present.intervals -eq 600 -and $whole[1].present.intervals -eq 600) 'two swapchains retain independent whole-window statistics'
Assert-Frame ($whole[0].present.averageFps -eq 10 -and $null -eq $whole[0].present.low01Fps) 'captured FPS/low use complete interval population and sample-size rule'
$native=@($whole|Where-Object{$_.runtime -eq 'D3D9'})[0];$vulkan=@($whole|Where-Object{$_.runtime -eq 'Other'})[0]
Assert-Frame ($native.cpuFrame.meanMs -eq 110 -and $native.cpuBusyMeanMs -eq 95 -and $native.cpuWaitMeanMs -eq 15) 'CPU metrics use only their explicit PresentMon fields'
Assert-Frame ($null -eq $vulkan.cpuFrame -and $null -eq $vulkan.cpuBusyMeanMs -and $null -eq $vulkan.cpuWaitMeanMs -and $vulkan.cpuReason) 'Vulkan/Other CPU metrics are unknown even when CSV supplies synthetic zero or numeric fields'
Assert-Frame ($result.segments.Count -eq 2 -and $result.segments[0].endSeconds -eq 21 -and $result.segments[1].phase -eq 'error') '21 second service error splits a 60 second capture at producer event time'
$running=@($result.streams|Where-Object{$_.runtime -eq 'D3D9' -and $_.segment -eq 0})[0]
$errorWindow=@($result.streams|Where-Object{$_.runtime -eq 'D3D9' -and $_.segment -eq 1})[0]
Assert-Frame ($running.present.intervals -eq 210 -and $errorWindow.present.intervals -eq 390) 'running and error windows keep distinct frame populations'
Assert-Frame ((Import-Csv -LiteralPath $result.curvePath).Count -eq 1200 -and (Test-Path -LiteralPath $result.reportPath)) 'full per-frame curve and standalone HTML preview are saved'
$negative=Join-Path $OutputDirectory 'negative';$null=New-Item -ItemType Directory -Path $negative -Force
$missing=ConvertFrom-Bf2PresentMonCsv -CsvPath $csv -CpuSamplesPath $cpu -TargetPid 1234 -ExpectedCreation 99 -OutputDirectory $negative
Assert-Frame ($missing.status -eq 'unknown' -and $missing.streams.Count -eq 0) 'creation mismatch cannot yield aligned frame statistics'
$samples[0].aiActivity.serviceStatus.state='stopped';$samples[0].aiActivity.status='unavailable'
$state=Get-Bf2FrameAiState $samples[0]
Assert-Frame ($state.phase -eq 'stopped') 'identity-verified terminal state is preserved separately from unavailable running counters'
$samples[0].aiActivity.serviceStatus|Add-Member -NotePropertyName precedesCapture -NotePropertyValue $true
$state=Get-Bf2FrameAiState $samples[0]
Assert-Frame ($state.phase -eq 'historical:stopped') 'pre-capture terminal status is labelled historical rather than current runtime evidence'
# A producer boundary inside a 100 ms frame excludes that interval only from phase statistics.
$samples[0].aiActivity.serviceStatus.state='running';$samples[0].aiActivity.status='available';$samples[0].aiActivity.serviceStatus.precedesCapture=$false
foreach($sample in $samples){if($sample.aiActivity.serviceStatus.state -eq 'error'){$sample.aiActivity.serviceStatus.emittedUtc=$epoch.AddSeconds(21.05).ToString('o')}}
($samples|ForEach-Object{$_|ConvertTo-Json -Depth 7 -Compress})|Set-Content -LiteralPath $cpu -Encoding UTF8
$split=ConvertFrom-Bf2PresentMonCsv -CsvPath $csv -CpuSamplesPath $cpu -TargetPid 1234 -ExpectedCreation ([long]$identity) -OutputDirectory $negative
$splitWhole=@($split.streams|Where-Object{$_.runtime -eq 'D3D9' -and $_.segment -eq -1})[0]
$splitCount=($split.streams|Where-Object{$_.runtime -eq 'D3D9' -and $_.segment -ne -1}|ForEach-Object{$_.present.intervals}|Measure-Object -Sum).Sum
Assert-Frame ($splitWhole.present.intervals -eq 600 -and $splitCount -eq 599) 'cross-phase frame stays in whole-window FPS but cannot enter either phase population'
$invalidRows=@($rows|ForEach-Object{$_|Select-Object *});foreach($row in $invalidRows){if($row.PresentRuntime -eq 'D3D9' -and $row.PSObject.Properties['MsCPUWait']){$row.MsCPUWait='NA'}}
$invalidCsv=Join-Path $negative 'missing-cpu.csv';$invalidRows|Export-Csv -LiteralPath $invalidCsv -NoTypeInformation -Encoding UTF8
$missingCpu=ConvertFrom-Bf2PresentMonCsv -CsvPath $invalidCsv -CpuSamplesPath $cpu -TargetPid 1234 -ExpectedCreation ([long]$identity) -OutputDirectory $negative
$missingNative=@($missingCpu.streams|Where-Object{$_.runtime -eq 'D3D9' -and $_.segment -eq -1})[0]
Assert-Frame ($missingCpu.status -eq 'measured' -and $null -eq $missingNative.cpuFrame -and $missingNative.present.averageFps -eq 10) 'missing CPU fields preserve real frame statistics without substituting present interval as CPU time'
$source=Get-Content -LiteralPath (Join-Path $root 'AIPerformance.Frames.ps1') -Raw
Assert-Frame ($source -notmatch 'restart_as_admin|\.Kill\(' -and $source -match "BF2OE_Frames_" -and $source -match 'terminate_after_timed') 'capture is bounded and uses a unique ETW session without elevation or forced process killing'
[pscustomobject]@{checks=$script:checks;scope='Owned offline CSV/JSON fixtures only; no game, VM read, realtime ETW capture or AI service started.'}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $OutputDirectory 'result.json') -Encoding UTF8
Write-Output ('PASS '+$script:checks+' frame-monitor checks')
