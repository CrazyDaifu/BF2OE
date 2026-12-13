[CmdletBinding()]
param(
    [int]$TargetPid = 0,
    [long]$ExpectedCreation = 0,
    [ValidateRange(10,300)][int]$Seconds = 30,
    [ValidateRange(1,10)][int]$IntervalSeconds = 2,
    [string]$Label = 'unlabelled',
    [string]$OutputDirectory,
    [string]$CancellationPath,
    [string]$CollisionExePath,
    [int]$CollisionRva = 0,
    [int]$CollisionRawOffset = 0,
    [int]$CollisionImageSize = 0,
    [int]$CollisionCandidateRva = 0,
    [int]$CollisionCandidateRawOffset = 0,
    [ValidateSet('en','zh')][string]$ReportLanguage = 'zh',
    [switch]$Stacks,
    [switch]$Frames
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $PSScriptRoot 'AIPerformance.Cpu.ps1')
. (Join-Path $PSScriptRoot 'AIPerformance.Stacks.ps1')
. (Join-Path $PSScriptRoot 'AIPerformance.Frames.ps1')
. (Join-Path $PSScriptRoot 'AIPerformance.Collision.ps1')
if ($TargetPid -eq 0) {
    $games = @(Get-Process -Name BF2 -ErrorAction SilentlyContinue)
    try {
        if ($games.Count -ne 1) { throw 'Select one running BF2 process with -TargetPid.' }
        $TargetPid = $games[0].Id
        $ExpectedCreation = $games[0].StartTime.ToUniversalTime().ToFileTimeUtc()
    } finally { foreach ($game in $games) { $game.Dispose() } }
}
if ($TargetPid -le 0 -or $ExpectedCreation -le 0) { throw 'An exact process PID and creation time are required.' }
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $folder = [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffZ') + '_' + $TargetPid
    $OutputDirectory = Join-Path $env:LOCALAPPDATA ('BF2OE\AIPerformance\' + $folder)
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
foreach($name in @('capture.json','cpu-samples.jsonl','presentmon.csv')){
    if(Test-Path -LiteralPath (Join-Path $OutputDirectory $name)){throw 'Capture output already contains data; choose a new output directory.'}
}
$manifestPath = Join-Path $OutputDirectory 'capture.json'
$record = [ordered]@{
    schema='BF2OE_AI_PERFORMANCE_CAPTURE_V1'; status='starting'; pid=$TargetPid;
    creationTicks=[string]$ExpectedCreation; label=$Label; labelSource='user';
    startedUtc=[DateTime]::UtcNow.ToString('o'); requestedSeconds=$Seconds; intervalSeconds=$IntervalSeconds;
    stacksRequested=[bool]$Stacks;framesRequested=[bool]$Frames;cpu=$null;stacks=$null;frames=$null;collision=$null;error=$null;
    scope='OS CPU counters, AI telemetry, optional ETW/PresentMon and integrated collision diagnostic counters. Collision collection reads PE headers, the 512-byte batch block and optional 160-byte candidate block; writes only batch enable/generation and restores enable on stop; no injection, suspension, gameplay settings or file changes'
}
function Save-Capture {
    $temporary = $manifestPath + '.tmp'
    $record | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $temporary -Encoding UTF8
    Move-Item -LiteralPath $temporary -Destination $manifestPath -Force
}
$trace = $null
$frameCapture=$null
$collisionCapture=$null
Save-Capture
try {
    if ($Stacks) {
        $trace = Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
        $record.stacks = $trace
    }
    if($Frames){$frameCapture=Start-Bf2FrameCapture -TargetPid $TargetPid -ExpectedCreation $ExpectedCreation -OutputDirectory $OutputDirectory -Seconds $Seconds -ReportLanguage $ReportLanguage;$record.frames=$frameCapture}
    if($CollisionRva -gt 0 -and -not [string]::IsNullOrWhiteSpace($CollisionExePath)){
        try {$collisionCapture=Start-Bf2CollisionCapture -TargetPid $TargetPid -ExpectedCreation $ExpectedCreation -ExePath $CollisionExePath -Rva $CollisionRva -RawOffset $CollisionRawOffset -ImageSize $CollisionImageSize -CandidateRva $CollisionCandidateRva -CandidateRawOffset $CollisionCandidateRawOffset;$record.collision=$collisionCapture}
        catch {$record.collision=[pscustomobject]@{status='unavailable';reason=$_.Exception.Message}}
    }
    $record.status = 'sampling'
    Save-Capture
    $record.cpu = Invoke-Bf2AiCpuCapture -TargetPid $TargetPid -ExpectedCreation $ExpectedCreation `
        -OutputDirectory $OutputDirectory -Seconds $Seconds -IntervalSeconds $IntervalSeconds `
        -Label $Label -CancellationPath $CancellationPath
    $cpuStatus=[string]$record.cpu.status
    if ($cpuStatus -in @('target-unavailable','target-identity-changed')) {
        $record.status='failed'
        $record.error='CPU sampling target unavailable or its creation identity changed: ' + $cpuStatus
    } elseif ($cpuStatus -eq 'cancelled') { $record.status='cancelled'
    } elseif ($cpuStatus -eq 'target-exited') { $record.status='target-exited'
    } elseif (@($record.cpu.processes).Count -eq 0) {
        $record.status='failed'
        $record.error='No valid CPU intervals were captured.'
    } else { $record.status='complete' }
} catch {
    $record.status = 'failed'
    $record.error = $_.Exception.Message
} finally {
    if($null -ne $collisionCapture){
        try {$record.collision=Stop-Bf2CollisionCapture -Session $collisionCapture -OutputDirectory $OutputDirectory}
        catch {$record.collision=[pscustomobject]@{status='unavailable';reason=$_.Exception.Message}}
    }
    if($null -ne $frameCapture){
        try {$record.frames=Stop-Bf2FrameCapture -Capture $frameCapture -CpuSamplesPath (Join-Path $OutputDirectory 'cpu-samples.jsonl')}
        catch {$record.frames=[pscustomobject]@{status='failed';reason=$_.Exception.Message}}
    }
    if ($null -ne $trace) {
        try { $record.stacks = Stop-BF2AIStackCapture -Capture $trace }
        catch { $record.stacks = @{ status='stop_failed'; reason=$_.Exception.Message; instance=$trace.instance } }
        if ($record.stacks.status -eq 'stop_failed' -and $record.status -ne 'failed') {
            $record.status='partial'
            $record.error='CPU data is saved, but WPR stop/save is unconfirmed. See the exact recovery command in the stack metadata.'
        }
    }
    $record['endedUtc'] = [DateTime]::UtcNow.ToString('o')
    Save-Capture
}
Write-Output $manifestPath
if ($record.status -eq 'failed') { exit 1 }
if ($record.status -eq 'partial') { exit 2 }
exit 0
