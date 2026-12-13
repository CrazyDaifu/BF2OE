param([string]$OutputDirectory)
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $OutputDirectory) { $OutputDirectory=Join-Path $root 'temp/ai-monitor-r22-20261030/stacks/fixture' }
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
. (Join-Path (Split-Path $PSScriptRoot -Parent) 'AIPerformance.Stacks.ps1')
$script:checks=0
function Assert-Check([bool]$Condition,[string]$Message) {
    if (-not $Condition) { throw $Message }
    $script:checks++; Write-Output ('PASS '+$Message)
}

# Real tool/profile parsing, no tracing session is started.
$profileArgument=$script:BF2AIStackProfilePath+'!BF2AIStacks.Verbose'
$profileResult=Invoke-BF2AIWpr (Get-Command wpr.exe).Source @('-profiledetails',$profileArgument)
$details=$profileResult.output
Assert-Check ($profileResult.exitCode -eq 0) 'real WPR accepts the bundled custom profile'
Assert-Check ($details -match 'SampledProfile' -and $details -match 'System Stacks') 'profile includes sampled CPU stacks'
Assert-Check ($details -match '256' -and $details -match '64') 'profile retains 16 MiB collector buffers'
$details | Set-Content -LiteralPath (Join-Path $OutputDirectory 'profiledetails.txt') -Encoding utf8

$script:admin=$false; $script:startCode=0; $script:stopCode=0
$script:commands=New-Object 'System.Collections.Generic.List[object]'
$script:markers=New-Object 'System.Collections.Generic.List[string]'
function Test-BF2AIStackAdministrator { return $script:admin }
function Invoke-BF2AIWpr {
    param([string]$Executable,[string[]]$Arguments)
    $null=$script:commands.Add([pscustomobject]@{ executable=$Executable; arguments=$Arguments })
    if ($Arguments[0] -eq '-start') { return [pscustomobject]@{ exitCode=$script:startCode; output='owned fake start' } }
    if ($Arguments[0] -eq '-stop') {
        if ($script:stopCode -eq 0) {
            # This is explicitly a CLI fixture marker, not an ETL acceptance.
            [IO.File]::WriteAllText($Arguments[1],'OWNED CLI FIXTURE ONLY; NOT AN ETL TRACE')
            $null=$script:markers.Add($Arguments[1])
        }
        return [pscustomobject]@{ exitCode=$script:stopCode; output='owned fake stop' }
    }
    throw 'Unexpected WPR command'
}

$unavailable=Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
Assert-Check ($unavailable.status -eq 'unavailable' -and -not $unavailable.started) 'non-administrator result is explicitly unavailable'
Assert-Check ($script:commands.Count -eq 0) 'no WPR command or elevation when privilege is missing'
$null=Stop-BF2AIStackCapture $unavailable
Assert-Check ($script:commands.Count -eq 0) 'unavailable capture cannot cause a stop command'

$script:admin=$true; $script:startCode=5
$failed=Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
$afterStartFailure=$script:commands.Count
$null=Stop-BF2AIStackCapture $failed
Assert-Check ($failed.status -eq 'unavailable' -and $script:commands.Count -eq $afterStartFailure) 'failed start never attempts stop or cancellation'

$script:startCode=0
$capture=Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
$start=$script:commands[$script:commands.Count-1].arguments
Assert-Check ($capture.started -and $capture.status -eq 'recording') 'successful owned instance starts'
Assert-Check ($start[$start.Length-2] -eq '-instancename' -and $start[-1] -eq $capture.instance) 'start uses exclusive instance as the final parameter'
Assert-Check ($start -contains '-filemode' -and -not ($start -contains '-setprofint')) 'file-mode recording does not change sampling interval'

$copy=$capture | Select-Object *
$copy.instance='UnrelatedWprSession'
$count=$script:commands.Count; $refused=$false
try { $null=Stop-BF2AIStackCapture $copy } catch { $refused=$true }
Assert-Check ($refused -and $script:commands.Count -eq $count) 'changed instance is refused without touching WPR'
$foreign=[pscustomobject]@{ ticket='not-owned'; instance='other'; started=$true }
$refused=$false
try { $null=Stop-BF2AIStackCapture $foreign } catch { $refused=$true }
Assert-Check ($refused -and $script:commands.Count -eq $count) 'foreign capture ticket is refused'

$stopped=Stop-BF2AIStackCapture $capture
$stop=$script:commands[$script:commands.Count-1].arguments
Assert-Check ($stopped.status -eq 'stopped' -and $stopped.etlBytes -gt 0) 'successful stop saves owned fixture output and metadata'
Assert-Check ($stop[-2] -eq '-instancename' -and $stop[-1] -eq $capture.instance) 'stop retains exact owned instance as final parameter'
$count=$script:commands.Count; $null=Stop-BF2AIStackCapture $capture
Assert-Check ($script:commands.Count -eq $count) 'second stop is idempotent'

$capture=Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
$script:stopCode=5
$failedStop=Stop-BF2AIStackCapture $capture
Assert-Check ($failedStop.status -eq 'stop_failed' -and $failedStop.recoveryCommand.Contains($capture.instance)) 'stop failure preserves exact instance recovery command'
$script:stopCode=0
$recovered=Stop-BF2AIStackCapture $capture
Assert-Check ($recovered.status -eq 'stopped') 'same owned capture can retry saving after stop failure'

$capture=$null; $interrupted=$false
try {
    $capture=Start-BF2AIStackCapture -OutputDirectory $OutputDirectory
    throw 'synthetic interruption'
} catch { $interrupted=$true }
finally { if ($null -ne $capture) { $capture=Stop-BF2AIStackCapture $capture } }
Assert-Check ($interrupted -and $capture.stopped) 'caller finally saves capture after an interrupted collection'
Assert-Check (-not (@($script:commands | Where-Object { $_.arguments -contains '-cancel' }).Count)) 'no execution path cancels a WPR recording'

foreach ($marker in $script:markers) {
    if ([IO.File]::ReadAllText($marker) -ne 'OWNED CLI FIXTURE ONLY; NOT AN ETL TRACE') { throw 'Fixture marker changed; refusing cleanup' }
    [IO.File]::Delete($marker)
}

[pscustomobject]@{ status='PASS'; checks=$script:checks;
    scope='Real WPR profile parsing plus owned CLI fixtures; no ETW recording or game profiling';
    actualAdministrator=$false; nativeTraceStarted=$false } | ConvertTo-Json |
    Set-Content -LiteralPath (Join-Path $OutputDirectory 'RESULT.json') -Encoding utf8
Write-Output ('STACK_CAPTURE_CHECKS='+$script:checks)
