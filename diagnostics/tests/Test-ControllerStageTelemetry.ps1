param([string]$OutputDirectory=(Join-Path $PSScriptRoot '../../temp/ai-controller-telemetry-r27-20261031/ps'))
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Cpu.ps1')
$root=[IO.Path]::GetFullPath($OutputDirectory)
$generation=Join-Path $root 'g0000000000000001_0000000000000001'
$null=New-Item -ItemType Directory -Path (Join-Path $generation 'telemetry') -Force
$checks=New-Object Collections.Generic.List[string]
function Check($ok,$label){if(-not $ok){throw ('FAIL '+$label)};$checks.Add($label)}
$now=[DateTime]::UtcNow;$captureStart=$now.AddSeconds(-10)
$roles=[pscustomobject]@{generation=$generation;nativeGeneration='1';sessionId='42-123-stage';roles=@(
    [pscustomobject]@{role='local.controller';pid=43;creationTicks=456},
    [pscustomobject]@{role='cluster.controller';pid=44;creationTicks=457})}
$processes=@([pscustomobject]@{Pid=43;CreationTicks=456;Status='available'},[pscustomobject]@{Pid=44;CreationTicks=457;Status='available'})
function Fixture([int]$sequence,[int]$count,[bool]$includeStages=$true,[bool]$includeNative=$false){
    $lanes=[ordered]@{}
    foreach($name in @('local','cluster')){
        $counters=[ordered]@{}
        foreach($key in @('requestsObserved','dispatched','replies','published','successAdopted','successOutput','successReleased',
            'terminalAdopted','terminalConsumed','terminalReleased','successfulNodes','nativeFallbackReturned',
            'nativeRetiredUnused','nativeSearchBypassed','planRejected','proofRejected')){$counters[$key]=$count}
        $row=[ordered]@{sampleStatus='ok';sampleAgeSeconds=0;counters=$counters}
        if($includeStages){$row.controllerStages=[ordered]@{schema='controller-thread-stage-sample-v1';unit='cycles';lane=$name;enabled=$true;
            reason=$null;poll_count=(64*$sequence);sampled_poll_count=$sequence;completed_sampled_polls=$sequence;
            stages=@{publish=@{sample_count=$sequence;cpu_cycles=[string](100*$sequence);wall_ns=[string](150*$sequence);max_cpu_cycles='100'}};
            scope='sampled calling controller only; no extrapolation'}}
        if($includeNative){
            $row.advanceTiming=[ordered]@{schema='existing-advance-timing-v1';
                counts=[ordered]@{native=[string](10*$sequence);pending=[string](2*$sequence);adopt=[string]$sequence};
                totalTicks=[ordered]@{native_envelope=[string]([decimal]'18446744073709550000'+3*$sequence)};
                maxTicks=@{native_envelope='999'};pending=(3-$sequence);closed=$false;invalidated=$null}
            $buckets=[ordered]@{}
            foreach($bucket in @('tick_all','local_budget','local_sync','local_other','cluster_budget','cluster_sync','cluster_other')){
                $buckets[$bucket]=[ordered]@{calls=[string](20*$sequence);completed=[string](19*$sequence);emptyCalls=[string]$sequence;
                    emptyCompleted=[string]$sequence;queueSum=[string](22*$sequence);
                    elapsedTsc=[string]([decimal]'9007199254740993'+7*$sequence);maxElapsedTsc='999';emptyElapsedTsc=[string](5*$sequence);crossAux='0';backwards='0'}
            }
            $row.updaterTiming=[ordered]@{schema='native-updater-aggregate-v1';sequence=(2*$sequence);moduleBase=2684354560;
                lockDrops='0';contextDrops='0';orphanExits='0';replacedContexts='0';invalidatedContexts='0';invalidationPending=$false;buckets=$buckets}
        }
        $lanes[$name]=$row
    }
    return [ordered]@{schemaVersion=2;sourceKind='product-live';sessionId='42-123-stage';process=@{pid=42;creationTicks='123'};
        emittedUtc=$now.AddSeconds(-3+$sequence).ToString('o');sequence=$sequence;monotonicNs=([string]($sequence*1000000000L));
        state='running';snapshotComplete=$true;lanes=$lanes}
}
function Snapshot($value){
    $value|ConvertTo-Json -Depth 15|Set-Content -LiteralPath (Join-Path $generation 'telemetry/AI_TELEMETRY.json') -Encoding utf8
    Get-Bf2AiActivitySnapshot -Roles $roles -Processes $processes -TargetPid 42 -ExpectedCreation 123 -CaptureStartedUtc $captureStart -ObservedUtc $now
}
$a=Snapshot (Fixture 1 10);$z=Snapshot (Fixture 2 20)
Check (@($a.lanes|Where-Object{-not $_.eligible}).Count -eq 0) 'optional stages retain existing eligibility'
Check ($a.lanes[0].controllerStages.stages.publish.cpu_cycles -eq '100') 'raw lane snapshot retains sampled cycle string'
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $a;Add-Bf2AiActivitySnapshot $acc $z
$summary=Get-Bf2AiActivitySummary $acc;$lane=$summary.lanes[0]
Check ($lane.status -eq 'measured' -and $lane.deltaCounters.dispatched -eq '10') 'counts and fresh measured window unchanged'
Check ($lane.firstControllerStages.stages.publish.cpu_cycles -eq '100' -and $lane.lastControllerStages.stages.publish.cpu_cycles -eq '200') 'summary retains original first and last snapshots without normalization'
$acc=New-Bf2AiActivityAccumulator
$old1=Snapshot (Fixture 1 10 $false);$old2=Snapshot (Fixture 2 20 $false)
Add-Bf2AiActivitySnapshot $acc $old1;Add-Bf2AiActivitySnapshot $acc $old2;$lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
Check ($lane.status -eq 'measured' -and $null -eq $lane.firstControllerStages -and $null -eq $lane.lastControllerStages) 'old telemetry without optional stages remains eligible with null detail'
foreach($kind in @('state','identity','lane-status','stale')){
    $bad=Fixture 2 20
    if($kind -eq 'state'){$bad.state='error'}
    elseif($kind -eq 'identity'){$bad.sessionId='foreign'}
    elseif($kind -eq 'lane-status'){$bad.lanes.local.sampleStatus='stale';$bad.lanes.cluster.sampleStatus='stale'}
    else{$bad.emittedUtc=$now.AddSeconds(-7).ToString('o')}
    $snapshot=Snapshot $bad;$acc=New-Bf2AiActivityAccumulator
    Add-Bf2AiActivitySnapshot $acc $snapshot
    Check (@($snapshot.lanes|Where-Object{$_.eligible}).Count -eq 0 -and @( (Get-Bf2AiActivitySummary $acc).lanes).Count -eq 0) ($kind+' failure cannot make timing a valid window')
}
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $a
$regressed=Snapshot (Fixture 2 9);Add-Bf2AiActivitySnapshot $acc $regressed;$lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
Check ($lane.status -eq 'insufficient' -and $lane.lastControllerStages.stages.publish.cpu_cycles -eq '100') 'new timing cannot bridge regressed counter snapshot'

