# Read-only Windows process/thread CPU counters. No game-memory access or injected code.
if (-not ('Bf2AiCpu.Native' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
namespace Bf2AiCpu {
 public sealed class ProcessRow { public int Pid, ParentPid; public string Name; }
 public sealed class ThreadSample { public int Tid; public long CreationTicks, UserTicks, KernelTicks, MonotonicTicks; }
 public sealed class ProcessSample {
  public int Pid, Error, MissingThreads; public long CreationTicks, UserTicks, KernelTicks, MonotonicTicks;
  public string Status, ImagePath; public List<ThreadSample> Threads=new List<ThreadSample>();
 }
 public static class Native {
  [StructLayout(LayoutKind.Sequential)] struct FT { public uint Low,High; public long Value { get { return (long)(((ulong)High<<32)|Low); } } }
  [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct PE {
   public uint Size,Usage,Pid; public UIntPtr Heap; public uint Module,Threads,Parent; public int Priority; public uint Flags;
   [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Name;
  }
  [StructLayout(LayoutKind.Sequential)] struct TE { public uint Size,Usage,Tid,Pid; public int Priority,Delta; public uint Flags; }
  [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr CreateToolhelp32Snapshot(uint flags,uint pid);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool Process32FirstW(IntPtr s,ref PE p);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool Process32NextW(IntPtr s,ref PE p);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool Thread32First(IntPtr s,ref TE t);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool Thread32Next(IntPtr s,ref TE t);
  [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenProcess(uint access,bool inherit,uint pid);
  [DllImport("kernel32.dll",SetLastError=true)] static extern IntPtr OpenThread(uint access,bool inherit,uint tid);
  [DllImport("kernel32.dll",SetLastError=true)] static extern uint GetProcessIdOfThread(IntPtr h);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetProcessTimes(IntPtr h,out FT c,out FT e,out FT k,out FT u);
  [DllImport("kernel32.dll",SetLastError=true)] static extern bool GetThreadTimes(IntPtr h,out FT c,out FT e,out FT k,out FT u);
  [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)] static extern bool QueryFullProcessImageNameW(IntPtr h,uint f,StringBuilder s,ref int n);
  [DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr h,uint ms);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  static readonly IntPtr Invalid=new IntPtr(-1);
  public static ProcessRow[] ProcessTable() {
   var result=new List<ProcessRow>(); var s=CreateToolhelp32Snapshot(2,0);
   if(s==Invalid) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
   try { var p=new PE(); p.Size=(uint)Marshal.SizeOf(typeof(PE));
    if(!Process32FirstW(s,ref p)) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
    do { result.Add(new ProcessRow{Pid=(int)p.Pid,ParentPid=(int)p.Parent,Name=p.Name}); } while(Process32NextW(s,ref p));
   } finally {CloseHandle(s);} return result.ToArray();
  }
  public static ProcessSample[] Read(int[] ids) { return Read(ids,true); }
  public static ProcessSample[] Read(int[] ids,bool includeThreads) {
   var result=new Dictionary<int,ProcessSample>(); var handles=new Dictionary<int,IntPtr>();
   try {
    foreach(int id in ids) {
     var p=new ProcessSample{Pid=id,Status="unavailable"}; result[id]=p;
     var h=OpenProcess(0x101000,false,(uint)id);
     if(h==IntPtr.Zero){p.Error=Marshal.GetLastWin32Error();if(p.Error==87)p.Status="exited";continue;} handles[id]=h;
     FT c,e,k,u; if(!GetProcessTimes(h,out c,out e,out k,out u)){p.Error=Marshal.GetLastWin32Error();continue;}
     p.CreationTicks=c.Value;p.UserTicks=u.Value;p.KernelTicks=k.Value;p.MonotonicTicks=Stopwatch.GetTimestamp();
     p.Status=WaitForSingleObject(h,0)==0?"exited":"available";
     var path=new StringBuilder(2048);int length=path.Capacity;if(QueryFullProcessImageNameW(h,0,path,ref length))p.ImagePath=path.ToString();
    }
    var s=includeThreads?CreateToolhelp32Snapshot(4,0):Invalid;
    if(!includeThreads) return new List<ProcessSample>(result.Values).ToArray();
    if(s==Invalid){foreach(var p in result.Values)if(p.Status=="available")p.MissingThreads=-1;}
    else try {
     var t=new TE();t.Size=(uint)Marshal.SizeOf(typeof(TE));
     if(Thread32First(s,ref t)) do {
      ProcessSample p;if(!result.TryGetValue((int)t.Pid,out p)||p.Status!="available")continue;
      var h=OpenThread(0x0800,false,t.Tid); if(h==IntPtr.Zero){p.MissingThreads++;continue;}
      try {FT c,e,k,u;
       if(GetProcessIdOfThread(h)!=(uint)p.Pid||!GetThreadTimes(h,out c,out e,out k,out u)||c.Value<p.CreationTicks){p.MissingThreads++;continue;}
       p.Threads.Add(new ThreadSample{Tid=(int)t.Tid,CreationTicks=c.Value,UserTicks=u.Value,KernelTicks=k.Value,MonotonicTicks=Stopwatch.GetTimestamp()});
      } finally {CloseHandle(h);}
     } while(Thread32Next(s,ref t)); else foreach(var p in result.Values)if(p.Status=="available")p.MissingThreads=-1;
    } finally {CloseHandle(s);}
   } finally {foreach(var h in handles.Values)CloseHandle(h);}
   var rows=new List<ProcessSample>(result.Values); return rows.ToArray();
  }
 }
}
'@
}

function Read-Bf2AiSmallJson {
    param([string]$Path, [long]$MaxBytes=2MB)
    try {
        $file = Get-Item -LiteralPath $Path -ErrorAction Stop
        if ($file.Length -gt $MaxBytes) { return $null }
        return [IO.File]::ReadAllText($file.FullName) | ConvertFrom-Json -ErrorAction Stop
    } catch { return $null }
}

function Get-Bf2AiCaptureRoles {
    param([int]$TargetPid, [long]$ExpectedCreation, [string]$SessionRoot)
    Set-StrictMode -Off # Optional fields in partial live JSON remain unavailable.
    $table = @([Bf2AiCpu.Native]::ProcessTable())
    $known = @{}
    $known[$TargetPid] = [pscustomobject]@{pid=$TargetPid; creationTicks=$ExpectedCreation; role='bf2'; proof='requested target identity'}
    $session = $null; $generationPath = $null
    $targetFolder = Join-Path $SessionRoot ($TargetPid.ToString() + '_' + $ExpectedCreation.ToString())
    $generationFolder = Join-Path $targetFolder 'sessions'
    if (Test-Path -LiteralPath $generationFolder) {
        $candidates = @(Get-ChildItem -LiteralPath $generationFolder -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^g[0-9a-f]{16}_[0-9a-f]{16}$' } | Sort-Object Name -Descending | Select-Object -First 4)
        foreach ($candidate in $candidates) {
            $value = Read-Bf2AiSmallJson (Join-Path $candidate.FullName 'SESSION.json')
            if ($null -ne $value -and [long]$value.pid -eq $TargetPid -and [long]$value.creation_ticks -eq $ExpectedCreation) {
                $session=$value; $generationPath=$candidate.FullName; break
            }
        }
    }
    if ($null -ne $session) {
        if ($null -ne $session.controller -and $session.controller.pid -and $session.controller.creation_ticks) {
            $id=[int]$session.controller.pid
            $known[$id]=[pscustomobject]@{pid=$id;creationTicks=[long]$session.controller.creation_ticks;role='watcher-supervisor';proof='SESSION.controller identity'}
        }
        foreach ($lane in @('local','cluster')) {
            $lanePath=Join-Path $generationPath $lane
            $identity=Read-Bf2AiSmallJson (Join-Path $lanePath 'PUBLISHER_IDENTITY.json')
            if ($null -ne $identity -and $identity.pid -and $identity.creation_ticks) {
                $id=[int]$identity.pid
                $known[$id]=[pscustomobject]@{pid=$id;creationTicks=[long]$identity.creation_ticks;role=($lane+'.controller');proof='PUBLISHER_IDENTITY process identity'}
            }
        }
    }
    # A PID-only READY/CHILDREN entry is not an identity. Live OS ancestry adds
    # candidates; the next read fixes their creation times before any CPU delta.
    $identities=@([Bf2AiCpu.Native]::Read([int[]]@($known.Keys),$false))
    $targetStatus='target-unavailable'
    foreach($row in $identities) {
        if($row.Pid -eq $TargetPid) {
            if($row.Status -eq 'exited'){$targetStatus='target-exited'}
            elseif($row.Status -eq 'available' -and $row.CreationTicks -ne $ExpectedCreation){$targetStatus='target-identity-changed'}
        }
        if($row.Status -ne 'available' -or $row.CreationTicks -ne $known[$row.Pid].creationTicks) {$known.Remove($row.Pid)}
    }
    if(-not $known.ContainsKey($TargetPid)) {
        if(-not @($table|Where-Object{$_.Pid -eq $TargetPid}).Count){$targetStatus='target-exited'}
        return [pscustomobject]@{roles=@();generation=$generationPath;targetUnavailable=$true;targetStatus=$targetStatus}
    }
    if($null -ne $session -and $null -ne $session.controller -and $known.ContainsKey([int]$session.controller.pid)) {
        $supervisor=$known[[int]$session.controller.pid]
        $children=Read-Bf2AiSmallJson (Join-Path $generationPath 'CHILDREN.json')
        foreach($lane in @('local','cluster')) {
            if($null -eq $children -or $null -eq $children.$lane){continue};$id=[int]$children.$lane.pid
            if(-not $id -or $known.ContainsKey($id)){continue}
            $parent=@($table|Where-Object{$_.Pid -eq $id -and $_.ParentPid -eq $supervisor.pid})
            if(-not $parent.Count){continue}
            $live=@([Bf2AiCpu.Native]::Read([int[]]@($id),$false))[0]
            if($live.Status -eq 'available' -and $live.CreationTicks -ge $supervisor.creationTicks) {
                $known[$id]=[pscustomobject]@{pid=$id;creationTicks=$live.CreationTicks;role=($lane+'.controller');proof='CHILDREN PID plus live supervisor ancestry'}
            }
        }
    }
    for($depth=0;$depth -lt 4;$depth++) {
        $added=0
        foreach($row in $table) {
            if($known.Count -ge 24){break}
            if($known.ContainsKey($row.Pid) -or -not $known.ContainsKey($row.ParentPid)){continue}
            $parent=$known[$row.ParentPid]
            if($parent.role -eq 'bf2'){continue} # unrelated renderer helpers are not AI roles
            $sample=@([Bf2AiCpu.Native]::Read([int[]]@($row.Pid),$false))[0]
            if($sample.Status -ne 'available' -or $sample.CreationTicks -lt $parent.creationTicks){continue}
            $role='unknown-child'
            $lane=if($parent.role -like 'local.*'){'local'}elseif($parent.role -like 'cluster.*'){'cluster'}else{$null}
            if($lane -and $row.Name -ieq 'observer_timed.exe'){$role=$lane+'.native-owner'}
            elseif($lane -and $row.Name -in @('local_worker.exe','cluster_worker.exe','worker.exe')){$role=$lane+'.worker'}
            elseif($lane){$role=$lane+'.helper'}
            $known[$row.Pid]=[pscustomobject]@{pid=$row.Pid;creationTicks=$sample.CreationTicks;role=$role;proof=('live OS child of '+$parent.role);parentPid=$row.ParentPid}
            $added++
        }
        if(-not $added){break}
    }
    [pscustomobject]@{roles=@($known.Values);generation=$generationPath;nativeGeneration=$session.native_generation;sessionId=$session.session_id;targetUnavailable=$false;targetStatus='available'}
}

function Get-Bf2NativeTimingDelta {
    param($First,$Last,[string]$Kind,[string]$Issue)
    Set-StrictMode -Off
    $result=[pscustomobject]@{status='unknown';reason=$Issue;unit='elapsed_tsc';counts=$null;elapsedTsc=$null;
        scope='Differences of cumulative observations in one verified session/lane/native generation. Elapsed TSC includes hooks and descheduling, spans overlap and completed calls may straddle endpoints; never add buckets or convert to CPU time or FPS. Maxima/pending gauges remain in the raw snapshots only.'}
    if($Issue){return $result}
    if($null -eq $First -or $null -eq $Last){$result.reason='timing_missing';return $result}
    $number={param($value)
        $parsed=[decimal]0
        if($null -eq $value -or $value -is [bool] -or $value -is [double] -or $value -is [single] -or
            [string]$value -notmatch '^\d+$' -or -not [decimal]::TryParse([string]$value,[ref]$parsed) -or
            $parsed -gt [decimal]'18446744073709551615'){throw 'timing_counter_invalid'}
        return $parsed
    }
    try{
        $tables=@();$headers=@();$counts=[ordered]@{};$ticks=[ordered]@{}
        if($Kind -eq 'advanceTiming'){
            if($First.schema -ne 'existing-advance-timing-v1' -or $Last.schema -ne $First.schema){throw 'timing_schema_mismatch'}
            if($First.closed -isnot [bool] -or $Last.closed -isnot [bool] -or
                -not ($First.PSObject.Properties.Name -contains 'invalidated') -or
                -not ($Last.PSObject.Properties.Name -contains 'invalidated')){throw 'advance_timing_guard_missing_or_invalid'}
            if($null -ne $First.invalidated -or $null -ne $Last.invalidated -or $First.closed -or $Last.closed){throw 'advance_timing_invalidated_or_closed'}
            foreach($path in @('native','pending','adopt')){
                if($null -eq $First.counts.$path -or $null -eq $Last.counts.$path){throw 'timing_counter_missing'}
            }
            $tables=@([pscustomobject]@{prefix='';first=$First.counts;last=$Last.counts;ticks=$false;sparse=$true},
                [pscustomobject]@{prefix='';first=$First.totalTicks;last=$Last.totalTicks;ticks=$true;sparse=$true})
        }elseif($Kind -eq 'updaterTiming'){
            if($First.schema -ne 'native-updater-aggregate-v1' -or $Last.schema -ne $First.schema){throw 'timing_schema_mismatch'}
            if($First.invalidationPending -isnot [bool] -or $Last.invalidationPending -isnot [bool]){throw 'updater_timing_guard_missing_or_invalid'}
            if($First.unavailable -or $Last.unavailable -or $First.invalidationPending -or $Last.invalidationPending){throw 'updater_timing_unavailable_or_invalidating'}
            if((& $number $First.moduleBase) -le 0 -or (& $number $First.moduleBase) -ne (& $number $Last.moduleBase)){throw 'timing_module_identity_mismatch'}
            if((& $number $Last.sequence) -lt (& $number $First.sequence)){throw 'timing_counter_regressed'}
            $headers=@('lockDrops','contextDrops','orphanExits','replacedContexts','invalidatedContexts')
            foreach($bucket in @('tick_all','local_budget','local_sync','local_other','cluster_budget','cluster_sync','cluster_other')){
                $tables+=[pscustomobject]@{prefix=$bucket+'.';first=$First.buckets.$bucket;last=$Last.buckets.$bucket;ticks=$null;sparse=$false}
            }
        }else{throw 'timing_kind_unknown'}
        foreach($field in $headers){
            $a=& $number $First.$field;$b=& $number $Last.$field
            if($b -lt $a){throw 'timing_counter_regressed'};$counts[$field]=[string]($b-$a)
        }
        foreach($table in $tables){
            if($null -eq $table.first -or $null -eq $table.last -or $table.first -isnot [pscustomobject] -or $table.last -isnot [pscustomobject]){throw 'timing_counter_map_missing'}
            $fields=if($table.sparse){@(@($table.first.PSObject.Properties.Name)+@($table.last.PSObject.Properties.Name)|Where-Object{$_}|Select-Object -Unique)}
                else{@('calls','completed','emptyCalls','emptyCompleted','queueSum','elapsedTsc','emptyElapsedTsc','crossAux','backwards')}
            foreach($field in $fields){
                $aValue=$table.first.$field;$bValue=$table.last.$field
                if($table.sparse){if($null -eq $aValue){$aValue='0'};if($null -eq $bValue){$bValue='0'}}
                $a=& $number $aValue;$b=& $number $bValue
                if($b -lt $a){throw 'timing_counter_regressed'}
                $key=$table.prefix+$field
                if($table.ticks -eq $true -or ($null -eq $table.ticks -and $field -in @('elapsedTsc','emptyElapsedTsc'))){$ticks[$key]=[string]($b-$a)}
                else{$counts[$key]=[string]($b-$a)}
            }
        }
        $result.status='measured';$result.reason=$null;$result.counts=[pscustomobject]$counts;$result.elapsedTsc=[pscustomobject]$ticks
    }catch{$result.reason=$_.Exception.Message}
    return $result
}

function Get-Bf2AiActivitySnapshot {
    param($Roles, $Processes, [int]$TargetPid, [long]$ExpectedCreation,
        [DateTime]$CaptureStartedUtc, [DateTime]$ObservedUtc=([DateTime]::UtcNow))
    Set-StrictMode -Off
    $generation=if($Roles.generation){[IO.Path]::GetFileName($Roles.generation)}else{$null}
    $result=[pscustomobject]@{schema='BF2OE_AI_ACTIVITY_SAMPLE_V1';status='unavailable';reason='no_matching_session';
        generation=$generation;nativeGeneration=[string]$Roles.nativeGeneration;sessionId=$null;phase=$null;
        emittedUtc=$null;sequence=$null;monotonicNs=$null;observedUtc=$ObservedUtc.ToString('o');serviceStatus=$null;lanes=@()}
    $value=$null;$reason='no_matching_session'
    if($Roles.generation){
        $value=Read-Bf2AiSmallJson (Join-Path $Roles.generation 'telemetry\AI_TELEMETRY.json') 64KB
        $reason='telemetry_missing_or_invalid'
    }
    if($null -ne $value){
        $emittedText=if($value.emittedUtc -is [DateTime]){$value.emittedUtc.ToUniversalTime().ToString('o')}else{[string]$value.emittedUtc}
        $result.emittedUtc=$emittedText
        $result.sessionId=[string]$value.sessionId
        $stamp=[DateTimeOffset]::MinValue
        $validTime=[DateTimeOffset]::TryParse($emittedText,[Globalization.CultureInfo]::InvariantCulture,
            [Globalization.DateTimeStyles]::RoundtripKind,[ref]$stamp)
        $sequence=([decimal]0);$monotonic=([decimal]0)
        $validNumbers=([string]$value.sequence -match '^\d+$' -and [decimal]::TryParse([string]$value.sequence,[ref]$sequence) -and
            [string]$value.monotonicNs -match '^\d+$' -and [decimal]::TryParse([string]$value.monotonicNs,[ref]$monotonic) -and
            $sequence -le [decimal]'18446744073709551615' -and $monotonic -le [decimal]'18446744073709551615')
        $identityMatches=($value.sourceKind -eq 'product-live' -and $value.schemaVersion -eq 2 -and
            [string]$value.process.pid -eq [string]$TargetPid -and [string]$value.process.creationTicks -eq [string]$ExpectedCreation -and
            $result.sessionId -and $Roles.sessionId -and $result.sessionId -eq $Roles.sessionId)
        # A matching terminal remains useful after the capture starts, even when
        # its counters are historical. Keep this separate from lane eligibility.
        if($identityMatches -and $validTime -and ($ObservedUtc-$stamp.UtcDateTime).TotalSeconds -ge -1 -and
            $value.snapshotComplete -is [bool] -and $value.snapshotComplete -and [string]$value.state -match '^[a-z][a-z0-9_-]{0,63}$'){
            $statusReason=([string]$value.reason -replace '[\x00-\x1f\x7f]+',' ').Trim()
            if($statusReason.Length -gt 512){$statusReason=$statusReason.Substring(0,512)}
            $statusError=$value.error
            if($null -eq $statusError -and $value.errors){$statusError=$value.errors}
            if($null -ne $statusError -and $statusError -isnot [string]){$statusError=$statusError|ConvertTo-Json -Compress -Depth 4}
            # Tracebacks end with the actionable exception. Retain the final
            # line so paths and stack frames do not dominate the short report.
            $errorLines=@(([string]$statusError -split '[\r\n]+'|ForEach-Object{($_ -replace '[\x00-\x1f\x7f]+',' ').Trim()})|Where-Object{$_})
            $statusError=if($errorLines.Count){$errorLines[-1]}else{''}
            if($statusError.Length -gt 1024){$statusError=$statusError.Substring($statusError.Length-1024)}
            $result.phase=[string]$value.state
            $result.serviceStatus=[pscustomobject]@{state=$result.phase;emittedUtc=$emittedText;reason=$statusReason;error=$statusError;
                source='AI_TELEMETRY.json';observedUtc=$result.observedUtc;precedesCapture=($stamp.UtcDateTime -lt $CaptureStartedUtc);
                identityVerified=$true;generation=$generation;nativeGeneration=$result.nativeGeneration;sessionId=$result.sessionId;
                ageSeconds=($ObservedUtc-$stamp.UtcDateTime).TotalSeconds}
        }
        if(-not $identityMatches){$reason='telemetry_identity_mismatch'}
        elseif(-not $validTime -or -not $validNumbers){$reason='telemetry_timestamp_or_sequence_invalid'}
        elseif($stamp.UtcDateTime -lt $CaptureStartedUtc){$reason='snapshot_predates_capture'}
        elseif(($ObservedUtc-$stamp.UtcDateTime).TotalSeconds -gt 5 -or ($ObservedUtc-$stamp.UtcDateTime).TotalSeconds -lt -1){$reason='telemetry_stale_or_future'}
        elseif($value.snapshotComplete -isnot [bool] -or -not $value.snapshotComplete){$reason='telemetry_incomplete'}
        elseif($value.state -ne 'running'){$reason='state_not_running'}
        else{$reason=$null;$result.status='available'}
        if($validNumbers){$result.sequence=[string]$sequence;$result.monotonicNs=[string]$monotonic}
    }
    $result.reason=$reason
    $metrics=@('requestsObserved','dispatched','replies','published','successAdopted','successOutput','successReleased',
        'terminalAdopted','terminalConsumed','terminalReleased','successfulNodes','nativeFallbackReturned',
        'nativeRetiredUnused','nativeSearchBypassed','planRejected','proofRejected')
    foreach($lane in @('local','cluster')){
        $identity=@($Roles.roles|Where-Object{$_.role -eq ($lane+'.controller')}|Select-Object -First 1)
        $controller=if($identity.Count){$identity[0]}else{$null}
        $laneReason=$reason;$counters=[ordered]@{}
        $row=$value.lanes.$lane
        if(-not $laneReason){
            $live=@($Processes|Where-Object{$_.Pid -eq $controller.pid -and $_.Status -eq 'available' -and $_.CreationTicks -eq $controller.creationTicks})
            if($null -eq $controller -or -not $live.Count){$laneReason='controller_identity_unavailable'}
            elseif($row.sampleStatus -ne 'ok' -or $null -eq $row.sampleAgeSeconds -or [double]$row.sampleAgeSeconds -gt 5 -or [double]$row.sampleAgeSeconds -lt 0){$laneReason='lane_sample_unavailable_or_stale'}
            else{
                foreach($name in $metrics){
                    $raw=$row.counters.$name;$number=([decimal]0)
                    if($null -eq $raw -or [string]$raw -notmatch '^\d+$' -or -not [decimal]::TryParse([string]$raw,[ref]$number) -or $number -gt [decimal]'18446744073709551615'){$laneReason='lane_counter_missing_or_invalid';break}
                    $counters[$name]=[string]$number
                }
            }
        }
        $result.lanes+= [pscustomobject]@{lane=$lane;controllerPid=if($controller){$controller.pid}else{$null};
            controllerCreationTicks=if($controller){[string]$controller.creationTicks}else{$null};
            eligible=($null -eq $laneReason);reason=$laneReason;counters=[pscustomobject]$counters;
            controllerStages=$row.controllerStages;
            advanceTiming=if(-not $laneReason){$row.advanceTiming}else{$null};
            updaterTiming=if(-not $laneReason){$row.updaterTiming}else{$null}}
    }
    return $result
}

function New-Bf2AiActivityAccumulator {
    return @{segments=(New-Object Collections.ArrayList);current=@{};blocked=@{};exclusions=@{};latestPhase=$null;serviceStatus=$null;serial=0}
}

function Add-Bf2AiActivitySnapshot {
    param([hashtable]$Accumulator, $Snapshot)
    Set-StrictMode -Off
    $Accumulator.serviceStatus=$Snapshot.serviceStatus
    $Accumulator.latestPhase=if($Snapshot.serviceStatus.identityVerified){$Snapshot.serviceStatus.state}else{$null}
    foreach($lane in $Snapshot.lanes){
        $name=$lane.lane
        $identity=(@($Snapshot.generation,$Snapshot.nativeGeneration,$Snapshot.sessionId,$name,$lane.controllerPid,$lane.controllerCreationTicks)-join '|')
        $reason=$lane.reason
        if($Accumulator.blocked.ContainsKey($identity)){$reason=$Accumulator.blocked[$identity]}
        $current=if($Accumulator.current.ContainsKey($name)){$Accumulator.current[$name]}else{$null}
        if(-not $reason -and $null -ne $current -and $current.identity -eq $identity){
            $before=$current.last
            if([decimal]$Snapshot.sequence -lt [decimal]$before.sequence){$reason='source_sequence_regressed'}
            foreach($metric in $lane.counters.PSObject.Properties){
                if([decimal]$metric.Value -lt [decimal]$before.counters.($metric.Name)){$reason='counter_regressed';break}
            }
            if(-not $reason -and [decimal]$Snapshot.monotonicNs -le [decimal]$before.monotonicNs){
                if($Snapshot.sequence -eq $before.sequence -and $Snapshot.monotonicNs -eq $before.monotonicNs -and
                    ($lane.counters|ConvertTo-Json -Compress) -eq ($before.counters|ConvertTo-Json -Compress)){continue}
                $reason='source_clock_not_increasing'
            }
            if($reason){$Accumulator.blocked[$identity]=$reason}
        }
        if($reason){
            $key=$name+':'+$reason
            if(-not $Accumulator.exclusions.ContainsKey($key)){$Accumulator.exclusions[$key]=0}
            $Accumulator.exclusions[$key]++
            $Accumulator.current.Remove($name)
            continue
        }
        $point=[pscustomobject]@{observedUtc=$Snapshot.observedUtc;emittedUtc=$Snapshot.emittedUtc;phase=$Snapshot.phase;
            sequence=$Snapshot.sequence;monotonicNs=$Snapshot.monotonicNs;counters=$lane.counters;
            controllerStages=$lane.controllerStages;advanceTiming=$lane.advanceTiming;updaterTiming=$lane.updaterTiming}
        if($null -eq $current -or $current.identity -ne $identity){
            $Accumulator.serial++
            $current=[pscustomobject]@{identity=$identity;segment=$Accumulator.serial;lane=$name;generation=$Snapshot.generation;
                nativeGeneration=$Snapshot.nativeGeneration;sessionId=$Snapshot.sessionId;controllerPid=$lane.controllerPid;
                controllerCreationTicks=$lane.controllerCreationTicks;validSamples=1;first=$point;last=$point;
                nativeTimingIssues=@{advanceTiming=$null;updaterTiming=$null}}
            foreach($kind in @('advanceTiming','updaterTiming')){
                $check=Get-Bf2NativeTimingDelta $point.$kind $point.$kind $kind
                if($check.status -ne 'measured'){$current.nativeTimingIssues[$kind]=$check.reason}
            }
            $null=$Accumulator.segments.Add($current);$Accumulator.current[$name]=$current
        }else{
            foreach($kind in @('advanceTiming','updaterTiming')){
                if(-not $current.nativeTimingIssues[$kind]){
                    $check=Get-Bf2NativeTimingDelta $current.last.$kind $point.$kind $kind
                    if($check.status -ne 'measured'){$current.nativeTimingIssues[$kind]=$check.reason}
                }
            }
            $current.validSamples++;$current.last=$point
        }
    }
}

function Get-Bf2AiActivitySummary {
    param([hashtable]$Accumulator)
    $lanes=@()
    foreach($segment in $Accumulator.segments){
        $seconds=[double](([decimal]$segment.last.monotonicNs-[decimal]$segment.first.monotonicNs)/[decimal]'1000000000')
        $measured=$segment.validSamples -ge 2 -and $seconds -gt 0
        $delta=$null
        if($measured){
            $values=[ordered]@{}
            foreach($metric in $segment.last.counters.PSObject.Properties){$values[$metric.Name]=[string]([decimal]$metric.Value-[decimal]$segment.first.counters.($metric.Name))}
            $delta=[pscustomobject]$values
        }
        $lanes+=[pscustomobject]@{lane=$segment.lane;generation=$segment.generation;nativeGeneration=$segment.nativeGeneration;
            sessionId=$segment.sessionId;segment=$segment.segment;controllerPid=$segment.controllerPid;controllerCreationTicks=$segment.controllerCreationTicks;
            status=if($measured){'measured'}else{'insufficient'};reason=if($measured){$null}else{'fewer_than_two_distinct_fresh_samples'};
            phase=$Accumulator.latestPhase;firstPhase=$segment.first.phase;lastPhase=$segment.last.phase;validSamples=$segment.validSamples;
            firstSampleUtc=$segment.first.observedUtc;lastSampleUtc=$segment.last.observedUtc;
            firstEmittedUtc=$segment.first.emittedUtc;lastEmittedUtc=$segment.last.emittedUtc;observedSeconds=$seconds;
            firstSequence=$segment.first.sequence;lastSequence=$segment.last.sequence;
            firstCounters=$segment.first.counters;lastCounters=$segment.last.counters;deltaCounters=$delta;
            firstControllerStages=$segment.first.controllerStages;lastControllerStages=$segment.last.controllerStages;
            firstAdvanceTiming=$segment.first.advanceTiming;lastAdvanceTiming=$segment.last.advanceTiming;
            firstUpdaterTiming=$segment.first.updaterTiming;lastUpdaterTiming=$segment.last.updaterTiming;
            advanceTimingDelta=(Get-Bf2NativeTimingDelta $segment.first.advanceTiming $segment.last.advanceTiming 'advanceTiming' $(if($measured){$segment.nativeTimingIssues['advanceTiming']}else{'fewer_than_two_distinct_fresh_samples'}));
            updaterTimingDelta=(Get-Bf2NativeTimingDelta $segment.first.updaterTiming $segment.last.updaterTiming 'updaterTiming' $(if($measured){$segment.nativeTimingIssues['updaterTiming']}else{'fewer_than_two_distinct_fresh_samples'}))}
    }
    return [pscustomobject]@{schema='BF2OE_AI_ACTIVITY_V1';latestPhase=$Accumulator.latestPhase;serviceStatus=$Accumulator.serviceStatus;lanes=$lanes;exclusions=$Accumulator.exclusions;
        coverage='Fresh emitted timestamps inside this capture, matching session/generation/controller identities only. Missing/partial/non-running snapshots split windows; counter or clock regression blocks that identity. Zero is measured only between two valid snapshots. serviceStatus is the last identity-verified complete producer state, may predate capture, and never authorizes counter windows. These are telemetry counter windows, not FPS or exact OS CPU interval boundaries.'}
}

function ConvertTo-Bf2AiCpuDelta {
    param($Current, $Previous, [string]$Role)
    $threads=@();$seconds=$null;$user=$null;$kernel=$null;$cores=$null
    if($null -ne $Previous -and $Current.CreationTicks -eq $Previous.CreationTicks -and $Current.Status -eq 'available') {
        $seconds=($Current.MonotonicTicks-$Previous.MonotonicTicks)/[double][Diagnostics.Stopwatch]::Frequency
        if($seconds -gt 0 -and $Current.UserTicks -ge $Previous.UserTicks -and $Current.KernelTicks -ge $Previous.KernelTicks) {
            $user=($Current.UserTicks-$Previous.UserTicks)/1e7;$kernel=($Current.KernelTicks-$Previous.KernelTicks)/1e7
            $cores=($user+$kernel)/$seconds
            $old=@{};foreach($thread in $Previous.Threads){$old[$thread.Tid.ToString()+'_'+$thread.CreationTicks.ToString()]=$thread}
            foreach($thread in $Current.Threads) {
                $key=$thread.Tid.ToString()+'_'+$thread.CreationTicks.ToString()
                if(-not $old.ContainsKey($key)){continue};$before=$old[$key]
                $elapsed=($thread.MonotonicTicks-$before.MonotonicTicks)/[double][Diagnostics.Stopwatch]::Frequency
                if($elapsed -le 0 -or $thread.UserTicks -lt $before.UserTicks -or $thread.KernelTicks -lt $before.KernelTicks){continue}
                $u=($thread.UserTicks-$before.UserTicks)/1e7;$k=($thread.KernelTicks-$before.KernelTicks)/1e7
                $threads += [pscustomobject]@{tid=$thread.Tid;creationTicks=[string]$thread.CreationTicks;seconds=$elapsed;userSeconds=$u;kernelSeconds=$k;coreEquivalents=($u+$k)/$elapsed}
            }
        }
    }
    [pscustomobject]@{pid=$Current.Pid;creationTicks=[string]$Current.CreationTicks;role=$Role;status=$Current.Status;
        error=$Current.Error;imagePath=$Current.ImagePath;seconds=$seconds;userSeconds=$user;kernelSeconds=$kernel;coreEquivalents=$cores;
        missingThreads=$Current.MissingThreads;observedThreadCount=$Current.Threads.Count;
        hottestThreads=@($threads|Sort-Object coreEquivalents -Descending|Select-Object -First 8)}
}

function Invoke-Bf2AiCpuCapture {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][int]$TargetPid,
        [Parameter(Mandatory=$true)][long]$ExpectedCreation,
        [Parameter(Mandatory=$true)][string]$OutputDirectory,
        [ValidateRange(2,300)][int]$Seconds=30,
        [ValidateRange(1,10)][double]$IntervalSeconds=2,
        [ValidateLength(0,120)][string]$Label='',
        [string]$SessionRoot=(Join-Path $env:LOCALAPPDATA 'BF2OE\AIServiceSessions'),
        [string]$CancellationPath='')
    Set-StrictMode -Off
    $null=New-Item -ItemType Directory -Path $OutputDirectory -Force
    $output=[IO.Path]::GetFullPath($OutputDirectory)
    $samplesPath=Join-Path $output 'cpu-samples.jsonl';$summaryPath=Join-Path $output 'cpu-summary.json'
    if(Test-Path -LiteralPath $samplesPath){throw 'Capture output already contains cpu-samples.jsonl; choose a new directory'}
    $utf8=New-Object Text.UTF8Encoding($false)
    $previous=@{};$aggregates=@{};$threadTotals=@{};$sessionPaths=@{};$samples=0;$status='completed';$targetExited=$false
    $captureStartedUtc=[DateTime]::UtcNow;$activity=New-Bf2AiActivityAccumulator
    $clock=[Diagnostics.Stopwatch]::StartNew();$lastRoles=$null;$roleRefresh=-10.0;$monitorCpu=[Diagnostics.Process]::GetCurrentProcess().TotalProcessorTime.TotalSeconds
    $next=0.0
    while($true) {
        if($CancellationPath -and (Test-Path -LiteralPath $CancellationPath)){$status='cancelled';break}
        if($null -eq $lastRoles -or $clock.Elapsed.TotalSeconds-$roleRefresh -ge 4) {
            $lastRoles=Get-Bf2AiCaptureRoles -TargetPid $TargetPid -ExpectedCreation $ExpectedCreation -SessionRoot $SessionRoot
            if($lastRoles.generation){$sessionPaths[$lastRoles.generation]=$true}
            $roleRefresh=$clock.Elapsed.TotalSeconds
        }
        $roleMap=@{};foreach($role in $lastRoles.roles){$roleMap[[int]$role.pid]=$role}
        if(-not $roleMap.ContainsKey($TargetPid)){$status=$lastRoles.targetStatus;$targetExited=$status -in @('target-exited','target-identity-changed');break}
        $rows=@([Bf2AiCpu.Native]::Read([int[]]@($roleMap.Keys)));$deltas=@()
        $nextPrevious=@{}
        foreach($row in $rows) {
            $role=$roleMap[$row.Pid]
            if($row.Status -eq 'available' -and $row.CreationTicks -ne $role.creationTicks){$row.Status='identity-changed'}
            if($row.Pid -eq $TargetPid -and $row.Status -ne 'available'){
                $targetExited=$row.Status -in @('exited','identity-changed')
                $status=if($row.Status -eq 'identity-changed'){'target-identity-changed'}elseif($targetExited){'target-exited'}else{'target-unavailable'}
            }
            $key=$row.Pid.ToString()+'_'+$row.CreationTicks.ToString()
            $before=if($previous.ContainsKey($key)){$previous[$key]}else{$null}
            $delta=ConvertTo-Bf2AiCpuDelta -Current $row -Previous $before -Role $role.role
            $deltas+=$delta
            if($null -ne $delta.coreEquivalents) {
                if(-not $aggregates.ContainsKey($key)){$aggregates[$key]=[pscustomobject]@{pid=$row.Pid;creationTicks=[string]$row.CreationTicks;role=$role.role;observedSeconds=0.0;userSeconds=0.0;kernelSeconds=0.0;peakCoreEquivalents=0.0}}
                $sum=$aggregates[$key];$sum.observedSeconds+=$delta.seconds;$sum.userSeconds+=$delta.userSeconds;$sum.kernelSeconds+=$delta.kernelSeconds
                $sum.peakCoreEquivalents=[Math]::Max($sum.peakCoreEquivalents,$delta.coreEquivalents)
                foreach($thread in $delta.hottestThreads){$tkey=$key+'_'+$thread.tid+'_'+$thread.creationTicks
                    if(-not $threadTotals.ContainsKey($tkey)){$threadTotals[$tkey]=[pscustomobject]@{pid=$row.Pid;role=$role.role;tid=$thread.tid;creationTicks=$thread.creationTicks;observedSeconds=0.0;cpuSeconds=0.0;peakCoreEquivalents=0.0}}
                    $sumThread=$threadTotals[$tkey];$sumThread.observedSeconds+=$thread.seconds;$sumThread.cpuSeconds+=$thread.userSeconds+$thread.kernelSeconds
                    $sumThread.peakCoreEquivalents=[Math]::Max($sumThread.peakCoreEquivalents,$thread.coreEquivalents)
                }
            }
            if($row.Status -eq 'available'){$nextPrevious[$key]=$row}
        }
        $previous=$nextPrevious
        $activitySnapshot=Get-Bf2AiActivitySnapshot -Roles $lastRoles -Processes $rows -TargetPid $TargetPid -ExpectedCreation $ExpectedCreation -CaptureStartedUtc $captureStartedUtc
        Add-Bf2AiActivitySnapshot -Accumulator $activity -Snapshot $activitySnapshot
        $sampleQpc=[Diagnostics.Stopwatch]::GetTimestamp();$sampleUtc=[DateTime]::UtcNow
        $targetCounter=@($rows|Where-Object{$_.Pid -eq $TargetPid})[0]
        $value=[pscustomobject]@{schema='BF2OE_OS_CPU_V1';utc=$sampleUtc.ToString('o');qpc=[string]$sampleQpc;targetQpc=[string]$targetCounter.MonotonicTicks;qpcFrequency=[string][Diagnostics.Stopwatch]::Frequency;elapsedSeconds=$clock.Elapsed.TotalSeconds;
            label=$Label;targetPid=$TargetPid;targetCreationTicks=[string]$ExpectedCreation;session=$lastRoles.generation;processes=$deltas;aiActivity=$activitySnapshot}
        $raw=($value|ConvertTo-Json -Depth 10 -Compress)+[Environment]::NewLine
        if((Test-Path -LiteralPath $samplesPath) -and (Get-Item -LiteralPath $samplesPath).Length -gt 8MB){
            $rotated=Join-Path $output 'cpu-samples.previous.jsonl';[IO.File]::Copy($samplesPath,$rotated,$true);[IO.File]::WriteAllText($samplesPath,'',$utf8)
        }
        [IO.File]::AppendAllText($samplesPath,$raw,$utf8);$samples++
        if($status -ne 'completed' -or $clock.Elapsed.TotalSeconds -ge $Seconds){break}
        $next=[Math]::Min($Seconds,$next+$IntervalSeconds)
        while($clock.Elapsed.TotalSeconds -lt $next){
            if($CancellationPath -and (Test-Path -LiteralPath $CancellationPath)){$status='cancelled';break}
            Start-Sleep -Milliseconds ([int][Math]::Min(200,[Math]::Max(1,($next-$clock.Elapsed.TotalSeconds)*1000)))
        }
        if($status -eq 'cancelled'){break}
    }
    $processTotals=@($aggregates.Values|ForEach-Object{
        $_|Add-Member -NotePropertyName averageCoreEquivalents -NotePropertyValue (($_.userSeconds+$_.kernelSeconds)/$_.observedSeconds) -PassThru
    }|Sort-Object averageCoreEquivalents -Descending)
    $summary=[pscustomobject]@{schema='BF2OE_OS_CPU_SUMMARY_V1';status=$status;targetExited=$targetExited;
        targetPid=$TargetPid;targetCreationTicks=[string]$ExpectedCreation;label=$Label;requestedSeconds=$Seconds;
        elapsedSeconds=$clock.Elapsed.TotalSeconds;intervalSeconds=$IntervalSeconds;samples=$samples;
        units='coreEquivalents: 1.0 = one logical CPU continuously busy; process CPU is all threads, hottest thread is not identified as main thread';
        scope='OS process/thread counters and bounded read-only AI telemetry files; no game-memory reads, thread suspension, affinity or game settings changes';
        collectorCpuSeconds=([Diagnostics.Process]::GetCurrentProcess().TotalProcessorTime.TotalSeconds-$monitorCpu);
        processes=$processTotals;hottestThreads=@($threadTotals.Values|Sort-Object peakCoreEquivalents -Descending|Select-Object -First 16);
        session=$lastRoles.generation;sessionsObserved=@($sessionPaths.Keys);summaryPath=$summaryPath;samplesPath=$samplesPath;aiActivity=(Get-Bf2AiActivitySummary $activity);
        coverage='Threads must survive both reads. Per-interval top eight threads retained; short-lived/missing threads remain in process CPU, not attributed to zero.'}
    [IO.File]::WriteAllText($summaryPath,($summary|ConvertTo-Json -Depth 10),$utf8)
    return $summary
}
