# Optional, on-demand PresentMon ETW capture. No injected game code or service installation.
$script:Bf2FrameCaptures=@{}
$script:Bf2PresentMonName='PresentMon-2.3.1-x64.exe'

function Get-Bf2FrameNumber($Value) {
    $number=0.0
    if([double]::TryParse([string]$Value,[Globalization.NumberStyles]::Float,[Globalization.CultureInfo]::InvariantCulture,[ref]$number) -and
        -not [double]::IsNaN($number) -and -not [double]::IsInfinity($number)){return $number}
    return $null
}
function Get-Bf2FrameUtcText($Value) {
    if($Value -is [DateTime]){return $Value.ToUniversalTime().ToString('o')}
    if($Value -is [DateTimeOffset]){return $Value.ToString('o')}
    return [string]$Value
}
function Quote-Bf2FrameArgument([string]$Value) {
    # Paths here are generated internally and cannot contain quotes.
    if($Value.Contains('"')){throw 'Invalid quote in frame capture path.'}
    return '"'+$Value+'"'
}
function Add-Bf2FrameLossWarning([string]$Html,[ValidateSet('en','zh')][string]$ReportLanguage='zh') {
    if($ReportLanguage -eq 'en'){$heading='<h1>BF2OE frame time</h1>';$warning='<p style="color:#ffb889">ETW events were lost or the queue overflowed. Frame samples are incomplete; FPS, Low and percentiles cannot represent the full window. See presentmon.log.</p>'}
    else{$heading='<h1>BF2OE 帧时间</h1>';$warning='<p style="color:#ffb889">ETW 事件丢失或队列溢出：以下帧样本不完整，FPS / Low / 分位数不可用作完整窗口结论。详情见 presentmon.log。</p>'}
    return $Html.Replace($heading,$heading+$warning)
}
function Start-Bf2FrameCapture {
    param([int]$TargetPid,[long]$ExpectedCreation,[string]$OutputDirectory,[int]$Seconds,[ValidateSet('en','zh')][string]$ReportLanguage='zh')
    $record=[pscustomobject]@{schema='BF2OE_FRAME_CAPTURE_V1';status='unavailable';reason=$null;
        targetPid=$TargetPid;targetCreationTicks=[string]$ExpectedCreation;version='2.3.1';
        sessionName=('BF2OE_Frames_'+[Guid]::NewGuid().ToString('N'));startedUtc=$null;endedUtc=$null;
        csvPath=(Join-Path $OutputDirectory 'presentmon.csv');logPath=(Join-Path $OutputDirectory 'presentmon.log');
        exitCode=$null;command=$null;stopExitCode=$null;summary=$null;eventsLost=$null;buffersLost=$null;overflowedPresents=$null;recoveryCommand=$null}
    try {
        if(-not [Environment]::Is64BitOperatingSystem -or [Environment]::OSVersion.Version -lt [Version]'10.0'){
            $record.reason='Optional PresentMon capture requires 64-bit Windows 10 or later; base CPU sampling remains available.';return $record
        }
        $executable=Join-Path $PSScriptRoot $script:Bf2PresentMonName
        if(-not (Test-Path -LiteralPath $executable)){$record.reason='Bundled PresentMon executable is missing.';return $record}
        # Keep the target process handle open for this capture, preventing PID reuse.
        $target=[Diagnostics.Process]::GetProcessById($TargetPid)
        try {
            if($target.StartTime.ToUniversalTime().ToFileTimeUtc() -ne $ExpectedCreation -or $target.HasExited){throw 'Target PID/creation identity changed before frame capture.'}
            $null=$target.Handle
        } catch {$target.Dispose();throw}
        $arguments='--process_id '+$TargetPid+' --output_file '+(Quote-Bf2FrameArgument $record.csvPath)+
            ' --session_name '+$record.sessionName+' --qpc_time --no_console_stats --no_track_input --no_track_gpu --timed '+$Seconds+' --terminate_after_timed --terminate_on_proc_exit'
        $record.command=$arguments
        $info=New-Object Diagnostics.ProcessStartInfo($executable,$arguments)
        $info.UseShellExecute=$false;$info.CreateNoWindow=$true
        $info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
        $process=New-Object Diagnostics.Process
        $process.StartInfo=$info
        try {if(-not $process.Start()){throw 'PresentMon did not start.'}}
        catch {$process.Dispose();$target.Dispose();throw}
        # Drain both pipes concurrently: even --help writes enough stderr to
        # block a child when stdout is read first. No extra polling loop.
        $stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
        $record.startedUtc=[DateTime]::UtcNow.ToString('o');$record.status='recording'
        $record.recoveryCommand='"'+$executable+'" --session_name '+$record.sessionName+' --terminate_existing_session'
        $script:Bf2FrameCaptures[$record.sessionName]=[pscustomobject]@{record=$record;process=$process;target=$target;executable=$executable;stdout=$stdout;stderr=$stderr;stopped=$false;reportLanguage=$ReportLanguage}
    } catch {$record.reason=$_.Exception.Message}
    return $record
}
function Stop-Bf2FrameCapture {
    param([object]$Capture,[string]$CpuSamplesPath)
    if(-not $script:Bf2FrameCaptures.ContainsKey([string]$Capture.sessionName)){return $Capture}
    $owned=$script:Bf2FrameCaptures[$Capture.sessionName];$record=$owned.record
    if(-not [object]::ReferenceEquals($Capture,$record)){throw 'Frame capture identity was changed.'}
    if($owned.stopped){return $record}
    try {
        if(-not $owned.process.HasExited){
            # Stop only our random session, allowing PresentMon to flush its CSV.
            $stop=New-Object Diagnostics.Process
            $stop.StartInfo=New-Object Diagnostics.ProcessStartInfo($owned.executable,('--session_name '+$record.sessionName+' --terminate_existing_session'))
            $stop.StartInfo.UseShellExecute=$false;$stop.StartInfo.CreateNoWindow=$true
            try {if($stop.Start() -and $stop.WaitForExit(5000)){$record.stopExitCode=$stop.ExitCode}}
            finally {$stop.Dispose()}
        }
        if(-not $owned.process.WaitForExit(5000)){
            $record.status='stop_failed';$record.reason='PresentMon has not exited; use this capture session recovery command. No process was killed.'
            return $record
        }
        $record.exitCode=$owned.process.ExitCode
        $log=$owned.stdout.Result+$owned.stderr.Result
        [IO.File]::WriteAllText($record.logPath,$log,(New-Object Text.UTF8Encoding($false)))
        $record.status=if($record.exitCode -eq 0){'stopped'}else{'unavailable'}
        $record.eventsLost=0;$record.buffersLost=0;$record.overflowedPresents=0
        if($log -match '(\d+) ETW events were lost'){$record.eventsLost=[long]$matches[1]}
        if($log -match '(\d+) ETW buffers were lost'){$record.buffersLost=[long]$matches[1]}
        if($log -match '(\d+) overflowed present events'){$record.overflowedPresents=[long]$matches[1]}
        if($record.exitCode -ne 0){$record.reason='PresentMon failed; see presentmon.log (for example ETW access denied). CPU capture is independent.'}
        if(Test-Path -LiteralPath $record.csvPath){
            $record.summary=ConvertFrom-Bf2PresentMonCsv -CsvPath $record.csvPath -CpuSamplesPath $CpuSamplesPath -TargetPid $record.targetPid -ExpectedCreation ([long]$record.targetCreationTicks) -OutputDirectory ([IO.Path]::GetDirectoryName($record.csvPath)) -ReportLanguage $owned.reportLanguage
            if($record.eventsLost -or $record.buffersLost -or $record.overflowedPresents){
                $record.status='partial';$record.summary.status='partial';$record.summary.reason='PresentMon reported lost/overflowed ETW events; frame populations are incomplete. See capture.json and presentmon.log.'
                $record.summary|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path ([IO.Path]::GetDirectoryName($record.csvPath)) 'frame-summary.json') -Encoding UTF8
                if(Test-Path -LiteralPath $record.summary.reportPath){
                    $html=[IO.File]::ReadAllText($record.summary.reportPath)
                    $html=Add-Bf2FrameLossWarning $html $owned.reportLanguage
                    [IO.File]::WriteAllText($record.summary.reportPath,$html,(New-Object Text.UTF8Encoding($false)))
                }
            }
            if($record.summary.status -ne 'measured'){$record.reason=$record.summary.reason}
        } elseif(-not $record.reason){$record.reason='PresentMon produced no CSV; FPS and CPU frame metrics are unknown.'}
        $owned.stopped=$true;$owned.process.Dispose()
    } catch {$record.status='failed';$record.reason=$_.Exception.Message}
    finally {$owned.target.Dispose();$record.endedUtc=[DateTime]::UtcNow.ToString('o')}
    return $record
}