$nativeA=Snapshot (Fixture 1 10 $true $true);$nativeZ=Snapshot (Fixture 2 20 $true $true)
Check ($nativeA.lanes[0].advanceTiming.totalTicks.native_envelope -eq '18446744073709550003' -and
    $nativeZ.lanes[0].updaterTiming.buckets.tick_all.elapsedTsc -eq '9007199254741007') 'raw snapshots retain exact unsigned64 strings above signed64 and double precision'
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $nativeA;Add-Bf2AiActivitySnapshot $acc $nativeZ
$lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
Check ($lane.status -eq 'measured' -and $lane.deltaCounters.dispatched -eq '10' -and
    $lane.firstAdvanceTiming.maxTicks.native_envelope -eq '999' -and $lane.lastAdvanceTiming.pending -eq 1) 'native timing does not alter task counts and preserves complete raw gauges and maxima'
Check ($lane.advanceTimingDelta.status -eq 'measured' -and $lane.advanceTimingDelta.elapsedTsc.native_envelope -eq '3' -and
    $lane.advanceTimingDelta.counts.native -eq '10' -and -not ($lane.advanceTimingDelta.counts.PSObject.Properties.Name -contains 'maxTicks') -and
    $lane.advanceTimingDelta.unit -eq 'elapsed_tsc') 'advance timing subtracts only exact cumulative counts and TSC, never maxima or pending'
Check ($lane.updaterTimingDelta.status -eq 'measured' -and $lane.updaterTimingDelta.elapsedTsc.'tick_all.elapsedTsc' -eq '7' -and
    $lane.updaterTimingDelta.counts.'tick_all.calls' -eq '20' -and -not ($lane.updaterTimingDelta.elapsedTsc.PSObject.Properties.Name -contains 'tick_all.maxElapsedTsc') -and
    $lane.updaterTimingDelta.scope -match 'overlap.*never add.*CPU') 'updater delta keeps overlapping elapsed TSC separate from calls and CPU'
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $old1;Add-Bf2AiActivitySnapshot $acc $old2
$lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
Check ($lane.status -eq 'measured' -and $lane.advanceTimingDelta.status -eq 'unknown' -and
    $lane.updaterTimingDelta.reason -eq 'timing_missing') 'legacy reports remain measurable with explicit unknown native timing'
