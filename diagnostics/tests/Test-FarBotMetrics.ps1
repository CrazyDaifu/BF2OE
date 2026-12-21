# Offline CCM compatibility and gate accounting. No game or executable required.
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Collision.ps1')
function Set-CandidateWord([byte[]]$Block,[int]$Offset,[uint32]$Value){
    [BitConverter]::GetBytes($Value).CopyTo($Block,$Offset)
}
function Test-RejectedCandidate([byte[]]$Block){
    try { $null=[Bf2Collision.Native]::DecodeCandidate($Block) }
    catch { return }
    throw 'Malformed candidate snapshot accepted'
}
$old=New-Object byte[] 160
Set-CandidateWord $old 0 0x314d4343
Set-CandidateWord $old 4 1
Set-CandidateWord $old 8 160
if($null -ne [Bf2Collision.Native]::DecodeCandidate($old).farBot){throw 'Legacy gates must remain unknown'}
$block=New-Object byte[] 256
$old.CopyTo($block,0)
Set-CandidateWord $block 4 2
Set-CandidateWord $block 8 256
Set-CandidateWord $block 12 11
Set-CandidateWord $block 16 2
Set-CandidateWord $block 40 9
Set-CandidateWord $block 44 1
Set-CandidateWord $block 96 1
Set-CandidateWord $block 100 1
for($i=0;$i -lt 18;$i++){Set-CandidateWord $block (160+4*$i) ($i+1)}
for($i=0;$i -lt 4;$i++){Set-CandidateWord $block (232+4*$i) (4-$i)}
Set-CandidateWord $block 152 10
Set-CandidateWord $block 156 7
Set-CandidateWord $block 248 1
Set-CandidateWord $block 252 1
$c=[Bf2Collision.Native]::DecodeCandidate($block)
if($c.farBot.Count -ne 26 -or $c.farBot['rootEligible'] -ne 10 -or $c.farBot['rootReused'] -ne 7 -or $c.farBot['disabled'] -ne 1 -or $c.farBot['threadMismatch'] -ne 2 -or
   $c.farBot['localView'] -ne 13 -or $c.farBot['reduced'] -ne 18 -or $c.farBot['nearOtherActor'] -ne 1 -or
   $c.farBot['firstEmptyLaterHit'] -ne 1 -or $c.farBot['allEmpty'] -ne 1){throw 'CCM2 diagnostic field mismatch'}
foreach($offset in 0,4,8,156,236,240,244,248,252){
    $bad=$block.Clone()
    Set-CandidateWord $bad $offset 97
    Test-RejectedCandidate $bad
}
Test-RejectedCandidate $block[0..159]
Write-Output 'PASS legacy / v2 collision diagnostics and rejection cases'
