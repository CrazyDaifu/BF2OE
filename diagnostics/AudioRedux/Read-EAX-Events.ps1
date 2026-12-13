param([Parameter(Mandatory=$true)][string]$Path)
$ErrorActionPreference = 'Stop'
$objects = @{}
$events = @{}
$failures = 0
$recoveries = 0
$parsed = 0
$toActive = 0
$toFloor = 0
foreach ($line in (Get-Content -LiteralPath $Path)) {
    if ($line -notmatch '^EAXEV[12] event=(\w+) .* reverb=(0x[0-9A-F]+) .* pid=(0x[0-9A-F]+)$') { continue }
    $eventName = $Matches[1]
    $objectKey = $Matches[3] + ':' + $Matches[2]
    $parsed++
    if (-not $events.ContainsKey($eventName)) { $events[$eventName] = 0 }
    $events[$eventName]++
    if ($eventName -eq 'object_create' -or -not $objects.ContainsKey($objectKey)) {
        $objects[$objectKey] = New-Object PSObject -Property @{ ProcessAndObject=$objectKey; LastEvent=''; PendingFailure=$false; LastError=''; Epoch=''; LastObservedLevel='unknown'; LastObservedRoom='' }
    }
    $item = $objects[$objectKey]
    if ($eventName -eq 'submit_failed') {
        $failures++
        $item.PendingFailure = $true
        if ($line -match ' detail=(0x[0-9A-F]+) ') { $item.LastError = $Matches[1] }
    }
    if (@('applied','applied_floor','applied_active') -contains $eventName) {
        if ($item.PendingFailure) { $recoveries++; $item.PendingFailure = $false }
        if ($line -match ' room=(0x[0-9A-F]+) ') {
            $room = [BitConverter]::ToInt32([BitConverter]::GetBytes([Convert]::ToUInt32($Matches[1].Substring(2),16)),0)
            $level = 'active'
            if ($room -le -10000) { $level = 'floor' }
            if ($item.LastObservedLevel -eq 'floor' -and $level -eq 'active') { $toActive++ }
            if ($item.LastObservedLevel -eq 'active' -and $level -eq 'floor') { $toFloor++ }
            $item.LastObservedLevel = $level
            $item.LastObservedRoom = $room
        }
    }
    if ($line -match ' epoch=(0x[0-9A-F]+) ') { $item.Epoch = $Matches[1] }
    $item.LastEvent = $eventName
}
Write-Output ('Parsed events: {0}; submit failures: {1}; later accepted on the same object: {2}' -f $parsed,$failures,$recoveries)
Write-Output ('Observed accepted level transitions: floor-to-active={0}; active-to-floor={1}' -f $toActive,$toFloor)
if (-not $parsed) { Write-Output 'No EAXEV1/EAXEV2 events found. This reader requires the frontend event diagnostic log.'; return }
$events.GetEnumerator() | Sort-Object Name | Format-Table Name,Value -AutoSize
$objects.Values | Sort-Object ProcessAndObject | Format-List ProcessAndObject,LastEvent,PendingFailure,LastError,Epoch,LastObservedLevel,LastObservedRoom
Write-Output 'applied/applied_floor/applied_active mean EAXSet returned success on the expected current context. Active means lRoom > -10000, not verified audible wet output.'
Write-Output 'V1 suppresses later ordinary successful level changes, so V1 level transitions may be missing. V2 logs accepted floor/active class changes, not every level value.'
Write-Output 'preset_loaded/device_published are native events, not confirmed match or menu boundaries. An object address may be reused; object_create starts a new lifetime.'
