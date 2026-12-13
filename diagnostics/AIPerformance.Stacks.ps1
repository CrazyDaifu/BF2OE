# On-demand OS sampling only. The caller owns capture duration and calls Stop in
# finally. This file starts no background monitor and changes no sampling period.
$script:BF2AIStackCaptures = @{}
$script:BF2AIStackProfilePath = Join-Path $PSScriptRoot 'AIPerformance.wprp'

function Invoke-BF2AIWpr {
    param([string]$Executable, [string[]]$Arguments)
    $previousErrorAction=$ErrorActionPreference
    try {
        if (-not (Test-Path -LiteralPath $Executable -PathType Leaf)) { throw 'WPR executable is unavailable.' }
        $ErrorActionPreference='Continue'
        $output = & $Executable @Arguments 2>&1 | Out-String
        $code=$LASTEXITCODE
        [pscustomobject]@{ exitCode=$code; output=$output.Substring(0,[Math]::Min(4096,$output.Length)) }
    } catch {
        [pscustomobject]@{ exitCode=-1; output=$_.Exception.Message }
    } finally {
        $ErrorActionPreference=$previousErrorAction
    }
}

function Test-BF2AIStackAdministrator {
    try {
        $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
        $principal = New-Object Security.Principal.WindowsPrincipal($identity)
        return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { return $false }
}

function Write-BF2AIStackMetadata {
    param([object]$Record)
    $temporary = $Record.metadataPath + '.tmp'
    $Record | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $temporary -Encoding utf8
    Move-Item -LiteralPath $temporary -Destination $Record.metadataPath -Force
}

function Start-BF2AIStackCapture {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$OutputDirectory)
    $directory = [IO.Path]::GetFullPath($OutputDirectory)
    $null = New-Item -ItemType Directory -Path $directory -Force
    $ticket = [Guid]::NewGuid().ToString('N')
    $name = 'BF2OE_AI_' + $ticket
    $base = Join-Path $directory ('ai-stacks-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + $ticket.Substring(0,8))
    $record = [pscustomobject]@{
        schema='BF2OE_AI_STACK_CAPTURE_V1'; status='unavailable'; started=$false; stopped=$false
        ticket=$ticket; instance=$name; etlPath=$base+'.etl'; metadataPath=$base+'.json'
        profilePath=$script:BF2AIStackProfilePath; profile='BF2AIStacks.Verbose'
        wprPath=$null; startedUtc=$null; stoppedUtc=$null; reason=$null
        startCommand=$null; startExitCode=$null; startOutput=$null
        stopCommand=$null; stopExitCode=$null; stopOutput=$null; etlBytes=$null; recoveryCommand=$null
        observation='OS sampled CPU stacks, system-wide; select exact PID and lifetime in WPA. No game-memory reads, injection or affinity change.'
        acceptance='Capture availability only; no game hotspot, symbol resolution or performance benefit acceptance.'
    }
    try {
        if (-not (Test-BF2AIStackAdministrator)) {
            $record.reason='WPR CPU stack capture requires an administrator token; CPU/thread counters remain available. No elevation attempted.'
        } elseif (-not (Test-Path -LiteralPath $record.profilePath -PathType Leaf)) {
            $record.reason='The bundled AIPerformance.wprp profile is missing.'
        } else {
            $command = Get-Command wpr.exe -ErrorAction SilentlyContinue
            if ($null -eq $command) {
                $record.reason='Windows Performance Recorder (wpr.exe) is unavailable.'
            } else {
                $record.wprPath=$command.Source
                $arguments=@('-start',($record.profilePath+'!'+$record.profile),'-filemode','-recordtempto',$directory,'-instancename',$name)
                $record.startCommand=$arguments
                # Persist the unique instance before starting, so even an
                # interrupted caller has the exact identity needed to save it.
                Write-BF2AIStackMetadata $record
                $result=Invoke-BF2AIWpr $record.wprPath $arguments
                $record.startExitCode=$result.exitCode; $record.startOutput=$result.output
                if ($result.exitCode -eq 0) {
                    $record.status='recording'; $record.started=$true; $record.startedUtc=[DateTime]::UtcNow.ToString('o')
                    $record.recoveryCommand='wpr.exe -stop "'+$record.etlPath+'" -skipPdbGen -instancename '+$name
                    # Keep the authoritative instance and paths in this module.
                    # A copied/mutated result cannot select another WPR session.
                    $script:BF2AIStackCaptures[$ticket]=[pscustomobject]@{
                        record=$record; instance=$name; executable=$record.wprPath
                        etlPath=$record.etlPath; metadataPath=$record.metadataPath; stopped=$false
                    }
                } else {
                    $record.reason='WPR did not start this instance; no stop or cancel will be issued. See startExitCode/startOutput.'
                }
            }
        }
    } catch {
        $record.reason=$_.Exception.Message
    }
    try { Write-BF2AIStackMetadata $record } catch { Write-Warning ('Stack capture metadata: '+$_.Exception.Message) }
    return $record
}

function Stop-BF2AIStackCapture {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][object]$Capture)
    $ticket=[string]$Capture.ticket
    if (-not $script:BF2AIStackCaptures.ContainsKey($ticket)) {
        if ($Capture.started -eq $false) { return $Capture }
        throw 'Refusing to stop WPR: this module did not successfully start that capture.'
    }
    $owned=$script:BF2AIStackCaptures[$ticket]
    if ([string]$Capture.instance -ne $owned.instance -or [string]$Capture.etlPath -ne $owned.etlPath -or
        [string]$Capture.metadataPath -ne $owned.metadataPath) {
        throw 'Refusing to stop WPR: capture identity or destination was changed.'
    }
    if ($owned.stopped) { return $owned.record }
    $record=$owned.record
    # Only our successfully-started unique instance can reach this command.
    # Never run -cancel, including when start or stop failed.
    $arguments=@('-stop',$owned.etlPath,'BF2OE AI performance capture','-skipPdbGen','-instancename',$owned.instance)
    $record.stopCommand=$arguments
    $result=Invoke-BF2AIWpr $owned.executable $arguments
    $record.stopExitCode=$result.exitCode; $record.stopOutput=$result.output
    if ($result.exitCode -eq 0 -and (Test-Path -LiteralPath $owned.etlPath -PathType Leaf)) {
        $record.status='stopped'; $record.stopped=$true; $owned.stopped=$true
        $record.stoppedUtc=[DateTime]::UtcNow.ToString('o')
        $record.etlBytes=(Get-Item -LiteralPath $owned.etlPath).Length
        $record.reason=$null
    } else {
        $record.status='stop_failed'
        $record.reason='WPR stop/save is unconfirmed. Preserve this instance name and metadata for exact-session recovery; no other session was touched.'
    }
    try { Write-BF2AIStackMetadata $record } catch { Write-Warning ('Stack capture metadata: '+$_.Exception.Message) }
    return $record
}