foreach($kind in @('advance-reset','updater-reset','module','observer-unavailable','invalidated','native-schema','native-missing','bad-u64',
    'missing-closed','bad-closed','missing-invalidated','bad-invalidated','missing-invalidation','bad-invalidation')){
    $bad=Fixture 2 20 $true $true
    if($kind -eq 'advance-reset'){$bad.lanes.local.advanceTiming.counts.native='9'}
    elseif($kind -eq 'updater-reset'){$bad.lanes.local.updaterTiming.buckets.local_budget.calls='1'}
    elseif($kind -eq 'module'){$bad.lanes.local.updaterTiming.moduleBase=2684358656}
    elseif($kind -eq 'observer-unavailable'){$bad.lanes.local.updaterTiming.unavailable='concurrent_update';$bad.lanes.local.updaterTiming.last=$bad.lanes.cluster.updaterTiming}
    elseif($kind -eq 'invalidated'){$bad.lanes.local.advanceTiming.invalidated='gap'}
    elseif($kind -eq 'native-schema'){$bad.lanes.local.advanceTiming.schema='unknown'}
    elseif($kind -eq 'native-missing'){$bad.lanes.local.Remove('advanceTiming')}
    elseif($kind -eq 'missing-closed'){$bad.lanes.local.advanceTiming.Remove('closed')}
    elseif($kind -eq 'bad-closed'){$bad.lanes.local.advanceTiming.closed='false'}
    elseif($kind -eq 'missing-invalidated'){$bad.lanes.local.advanceTiming.Remove('invalidated')}
    elseif($kind -eq 'bad-invalidated'){$bad.lanes.local.advanceTiming.invalidated=$false}
    elseif($kind -eq 'missing-invalidation'){$bad.lanes.local.updaterTiming.Remove('invalidationPending')}
    elseif($kind -eq 'bad-invalidation'){$bad.lanes.local.updaterTiming.invalidationPending='false'}
    else{$bad.lanes.local.advanceTiming.totalTicks.native_envelope='18446744073709551616'}
    $acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $nativeA;Add-Bf2AiActivitySnapshot $acc (Snapshot $bad)
    Add-Bf2AiActivitySnapshot $acc (Snapshot (Fixture 3 30 $true $true))
    $lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
    $rejected=if($kind -in @('updater-reset','module','observer-unavailable','missing-invalidation','bad-invalidation')){$lane.updaterTimingDelta}else{$lane.advanceTimingDelta}
    Check ($rejected.status -eq 'unknown' -and $null -eq $rejected.elapsedTsc -and $lane.status -eq 'measured' -and
        $lane.deltaCounters.dispatched -eq '20') ($kind+' timing rejection persists after recovery without blocking ordinary counters')
}
$newGeneration=Snapshot (Fixture 2 20 $true $true);$newGeneration.nativeGeneration='2'
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $nativeA;Add-Bf2AiActivitySnapshot $acc $newGeneration
$split=(Get-Bf2AiActivitySummary $acc).lanes
Check (@($split).Count -eq 4 -and @($split|Where-Object{$_.advanceTimingDelta.status -eq 'measured' -or $_.updaterTimingDelta.status -eq 'measured'}).Count -eq 0) 'native generation identity changes cannot bridge counter or timing windows'
$foreign=Fixture 2 20 $true $true;$foreign.sessionId='foreign'
$foreignSnapshot=Snapshot $foreign
Check (@($foreignSnapshot.lanes|Where-Object{$null -ne $_.advanceTiming -or $null -ne $_.updaterTiming}).Count -eq 0) 'unverified session identity cannot authorize native timing snapshots'
$sparse=Fixture 1 10 $true $true;$sparse.lanes.local.advanceTiming.totalTicks=[ordered]@{}
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc (Snapshot $sparse);Add-Bf2AiActivitySnapshot $acc $nativeZ
$lane=(Get-Bf2AiActivitySummary $acc).lanes[0]
Check ($lane.advanceTimingDelta.status -eq 'measured' -and $lane.advanceTimingDelta.elapsedTsc.native_envelope -eq '18446744073709550006') 'new sparse cumulative TSC key starts at zero without losing unsigned64 precision'
$newController=Snapshot (Fixture 2 20 $true $true);$newController.lanes[0].controllerCreationTicks='999'
$acc=New-Bf2AiActivityAccumulator;Add-Bf2AiActivitySnapshot $acc $nativeA;Add-Bf2AiActivitySnapshot $acc $newController
$split=@((Get-Bf2AiActivitySummary $acc).lanes|Where-Object{$_.lane -eq 'local'})
Check ($split.Count -eq 2 -and @($split|Where-Object{$_.advanceTimingDelta.status -eq 'measured' -or $_.updaterTimingDelta.status -eq 'measured'}).Count -eq 0) 'controller creation identity changes split native timing windows'
[pscustomobject]@{passed=$true;checks=@($checks);count=$checks.Count;scope='synthetic telemetry files only; no OS process sampling or BF2 access'}|ConvertTo-Json -Depth 8|Set-Content -LiteralPath (Join-Path $root 'RESULT.json') -Encoding utf8
Write-Output ('PASS '+$checks.Count+' controller-stage collector checks')
