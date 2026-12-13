param([string]$OutputDirectory=(Join-Path $PSScriptRoot '../../temp/collision-candidate-reader'))
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Collision.ps1')
$testRoot=[IO.Path]::GetFullPath($OutputDirectory);$null=New-Item -ItemType Directory -Path $testRoot -Force
$cpp=Join-Path $testRoot 'OwnedCandidate.cpp';$exe=Join-Path $testRoot 'OwnedCandidate.exe'
@'
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
struct Bin {DWORD eligible,samples;unsigned __int64 sum,min,max,contacts;DWORD zero,hist[16],reserved;};
struct Metrics {DWORD magic,version,bytes,revision,enabled,owner,status,mask,lost,unmatched,migrated,backwards,invalid,generation,reserved[2];Bin bins[4];};
struct Candidate {DWORD magic,version,bytes,generation,completed,missing,duplicate,invalid,lost,other,probe[14],maximum[14],reserved[2];};
static_assert(sizeof(Metrics)==512,"batch ABI");static_assert(sizeof(Candidate)==160,"candidate ABI");
#pragma section(".cbm",read,write)
#pragma section(".ccm",read,write)
__declspec(allocate(".cbm")) __declspec(align(8)) Metrics m={0x314d4243,1,512,0,0,0,0,63};
__declspec(allocate(".ccm")) __declspec(align(8)) Candidate c={0x314d4343,1,160};
static void fresh(){if(c.generation!=m.generation){std::memset(reinterpret_cast<char*>(&c)+12,0,sizeof(c)-12);c.generation=m.generation;}}
int main(){std::puts("ready");std::fflush(stdout);char cmd[100];while(std::fgets(cmd,sizeof cmd,stdin)){
 if(!std::strncmp(cmd,"quit",4))break;
 if(!std::strncmp(cmd,"old",3)){m.revision++;c.generation=0x87654321;c.completed=1;c.probe[0]=5;c.maximum[0]=1;m.revision++;}
 if(!std::strncmp(cmd,"good",4)){m.revision++;fresh();m.owner=GetCurrentThreadId();m.status=1;m.bins[2].eligible+=128;m.bins[2].samples+=2;m.bins[2].sum+=17;c.completed++;c.probe[0]++;c.probe[8]++;c.probe[9]+=2;c.probe[11]++;c.maximum[11]++;c.missing+=2;c.duplicate++;c.invalid++;c.lost++;c.other++;m.revision++;}
 if(!std::strncmp(cmd,"unknown",7)){m.revision++;fresh();m.owner=GetCurrentThreadId();m.status=1;m.bins[2].eligible+=64;m.bins[2].samples++;m.bins[2].sum+=7;c.missing++;m.revision++;}
 if(!std::strncmp(cmd,"badmagic",8)){m.revision++;c.magic=0;m.revision++;}
 if(!std::strncmp(cmd,"goodmagic",9)){m.revision++;c.magic=0x314d4343;m.revision++;}
 if(!std::strncmp(cmd,"badtotal",8)){m.revision++;fresh();c.completed++;c.probe[1]++;m.revision++;}
 if(!std::strncmp(cmd,"tear",4)){m.revision|=1;}
 if(!std::strncmp(cmd,"stable",6)){if(m.revision&1)m.revision++;}
 std::printf("%lu %lu %lu\n",m.enabled,m.generation,m.revision);std::fflush(stdout);
 }return 0;}
