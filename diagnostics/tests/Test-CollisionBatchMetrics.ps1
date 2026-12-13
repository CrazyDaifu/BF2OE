param([string]$OutputDirectory=(Join-Path $PSScriptRoot '../../temp/collision-metrics-reader-20261105'))
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../AIPerformance.Collision.ps1')
$testRoot=[IO.Path]::GetFullPath($OutputDirectory);$null=New-Item -ItemType Directory -Path $testRoot -Force
$cpp=Join-Path $testRoot 'OwnCollision.cpp';$exe=Join-Path $testRoot 'OwnCollision.exe'
@'
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
struct Bin {DWORD eligible,samples;unsigned __int64 sum,min,max,contacts;DWORD zero,hist[16],reserved;};
struct Metrics {DWORD magic,version,bytes,revision,enabled,owner,status,mask,lost,unmatched,migrated,backwards,invalid,generation,reserved[2];Bin bins[4];};
static_assert(sizeof(Bin)==112,"bin ABI");static_assert(sizeof(Metrics)==512,"block ABI");
#pragma section(".cbm",read,write)
__declspec(allocate(".cbm")) __declspec(align(8)) Metrics metrics={0x314d4243,1,512,0,0,0,0,63};
static void ChangeHeaderBase(bool bad){auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));auto* nt=reinterpret_cast<IMAGE_NT_HEADERS*>(base+reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);static DWORD original=nt->OptionalHeader.ImageBase;DWORD old=0;VirtualProtect(base,4096,PAGE_READWRITE,&old);nt->OptionalHeader.ImageBase=bad?0x12345000:original;VirtualProtect(base,4096,old,&old);}
int main(){std::puts("ready");std::fflush(stdout);char cmd[100];while(std::fgets(cmd,sizeof cmd,stdin)){
 if(!std::strncmp(cmd,"quit",4))break;
 if(!std::strncmp(cmd,"prime",5)){metrics.revision++;auto& b=metrics.bins[1];b.eligible=5;b.samples=1;b.sum=9007199254740993ULL;b.min=100;b.max=9007199254740999ULL;b.contacts=9007199254741001ULL;b.hist[15]=1;b.reserved=10;metrics.revision++;}
 else if(!std::strncmp(cmd,"eligible",8)){metrics.revision++;metrics.status=1;metrics.owner=GetCurrentThreadId();metrics.bins[1].eligible++;metrics.revision++;}
 else if(!std::strncmp(cmd,"sample",6)){metrics.revision++;metrics.status=1;metrics.owner=GetCurrentThreadId();auto& b=metrics.bins[1];b.eligible+=128;b.samples+=2;b.sum+=17;b.contacts+=9;b.zero++;b.hist[0]++;b.hist[15]++;b.reserved+=7;metrics.lost+=2;metrics.unmatched++;metrics.migrated+=3;metrics.backwards+=4;metrics.invalid+=5;metrics.revision++;}
 else if(!std::strncmp(cmd,"tear",4)){metrics.revision|=1;}
 else if(!std::strncmp(cmd,"stable",6)){if(metrics.revision&1)metrics.revision++;}
 else if(!std::strncmp(cmd,"enable",6)){metrics.enabled=1;}
 else if(!std::strncmp(cmd,"disable",7)){metrics.enabled=0;}
 else if(!std::strncmp(cmd,"wrap",4)){metrics.generation=0xffffffff;}
 else if(!std::strncmp(cmd,"badmagic",8)){metrics.magic=0;}
 else if(!std::strncmp(cmd,"goodmagic",9)){metrics.magic=0x314d4243;}
 else if(!std::strncmp(cmd,"unsupported",11)){metrics.status=2;}
 else if(!std::strncmp(cmd,"badbase",7)){ChangeHeaderBase(true);}
 else if(!std::strncmp(cmd,"goodbase",8)){ChangeHeaderBase(false);}
 std::printf("%lu %lu %lu\n",metrics.enabled,metrics.generation,metrics.revision);std::fflush(stdout);
 }return 0;}
