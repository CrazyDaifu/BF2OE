param([Parameter(Mandatory=$true)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
. (Join-Path (Split-Path $PSScriptRoot -Parent) 'AIPerformance.Frames.ps1')
$null=New-Item -ItemType Directory -Path $OutputDirectory -Force
$stats=[pscustomobject]@{averageFps=100;low1Fps=80;low01Fps=$null;p50Ms=10;p95Ms=12;p99Ms=14;p999Ms=20;maxMs=20}
$stream=[pscustomobject]@{segment=-1;swapchain='0x100';runtime='D3D9';present=$stats}
$summary=[pscustomobject]@{streams=@($stream);firstQpc=100;lastQpc=200;qpcFrequency=100;reportPath=(Join-Path $OutputDirectory 'en.html')}
$points=@([pscustomobject]@{swapchain='0x100';runtime='D3D9';timeSeconds=0.5;frameMs=10})
Write-Bf2FrameReport $summary $points 'en'
$english=[IO.File]::ReadAllText($summary.reportPath)
if($english -notmatch 'BF2OE frame time' -or $english -notmatch 'Average FPS' -or $english -notmatch '100\.00' -or $english -notmatch 'unknown' -or $english -match '[\u4e00-\u9fff]'){throw 'English frame report is missing localized text or data.'}
$englishLoss=Add-Bf2FrameLossWarning $english 'en'
if($englishLoss -notmatch 'ETW events were lost' -or $englishLoss -notmatch 'incomplete'){throw 'English incomplete-frame warning missing.'}
$summary.reportPath=Join-Path $OutputDirectory 'zh.html'
Write-Bf2FrameReport $summary $points
$chinese=[IO.File]::ReadAllText($summary.reportPath)
if($chinese -notmatch 'BF2OE 帧时间' -or $chinese -notmatch '平均 FPS' -or $chinese -notmatch '100\.00' -or $chinese -notmatch 'unknown'){throw 'Default Chinese report or metrics changed.'}
$chineseLoss=Add-Bf2FrameLossWarning $chinese
if($chineseLoss -notmatch 'ETW 事件丢失' -or $chineseLoss -notmatch '样本不完整'){throw 'Chinese incomplete-frame warning missing.'}
Write-Output 'PASS bilingual HTML reports, metric values, unknown and loss warnings'