function Get-Bf2FrameStatistics([double[]]$Values) {
    $sorted=@($Values|Sort-Object);$count=$sorted.Count
    if(-not $count){return $null}
    $sum=0.0;foreach($value in $sorted){$sum+=$value}
    $low1=$null;$low01=$null;$tail1=0;$tail01=0
    if($count -ge 100){$tail1=[int][Math]::Ceiling($count*0.01);$tail=0.0;for($i=$count-$tail1;$i -lt $count;$i++){$tail+=$sorted[$i]};$low1=1000.0*$tail1/$tail}
    if($count -ge 1000){$tail01=[int][Math]::Ceiling($count*0.001);$tail=0.0;for($i=$count-$tail01;$i -lt $count;$i++){$tail+=$sorted[$i]};$low01=1000.0*$tail01/$tail}
    [pscustomobject]@{intervals=$count;durationSeconds=$sum/1000;meanMs=$sum/$count;averageFps=1000.0*$count/$sum;
        low1Fps=$low1;low01Fps=$low01;low1TailIntervals=$tail1;low01TailIntervals=$tail01;
        p50Ms=$sorted[[int][Math]::Ceiling($count*0.5)-1];p95Ms=$sorted[[int][Math]::Ceiling($count*0.95)-1];
        p99Ms=$sorted[[int][Math]::Ceiling($count*0.99)-1];p999Ms=$sorted[[int][Math]::Ceiling($count*0.999)-1];maxMs=$sorted[-1]}
}
function Get-Bf2FrameAiState($Sample) {
    $activity=$Sample.aiActivity;$service=$activity.serviceStatus
    $phase='unknown';$session=$null;$generation=$null;$stamp=$Sample.utc
    if($service -and $service.identityVerified -eq $true){
        $phase=[string]$service.state;$session=[string]$service.sessionId;$generation=[string]$service.generation
        $stamp=$service.emittedUtc
        if($phase -eq 'running' -and $activity.status -ne 'available'){$phase='unknown:'+([string]$activity.reason);$stamp=$Sample.utc}
        elseif($service.precedesCapture -eq $true){$phase='historical:'+$phase;$stamp=$Sample.utc}
    } elseif($activity){$phase='unknown:'+([string]$activity.reason)}
    [pscustomobject]@{phase=$phase;sessionId=$session;generation=$generation;utc=$stamp;key=(@($session,$generation,$phase)-join '|')}
}
function ConvertFrom-Bf2PresentMonCsv {
    [CmdletBinding()]
    param([string]$CsvPath,[string]$CpuSamplesPath,[int]$TargetPid,[long]$ExpectedCreation,[string]$OutputDirectory,[ValidateSet('en','zh')][string]$ReportLanguage='zh')
    Set-StrictMode -Off
    $summary=[pscustomobject]@{schema='BF2OE_FRAME_SUMMARY_V1';status='unknown';reason=$null;targetPid=$TargetPid;
        targetCreationTicks=[string]$ExpectedCreation;source='Intel PresentMon 2.3.1 standalone ETW CSV';
        metric='Application present intervals (MsBetweenPresents), including presents not displayed; not display FPS or pure CPU execution time';
        lowDefinition='1000 / mean of slowest ceil(N*0.01) or ceil(N*0.001) frame intervals; requires N>=100 or N>=1000. Quantiles use nearest rank.';
        cpuDefinition='MsBetweenAppStart, MsCPUBusy and MsCPUWait are PresentMon wall-time estimates around Present, not OS CPU execution time. Runtime Other (including Vulkan/DXVK) is unknown because runtime boundaries are not instrumented.';
        alignment='Whole intervals must lie inside the exact target CPU capture QPC endpoints. AI phase changes use identity-verified producer emittedUtc mapped through the observing CPU QPC/UTC pair; unknown telemetry and phase boundaries split intervals. No swapchains are merged.';
        qpcFrequency=$null;firstQpc=$null;lastQpc=$null;streams=@();segments=@();excludedRows=0;curvePath=(Join-Path $OutputDirectory 'frame-times.csv');reportPath=(Join-Path $OutputDirectory 'frames.html')}
    $samples=@()
    if(Test-Path -LiteralPath $CpuSamplesPath){
        foreach($line in [IO.File]::ReadLines($CpuSamplesPath)){
            try {$row=$line|ConvertFrom-Json}catch{continue}
            $targetRows=@($row.processes|Where-Object{[string]$_.pid -eq [string]$TargetPid -and [string]$_.creationTicks -eq [string]$ExpectedCreation -and $_.status -eq 'available'})
            if($targetRows.Count -eq 1 -and [string]$row.targetPid -eq [string]$TargetPid -and [string]$row.targetCreationTicks -eq [string]$ExpectedCreation -and
                [string]$row.qpc -match '^\d+$' -and [string]$row.targetQpc -match '^\d+$' -and [string]$row.qpcFrequency -match '^\d+$'){$samples+=,$row}
        }
    }
    if($samples.Count -lt 2){$summary.reason='No matching PID/creation CPU samples with QPC endpoints; no aligned frame statistics.'}
    elseif((Get-Item -LiteralPath $CsvPath).Length -gt 64MB){$summary.reason='PresentMon CSV exceeds 64 MiB bounded analysis limit; raw CSV is retained.'}
    else {
        $frequency=[long]$samples[0].qpcFrequency;$first=[long]$samples[0].targetQpc;$last=[long]$samples[-1].targetQpc
        if($frequency -le 0 -or $last -le $first -or @($samples|Where-Object{[long]$_.qpcFrequency -ne $frequency}).Count){throw 'Invalid CPU QPC timebase.'}
        $summary.qpcFrequency=[string]$frequency;$summary.firstQpc=[string]$first;$summary.lastQpc=[string]$last
        $windows=New-Object 'Collections.Generic.List[object]';$state=Get-Bf2FrameAiState $samples[0]
        $start=$first
        foreach($sample in $samples){
            $next=Get-Bf2FrameAiState $sample
            if($next.key -eq $state.key){continue}
            $boundary=[long]$sample.qpc
            $utc=[DateTimeOffset]::MinValue;$emitted=[DateTimeOffset]::MinValue
            if([DateTimeOffset]::TryParse((Get-Bf2FrameUtcText $sample.utc),[Globalization.CultureInfo]::InvariantCulture,[Globalization.DateTimeStyles]::RoundtripKind,[ref]$utc) -and
                [DateTimeOffset]::TryParse((Get-Bf2FrameUtcText $next.utc),[Globalization.CultureInfo]::InvariantCulture,[Globalization.DateTimeStyles]::RoundtripKind,[ref]$emitted)){
                $boundary=[long]([long]$sample.qpc+($emitted-$utc).TotalSeconds*$frequency)
            }
            $boundary=[Math]::Max($start,[Math]::Min($last,$boundary))
            if($boundary -gt $start){$windows.Add([pscustomobject]@{index=$windows.Count;first=$start;last=$boundary;phase=$state.phase;sessionId=$state.sessionId;generation=$state.generation})}
            $start=$boundary;$state=$next
        }
        if($last -gt $start){$windows.Add([pscustomobject]@{index=$windows.Count;first=$start;last=$last;phase=$state.phase;sessionId=$state.sessionId;generation=$state.generation})}
        $summary.segments=@($windows.ToArray()|ForEach-Object{[pscustomobject]@{index=$_.index;phase=$_.phase;sessionId=$_.sessionId;generation=$_.generation;startSeconds=($_.first-$first)/[double]$frequency;endSeconds=($_.last-$first)/[double]$frequency}})
        $groups=@{};$curves=New-Object 'Collections.Generic.List[object]';$seen=@{}
        $rows=Import-Csv -LiteralPath $CsvPath
        foreach($row in $rows){
            $qpc=0L;$duration=Get-Bf2FrameNumber $row.MsBetweenPresents
            if([string]$row.ProcessID -ne [string]$TargetPid -or -not $row.SwapChainAddress -or -not $row.PresentRuntime -or
                -not [long]::TryParse([string]$row.TimeInQPC,[ref]$qpc) -or $null -eq $duration -or $duration -le 0){$summary.excludedRows++;continue}
            $from=[long][Math]::Round($qpc-$duration*$frequency/1000.0)
            if($from -lt $first -or $qpc -gt $last){$summary.excludedRows++;continue}
            $stream=([string]$row.SwapChainAddress)+'|'+([string]$row.PresentRuntime)
            $unique=$stream+'|'+$qpc
            if($seen.ContainsKey($unique)){$summary.excludedRows++;continue};$seen[$unique]=$true
            $window=$null;foreach($candidate in $windows){if($from -ge $candidate.first -and $qpc -le $candidate.last){$window=$candidate;break}}
            $busy=$null;$wait=$null;$cpu=$null
            if($row.PresentRuntime -in @('D3D9','DXGI')){
                $busy=Get-Bf2FrameNumber $row.MsCPUBusy;$wait=Get-Bf2FrameNumber $row.MsCPUWait;$cpu=Get-Bf2FrameNumber $row.MsBetweenAppStart
                $cpuStart=0L
                if($null -eq $busy -or $busy -lt 0 -or $null -eq $wait -or $wait -lt 0 -or $null -eq $cpu -or $cpu -le 0 -or
                    -not [long]::TryParse([string]$row.CPUStartQPC,[ref]$cpuStart) -or $cpuStart -lt $first -or $cpuStart+$cpu*$frequency/1000 -gt $last -or
                    ($window -and ($cpuStart -lt $window.first -or $cpuStart+$cpu*$frequency/1000 -gt $window.last))){$busy=$null;$wait=$null;$cpu=$null}
            }
            $point=[pscustomobject]@{timeSeconds=($qpc-$first)/[double]$frequency;swapchain=$row.SwapChainAddress;runtime=$row.PresentRuntime;segment=if($window){$window.index}else{$null};phase=if($window){$window.phase}else{'phase_boundary'};sessionId=$window.sessionId;generation=$window.generation;frameMs=$duration;cpuFrameMs=$cpu;cpuBusyMs=$busy;cpuWaitMs=$wait}
            $curves.Add($point)
            # Separate whole-capture and phase statistics for every individual stream.
            $segmentKeys=@(-1);if($window){$segmentKeys+=,$window.index}
            foreach($segment in $segmentKeys){
                $key=$stream+'|'+$segment
                if(-not $groups.ContainsKey($key)){$groups[$key]=[pscustomobject]@{swapchain=$row.SwapChainAddress;runtime=$row.PresentRuntime;segment=$segment;points=(New-Object 'Collections.Generic.List[object]')}}
                $groups[$key].points.Add($point)
            }
        }
        $summary.streams=@(foreach($group in ($groups.Values|Sort-Object swapchain,runtime,segment)){
            $cpuPoints=@($group.points|Where-Object{$null -ne $_.cpuFrameMs})
            [pscustomobject]@{swapchain=$group.swapchain;runtime=$group.runtime;segment=$group.segment;phase=if($group.segment -eq -1){'whole_capture'}else{$summary.segments[$group.segment].phase};
                present=(Get-Bf2FrameStatistics ([double[]]@($group.points|ForEach-Object{$_.frameMs})));
                cpuFrame=if($cpuPoints.Count){Get-Bf2FrameStatistics ([double[]]@($cpuPoints|ForEach-Object{$_.cpuFrameMs}))}else{$null};
                cpuBusyMeanMs=if($cpuPoints.Count){($cpuPoints|Measure-Object cpuBusyMs -Average).Average}else{$null};
                cpuWaitMeanMs=if($cpuPoints.Count){($cpuPoints|Measure-Object cpuWaitMs -Average).Average}else{$null};
                cpuReason=if($group.runtime -eq 'Other'){'runtime_other_has_no_reliable_CPU_runtime_boundaries'}elseif(-not $cpuPoints.Count){'CPU_fields_missing_or_invalid'}else{$null}}
        })
        if($curves.Count){$summary.status='measured';$curves.ToArray()|Export-Csv -LiteralPath $summary.curvePath -NoTypeInformation -Encoding UTF8}
        else{$summary.reason='No complete valid present intervals inside the matching CPU window; FPS/low/CPU frame metrics remain unknown.'}
        Write-Bf2FrameReport $summary $curves.ToArray() $ReportLanguage
    }
    $summary|ConvertTo-Json -Depth 10|Set-Content -LiteralPath (Join-Path $OutputDirectory 'frame-summary.json') -Encoding UTF8
    return $summary
}
function Write-Bf2FrameReport($Summary,[object[]]$Points,[ValidateSet('en','zh')][string]$ReportLanguage='zh') {
    $html=New-Object Text.StringBuilder
    $null=$html.Append('<!doctype html><meta charset="utf-8"><title>BF2OE frame capture</title><style>body{font:15px system-ui;margin:24px;background:#141a21;color:#e1e8ee}svg{background:#202a35;max-width:100%}table{border-collapse:collapse}td,th{padding:8px;border:1px solid #516071}</style>')
    if($ReportLanguage -eq 'en'){$null=$html.Append('<h1>BF2OE frame time</h1><p>Application-submitted FPS; each swapchain is measured separately. Low is the reciprocal of the average of the slowest 1% / 0.1% frame times; fewer than 100 / 1000 intervals is unknown. CPU fields are PresentMon wall-clock estimates, not pure CPU execution time. CPU fields for the DXVK / Vulkan Other path are unknown.</p>')}
    else{$null=$html.Append('<h1>BF2OE 帧时间</h1><p>应用提交 FPS；各 swapchain 独立。Low = 最慢 1% / 0.1% 帧时间平均值的倒数；不足 100 / 1000 个间隔显示 unknown。CPU 字段为 PresentMon 的墙钟估计，非纯 CPU 执行时间。DXVK / Vulkan 的 Other 路径 CPU 字段显示 unknown。</p>')}
    foreach($stream in @($Summary.streams|Where-Object{$_.segment -eq -1})){
        $stats=$stream.present;$title=[Security.SecurityElement]::Escape($stream.swapchain+' / '+$stream.runtime)
        $average=if($ReportLanguage -eq 'en'){'Average FPS'}else{'平均 FPS'}
        $null=$html.Append('<h2>'+ $title+'</h2><table><tr><th>'+$average+'</th><th>1% Low</th><th>0.1% Low</th><th>P50 / P95 / P99 / P99.9 ms</th></tr><tr>')
        foreach($value in @($stats.averageFps,$stats.low1Fps,$stats.low01Fps)){$display=if($null -eq $value){'unknown'}else{([double]$value).ToString('F2',[Globalization.CultureInfo]::InvariantCulture)};$null=$html.Append('<td>'+$display+'</td>')}
        $quantiles=(@($stats.p50Ms,$stats.p95Ms,$stats.p99Ms,$stats.p999Ms)|ForEach-Object{([double]$_).ToString('F2',[Globalization.CultureInfo]::InvariantCulture)}) -join ' / '
        $null=$html.Append('<td>'+$quantiles)
        $null=$html.Append('</td></tr></table>')
        $selected=@($Points|Where-Object{$_.swapchain -eq $stream.swapchain -and $_.runtime -eq $stream.runtime})
        $xmax=($Summary.lastQpc-$Summary.firstQpc)/[double]$Summary.qpcFrequency;$ymax=[Math]::Max(1,$stats.maxMs)
        # Peak-per-bin envelope preserves spikes in a bounded 1200 point preview; CSV retains every frame.
        $bins=@{};foreach($point in $selected){$bin=[int][Math]::Min(1199,[Math]::Floor($point.timeSeconds/$xmax*1200));if(-not $bins.ContainsKey($bin) -or $point.frameMs -gt $bins[$bin].frameMs){$bins[$bin]=$point}}
        $coords=@(foreach($point in ($bins.Values|Sort-Object timeSeconds)){(40+($point.timeSeconds/$xmax)*920).ToString('F2',[Globalization.CultureInfo]::InvariantCulture)+','+(250-($point.frameMs/$ymax)*220).ToString('F2',[Globalization.CultureInfo]::InvariantCulture)}) -join ' '
        $range=if($ReportLanguage -eq 'en'){'Chart: 0–'+$xmax.ToString('F2',[Globalization.CultureInfo]::InvariantCulture)+' s; vertical axis 0–'+$ymax.ToString('F2',[Globalization.CultureInfo]::InvariantCulture)+' ms. The preview retains each bin peak; see frame-times.csv for every frame.'}else{'曲线：0–'+$xmax.ToString('F2',[Globalization.CultureInfo]::InvariantCulture)+' s；纵轴 0–'+$ymax.ToString('F2',[Globalization.CultureInfo]::InvariantCulture)+' ms。预览每 bin 保留峰值，原始逐帧见 frame-times.csv。'}
        $null=$html.Append('<p>'+$range+'</p><svg viewBox="0 0 1000 280" role="img" aria-label="Frame time in milliseconds"><path d="M40 20V250H980" fill="none" stroke="#899bad"/><polyline points="'+$coords+'" fill="none" stroke="#72cef5" stroke-width="1"/></svg>')
    }
    if($ReportLanguage -eq 'en'){$null=$html.Append('<p>Metrics segmented by AI state / generation are in frame-summary.json; the original PresentMon CSV and CPU JSONL are retained.</p>')}
    else{$null=$html.Append('<p>按 AI 状态 / generation 分段的指标见 frame-summary.json；原始 PresentMon CSV 和 CPU JSONL 一同保留。</p>')}
    [IO.File]::WriteAllText($Summary.reportPath,$html.ToString(),(New-Object Text.UTF8Encoding($false)))
}