'@ |Set-Content -LiteralPath $cpp -Encoding ascii
$build=Join-Path $testRoot 'build.cmd'
@'
@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /O2 /W4 /MT OwnCollision.cpp /Fe:OwnCollision.exe /Fo:OwnCollision.obj /link /DYNAMICBASE:NO /FIXED
if errorlevel 1 exit /b %errorlevel%
cl /nologo /O2 /W4 /MT OwnCollision.cpp /Fe:OwnCollisionAslr.exe /Fo:OwnCollisionAslr.obj /link /DYNAMICBASE /FIXED:NO
exit /b %errorlevel%
'@ |Set-Content -LiteralPath $build -Encoding ascii
& cmd.exe /c $build *> (Join-Path $testRoot 'build.log');if($LASTEXITCODE){throw 'owned fixture compile failed'}
$bytes=[IO.File]::ReadAllBytes($exe);$pe=[BitConverter]::ToInt32($bytes,60);$opt=$pe+24;$sectionCount=[BitConverter]::ToUInt16($bytes,$pe+6);$table=$opt+[BitConverter]::ToUInt16($bytes,$pe+20);$blockSection=-1
for($i=0;$i -lt $sectionCount;$i++){$at=$table+$i*40;if([Text.Encoding]::ASCII.GetString($bytes,$at,8).Trim([char]0) -eq '.cbm'){$blockSection=$at}}
if($blockSection -lt 0){throw 'owned diagnostic section missing'}
$layout=@{Rva=[BitConverter]::ToInt32($bytes,$blockSection+12);RawOffset=[BitConverter]::ToInt32($bytes,$blockSection+20);ImageSize=[BitConverter]::ToInt32($bytes,$opt+56)}
$checks=New-Object Collections.Generic.List[string]
function Check($value,[string]$name){if(-not $value){throw ('FAIL '+$name)};$checks.Add($name);Write-Output ('PASS '+$name)}
function NewOut([string]$name){return (Join-Path $testRoot $name)}
$wrapBefore=New-Object byte[] 512;[BitConverter]::GetBytes([uint32]0x314d4243).CopyTo($wrapBefore,0);[BitConverter]::GetBytes([uint32]1).CopyTo($wrapBefore,4);[BitConverter]::GetBytes([uint32]512).CopyTo($wrapBefore,8);[BitConverter]::GetBytes([uint32]63).CopyTo($wrapBefore,28)
[BitConverter]::GetBytes([uint32]4294967294).CopyTo($wrapBefore,284);$wrapAfter=[byte[]]$wrapBefore.Clone();[BitConverter]::GetBytes([uint32]3).CopyTo($wrapAfter,284)
$wrapRows=[Bf2Collision.Native]::Delta([Bf2Collision.Native]::Decode($wrapBefore),[Bf2Collision.Native]::Decode($wrapAfter))
Check ($wrapRows[1].farBotReducedBatches -eq 5 -and $wrapRows[1].counterWrapObserved) 'far bot counter wrap uses u32 delta and is flagged'
$info=New-Object Diagnostics.ProcessStartInfo($exe);$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$process=New-Object Diagnostics.Process;$process.StartInfo=$info
function Command([string]$text){$process.StandardInput.WriteLine($text);$process.StandardInput.Flush();$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000)){throw 'owned fixture command timeout'};return $task.Result}
function StartOwned {return (Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $exe @layout)}
$session=$null
try{
 if(-not $process.Start()){throw 'owned fixture start failed'};$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000) -or $task.Result -ne 'ready'){throw 'owned fixture startup failed'};$script:creation=$process.StartTime.ToUniversalTime().ToFileTimeUtc()
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation ($script:creation+1) -ExePath $exe @layout
 Check ($bad.status -eq 'unavailable' -and (Command 'state').StartsWith('0 ')) 'wrong creation cannot arm owned target'
 $wrong=Join-Path $testRoot 'WrongPath.exe';Copy-Item -LiteralPath $exe -Destination $wrong -Force
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $wrong @layout
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'mismatch') 'image path mismatch refused'
 $wrongLayout=$layout.Clone();$wrongLayout.RawOffset++
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $exe @wrongLayout
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'offset') 'generated raw offset mismatch refused'
 $wrongLayout=$layout.Clone();$wrongLayout.ImageSize+=4096
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $exe @wrongLayout
 Check ($bad.status -eq 'unavailable') 'generated image size mismatch refused'
 $mutated=[byte[]]$bytes.Clone();[BitConverter]::GetBytes([uint32]3758096448).CopyTo($mutated,$blockSection+36);$badExe=Join-Path $testRoot 'ExecutableBlock.exe';[IO.File]::WriteAllBytes($badExe,$mutated)
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $badExe @layout
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'non-executable') 'executable diagnostic section refused before remote writes'
 $mutated=[byte[]]$bytes.Clone();$mutated[$layout.RawOffset]=0;$badExe=Join-Path $testRoot 'BadMagic.exe';[IO.File]::WriteAllBytes($badExe,$mutated)
 $bad=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $script:creation -ExePath $badExe @layout
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'ABI') 'disk ABI mismatch refused'
 $session=StartOwned;$empty=Stop-Bf2CollisionCapture $session (NewOut 'no-batches')
 Check ($empty.status -eq 'unavailable' -and $empty.reason -eq 'no_batches_observed' -and -not $empty.timingAvailable -and $empty.disableConfirmed) 'no eligible batches is unavailable rather than zero collision cost'
 $session=StartOwned;$null=Command 'eligible';$unsampled=Stop-Bf2CollisionCapture $session (NewOut 'no-samples')
 Check ($unsampled.status -eq 'unavailable' -and $unsampled.reason -eq 'no_timed_samples' -and -not $unsampled.timingAvailable -and $null -eq $unsampled.bins[1].meanElapsedTicks) 'eligible batches without sampled timing do not become zero mean'
 $null=Command 'enable';$bad=StartOwned
 Check ($bad.status -eq 'unavailable' -and $bad.reason -match 'already enabled' -and (Command 'state').StartsWith('1 ')) 'preexisting enabled session never taken over or disabled'
 $null=Command 'disable';$null=Command 'wrap';$null=Command 'prime';$session=StartOwned
 Check ($session.status -eq 'recording' -and (Command 'state').StartsWith('1 1 ')) 'real owned x86 PE block armed and generation wraps past zero'
 $probe=Join-Path $testRoot 'LeaseProbe.ps1';$module=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../AIPerformance.Collision.ps1'))
 $probeText=". '"+$module.Replace("'","''")+"'`n"+'$s=Start-Bf2CollisionCapture -TargetPid '+$process.Id+' -ExpectedCreation '+$script:creation+" -ExePath '"+$exe.Replace("'","''")+"' -Rva "+$layout.Rva+' -RawOffset '+$layout.RawOffset+' -ImageSize '+$layout.ImageSize+'; $s | ConvertTo-Json -Compress'
 [IO.File]::WriteAllText($probe,$probeText)
 $lease=& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $probe|ConvertFrom-Json
 Check ($lease.status -eq 'unavailable' -and $lease.reason -match 'lease') 'separate collector process cannot acquire PID/creation lease'
 $null=Command 'sample';$snapshot=Read-Bf2CollisionCapture $session
 Check ($null -ne $snapshot -and $snapshot.raw.Length -eq 512 -and $snapshot.bins[1].sumElapsedTscTicks -eq '9007199254741010') 'stable real memory snapshot preserves U64 above double exact integer range'
 $summary=Stop-Bf2CollisionCapture $session (NewOut 'complete')
 Check ($summary.status -eq 'complete' -and $summary.disableConfirmed -and (Command 'state').StartsWith('0 ')) 'stop disables first and closes live capture'
 $row=$summary.bins[1]
 Check ($row.eligibleBatches -eq 128 -and $row.timedSamples -eq 2 -and $row.sumElapsedTscTicks -eq '17' -and $row.meanElapsedTicks -eq '8.5') 'window counts and tick delta remain exact'
 Check ($row.contactSum -eq '9' -and $row.zeroContactSamples -eq 1 -and $row.histogram[0] -eq 1 -and $row.histogram[15] -eq 1) 'contact and histogram cumulative deltas decoded'
 Check ($row.farBotReducedBatches -eq 7 -and $null -eq $summary.bins[0].farBotReducedBatches -and $null -eq $summary.bins[2].farBotReducedBatches) 'far bot reduced batch counter is a three-probe baseline delta only'
 Check ($row.lifetimeMinElapsedTscTicks -eq '100' -and $row.lifetimeMaxElapsedTscTicks -eq '9007199254740999') 'min/max retain lifetime values without subtracting baseline'
 Check ($summary.errors.lostActive -eq 2 -and $summary.errors.unmatchedEnd -eq 1 -and $summary.errors.migrated -eq 3 -and $summary.errors.backwards -eq 4 -and $summary.errors.invalidContacts -eq 5) 'native rejection counters preserved separately'
 $saved=Get-Content -LiteralPath $summary.summaryPath -Raw|ConvertFrom-Json
 Check ($saved.bins[1].sumElapsedTscTicks -is [string] -and $saved.baseline.bins[1].sumElapsedTscTicks -eq '9007199254740993' -and $saved.last.enabled -eq 0) 'JSON precision and post-disable endpoint persisted'
 Check ((Get-Item (Join-Path (NewOut 'complete') 'collision-baseline.bin')).Length -eq 512 -and (Get-Item (Join-Path (NewOut 'complete') 'collision-last.bin')).Length -eq 512) 'two bounded raw snapshots persisted'
 $again=Stop-Bf2CollisionCapture $session (NewOut 'complete')
 Check ([object]::ReferenceEquals($again,$summary) -and $again.status -eq 'complete') 'stop is idempotent and keeps original report'
 $session=StartOwned;$null=Command 'tear';$torn=Read-Bf2CollisionCapture $session
 Check ($null -eq $torn -and $session.lastReadStatus -eq 'unstable_snapshot') 'odd revision discarded within bounded retries'
 $cancel=Stop-Bf2CollisionCapture $session (NewOut 'cancel-unstable')
 Check ($cancel.disableConfirmed -and $cancel.status -eq 'unavailable' -and $null -eq $cancel.last -and (Command 'state').StartsWith('0 ')) 'cancel cleanup disables even while final snapshot remains torn'
 $null=Command 'stable';$session=StartOwned;$null=Command 'badmagic';$unavailable=Read-Bf2CollisionCapture $session
 Check ($null -eq $unavailable -and $session.status -eq 'unavailable') 'reader exception returns unavailable instead of aborting caller'
 $failed=Stop-Bf2CollisionCapture $session (NewOut 'bad-live-header')
 Check ($failed.disableConfirmed -and (Command 'state').StartsWith('0 ')) 'owned control is disabled on same handle even after live ABI read failure'
 $null=Command 'goodmagic';$session=StartOwned
 try{throw (New-Object OperationCanceledException 'owned cancellation')}catch{}finally{$cancel=Stop-Bf2CollisionCapture $session (NewOut 'cancel-finally')}
 Check ($cancel.disableConfirmed -and (Command 'state').StartsWith('0 ')) 'caller cancellation finally restores enabled zero and releases lease'
 $badSummary=Stop-Bf2CollisionCapture $bad (NewOut 'unavailable')
 Check ($badSummary.status -eq 'unavailable' -and (Test-Path -LiteralPath (Join-Path (NewOut 'unavailable') 'collision-summary.json'))) 'unavailable start still exports bounded summary'
 $session=StartOwned;$null=Command 'unsupported';$unsupported=Stop-Bf2CollisionCapture $session (NewOut 'unsupported')
 Check ($unsupported.status -eq 'unavailable' -and -not $unsupported.timingAvailable -and $unsupported.reason -eq 'rdtscp_invariant_unsupported' -and $unsupported.disableConfirmed) 'unsupported native timer reported without CPU-time conversion'
}finally{
 if($null -ne $session){$null=Stop-Bf2CollisionCapture $session (NewOut 'final-cleanup')}
 if(-not $process.HasExited){$process.StandardInput.WriteLine('quit');$process.StandardInput.Flush();if(-not $process.WaitForExit(3000)){$process.Kill();$process.WaitForExit()}};$process.Dispose()
}
$aslrExe=Join-Path $testRoot 'OwnCollisionAslr.exe';$ab=[IO.File]::ReadAllBytes($aslrExe);$ap=[BitConverter]::ToInt32($ab,60);$ao=$ap+24;$ast=$ao+[BitConverter]::ToUInt16($ab,$ap+20);$as=-1
for($i=0;$i -lt [BitConverter]::ToUInt16($ab,$ap+6);$i++){$at=$ast+$i*40;if([Text.Encoding]::ASCII.GetString($ab,$at,8).Trim([char]0) -eq '.cbm'){$as=$at}}
$aslrLayout=@{Rva=[BitConverter]::ToInt32($ab,$as+12);RawOffset=[BitConverter]::ToInt32($ab,$as+20);ImageSize=[BitConverter]::ToInt32($ab,$ao+56)}
Check (([BitConverter]::ToUInt16($ab,$ao+70) -band 0x40) -ne 0 -and [BitConverter]::ToUInt32($ab,$ao+96+5*8) -ne 0) 'ASLR fixture contains DYNAMICBASE and real relocation directory'
$info=New-Object Diagnostics.ProcessStartInfo($aslrExe);$info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$process=New-Object Diagnostics.Process;$process.StartInfo=$info;$aslrSession=$null
try{
 if(-not $process.Start()){throw 'ASLR fixture start failed'};$task=$process.StandardOutput.ReadLineAsync();if(-not $task.Wait(3000) -or $task.Result -ne 'ready'){throw 'ASLR fixture startup failed'};$created=$process.StartTime.ToUniversalTime().ToFileTimeUtc()
 $actual=[uint64]$process.MainModule.BaseAddress.ToInt64();$preferred=[uint64][BitConverter]::ToUInt32($ab,$ao+28)
 Check ($actual -ne $preferred -and $actual -le [uint32]::MaxValue) 'ASLR fixture actually loads at relocated x86 Toolhelp-compatible base'
 $null=Command 'badbase';$badBase=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $created -ExePath $aslrExe @aslrLayout
 Check ($badBase.status -eq 'unavailable' -and $badBase.reason -match 'ImageBase' -and (Command 'state').StartsWith('0 ')) 'normalization refuses ImageBase that is neither preferred nor actual module base'
 $null=Command 'goodbase';$null=Command 'prime';$aslrSession=Start-Bf2CollisionCapture -TargetPid $process.Id -ExpectedCreation $created -ExePath $aslrExe @aslrLayout
 Check ($aslrSession.status -eq 'recording') 'ASLR ImageBase normalization preserves full remaining PE header validation'
 $null=Command 'sample';$aslrSummary=Stop-Bf2CollisionCapture $aslrSession (NewOut 'aslr')
 Check ($aslrSummary.status -eq 'complete' -and $aslrSummary.disableConfirmed -and $aslrSummary.bins[1].sumElapsedTscTicks -eq '17' -and (Command 'state').StartsWith('0 ')) 'relocated owned process capture and disable complete with exact counters'
 [pscustomobject]@{preferredBase=[string]$preferred;actualBase=[string]$actual;summaryPath=$aslrSummary.summaryPath}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $testRoot 'ASLR.json') -Encoding UTF8
}finally{
 if($null -ne $aslrSession){$null=Stop-Bf2CollisionCapture $aslrSession (NewOut 'aslr-final-cleanup')}
 if(-not $process.HasExited){$process.StandardInput.WriteLine('quit');$process.StandardInput.Flush();if(-not $process.WaitForExit(3000)){$process.Kill();$process.WaitForExit()}};$process.Dispose()
}
$report=[pscustomobject]@{status='PASS';scope='owned x86 EXE RW diagnostic section only; no BF2 access';count=$checks.Count;checks=@($checks)}
$report|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $testRoot 'RESULT.json') -Encoding UTF8
Remove-Item -LiteralPath (Join-Path $testRoot 'OwnCollision.obj') -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path $testRoot 'OwnCollisionAslr.obj') -ErrorAction SilentlyContinue
$report