'@ | Set-Content -LiteralPath $cpp -Encoding ascii
$build=Join-Path $testRoot 'build.cmd'
@'
@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /O2 /W4 /MT OwnedCandidate.cpp /Fe:OwnedCandidate.exe /Fo:OwnedCandidate.obj /link /DYNAMICBASE:NO /FIXED
exit /b %errorlevel%
'@ | Set-Content -LiteralPath $build -Encoding ascii
& cmd.exe /c $build *> (Join-Path $testRoot 'build.log');if($LASTEXITCODE){throw 'owned candidate fixture compile failed'}
$bytes=[IO.File]::ReadAllBytes($exe);$pe=[BitConverter]::ToInt32($bytes,60);$opt=$pe+24;$count=[BitConverter]::ToUInt16($bytes,$pe+6);$table=$opt+[BitConverter]::ToUInt16($bytes,$pe+20);$sections=@{}
for($i=0;$i -lt $count;$i++){$at=$table+$i*40;$name=[Text.Encoding]::ASCII.GetString($bytes,$at,8).Trim([char]0);if($name -in '.cbm','.ccm'){$sections[$name]=@{rva=[BitConverter]::ToInt32($bytes,$at+12);raw=[BitConverter]::ToInt32($bytes,$at+20)}}}
if(-not $sections.ContainsKey('.cbm') -or -not $sections.ContainsKey('.ccm')){throw 'fixture sections missing'}
$layout=@{Rva=$sections['.cbm'].rva;RawOffset=$sections['.cbm'].raw;ImageSize=[BitConverter]::ToInt32($bytes,$opt+56);CandidateRva=$sections['.ccm'].rva;CandidateRawOffset=$sections['.ccm'].raw}
$checks=New-Object Collections.Generic.List[string]
function Check($value,[string]$name){if(-not $value){throw ('FAIL '+$name)};$checks.Add($name);Write-Output ('PASS '+$name)}
function Out([string]$name){Join-Path $testRoot $name}
$info=New-Object Diagnostics.ProcessStartInfo($exe);$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$process=New-Object Diagnostics.Process;$process.StartInfo=$info
function Command([string]$text){$process.StandardInput.WriteLine($text);$process.StandardInput.Flush();$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000)){throw 'owned fixture command timeout'};return $task.Result}
function StartOwned {Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $exe @layout}
$session=$null
try{
 if(-not $process.Start()){throw 'owned fixture start failed'};$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000) -or $task.Result -ne 'ready'){throw 'owned fixture startup failed'};$script:creation=$process.StartTime.ToUniversalTime().ToFileTimeUtc()
 $null=Command 'old';$session=StartOwned;Check ($session.status -eq 'recording') 'combined capture starts against two owned sections'
 $old=Stop-Bf2CollisionCapture $session (Out 'old');Check ($old.candidates.status -eq 'unavailable' -and $old.candidates.reason -eq 'no_candidate_batches_in_generation') 'old generation is unknown, never subtracted or reported as zero'
 $session=StartOwned;$null=Command 'good';$live=Read-Bf2CollisionCapture $session
 Check ($null -ne $live.candidates -and $live.candidates.generation -eq $live.armGeneration -and $live.candidates.completedBatches -eq 1) 'shared stable snapshot reads matching generation'
 $good=Stop-Bf2CollisionCapture $session (Out 'good');Check ($good.status -eq 'complete' -and $good.candidates.status -eq 'measured' -and $good.disableConfirmed) 'both blocks reported independently and single enable disabled'
 Check ($good.candidates.completedBatches -eq 1 -and $good.candidates.probeHistogram[0] -eq 1 -and $good.candidates.probeHistogram[9] -eq 2 -and $good.candidates.batchMaxHistogram[11] -eq 1) 'probe and per-batch maximum bins retain native counts'
 Check ($good.candidates.unknownMissing -eq 2 -and $good.candidates.unknownDuplicate -eq 1 -and $good.candidates.unknownInvalid -eq 1 -and $good.candidates.unknownLostActive -eq 1 -and $good.candidates.unknownOther -eq 1) 'unknown reasons remain disjoint from zero bin'
 $saved=Get-Content -LiteralPath $good.summaryPath -Raw|ConvertFrom-Json
 Check ($saved.candidates.bucketLabels[11] -eq '768-1023' -and $null -eq $saved.last.candidates.PSObject.Properties['raw'] -and (Get-Item (Join-Path (Out 'good') 'collision-candidates-last.bin')).Length -eq 160) 'human labels, bounded binary and clean JSON saved'
 $session=StartOwned;$null=Command 'unknown';$unknown=Stop-Bf2CollisionCapture $session (Out 'unknown')
 Check ($unknown.candidates.status -eq 'measured' -and $unknown.candidates.completedBatches -eq 0 -and $unknown.candidates.unknownMissing -eq 1 -and $unknown.candidates.probeHistogram[0] -eq 0) 'unknown-only generation has no invented zero probes'
 $session=StartOwned;$null=Command 'good';$null=Command 'badmagic';$bad=Stop-Bf2CollisionCapture $session (Out 'badmagic')
 Check ($bad.status -eq 'complete' -and $bad.candidates.status -eq 'unavailable' -and $bad.candidates.reason -match 'ABI' -and $bad.disableConfirmed) 'bad live candidate ABI does not suppress old batch report'
 $null=Command 'goodmagic';$session=StartOwned;$null=Command 'good';$null=Command 'badtotal';$bad=Stop-Bf2CollisionCapture $session (Out 'badtotal')
 Check ($bad.status -eq 'complete' -and $bad.candidates.status -eq 'unavailable' -and $bad.candidates.reason -match 'histogram totals') 'partial or overflowing histogram rejected without invalidating old counters'
 $session=StartOwned;$null=Command 'tear';$torn=Read-Bf2CollisionCapture $session;Check ($null -eq $torn -and $session.lastReadStatus -eq 'unstable_snapshot') 'odd batch revision blocks combined snapshot'
 $null=Command 'stable';$torn=Stop-Bf2CollisionCapture $session (Out 'torn');Check ($torn.disableConfirmed) 'capture shuts down after torn snapshot'
 $wrong=$layout.Clone();$wrong.CandidateRawOffset++
 $session=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $exe @wrong;$null=Command 'unknown';$bad=Stop-Bf2CollisionCapture $session (Out 'badlayout')
 Check ($bad.status -eq 'complete' -and $bad.candidates.status -eq 'unavailable' -and $bad.candidates.reason -match 'offset') 'bad candidate layout does not disable legacy diagnostics'
}finally{
 if($null -ne $session){$null=Stop-Bf2CollisionCapture $session (Out 'cleanup')}
 if(-not $process.HasExited){$process.StandardInput.WriteLine('quit');$process.StandardInput.Flush();if(-not $process.WaitForExit(3000)){$process.Kill();$process.WaitForExit()}};$process.Dispose()
}
[pscustomobject]@{status='PASS';scope='two owned x86 PE blocks, no BF2 access';count=$checks.Count;checks=@($checks)}|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $testRoot 'RESULT.json') -Encoding UTF8
Remove-Item -LiteralPath (Join-Path $testRoot 'OwnedCandidate.obj') -ErrorAction SilentlyContinue
