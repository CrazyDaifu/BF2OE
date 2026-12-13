"""Validate bilingual AI reports with the DLL-only host fixture; no capture is started."""
import base64
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from test_bilingual_ui import compile_library

ROOT=Path(__file__).resolve().parents[1]

def main():
    if len(sys.argv)!=2:
        raise SystemExit('Usage: test_ai_performance_localization.py <prepared R166 tree>')
    prepared=Path(sys.argv[1]).resolve(strict=True)
    temp_root=ROOT/'temp'
    temp_root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='ai-bilingual-',dir=temp_root) as temp:
        folder=Path(temp)
        dll=folder/'AiPerformanceVerification.dll'
        compile_library(dll,prepared)
        def q(path):return "'"+str(path).replace("'","''")+"'"
        script=r'''
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',__PREF__)
        $assembly=[Reflection.Assembly]::LoadFrom(__DLL__)
        $language=$assembly.GetType('BF2Patcher.UiLanguage')
        $flags=[Reflection.BindingFlags]'Static,NonPublic'
        $set=$language.GetMethod('SetEnglish',$flags)
        $type=$assembly.GetType('BF2Patcher.AiPerformanceDialog')
        Add-Type -AssemblyName System.Web.Extensions
        $json=New-Object System.Web.Script.Serialization.JavaScriptSerializer
        $cpu=$json.DeserializeObject('{"status":"measured","elapsedSeconds":30,"processes":[{"role":"BF2","pid":42,"averageCoreEquivalents":0.5,"observedSeconds":30}],"hottestThreads":[{"role":"BF2","pid":42,"tid":123,"peakCoreEquivalents":0.75}],"aiActivity":{"serviceStatus":{"identityVerified":true,"precedesCapture":true,"state":"running","emittedUtc":"2026-01-01"},"lanes":[{"lane":"route","generation":7,"status":"measured","deltaCounters":{"dispatched":12,"successAdopted":9},"observedSeconds":30,"firstPhase":"running","lastPhase":"running"}]}}')
        $collision=$json.DeserializeObject('{"status":"measured","ownerTid":77,"disableConfirmed":true,"bins":[{"probes":3,"eligibleBatches":100,"timedSamples":2,"meanElapsedTicks":50,"contactSum":4,"farBotReducedBatches":8}],"candidates":{"status":"unavailable","reason":"not sampled"}}')
        $frame=$json.DeserializeObject('{"status":"measured","streams":[{"swapchain":"0x123","runtime":"D3D9","phase":"running","present":{"averageFps":99.5,"low1Fps":77,"low01Fps":null,"p99Ms":18},"cpuFrame":null,"cpuBusyMeanMs":5,"cpuWaitMeanMs":6}]}')
        function Format-Report($name,$inputData){ return [string]$type.GetMethod($name,$flags).Invoke($null,@($inputData)) }
        $null=$set.Invoke($null,@($true))
        $dialog=$type.GetConstructor([type[]]@([string])).Invoke(@(''))
        try {
            $language.GetMethod('Bind',$flags).Invoke($null,@($dialog)) | Out-Null
            $dialog.Size=$dialog.MinimumSize
            $dialog.CreateControl();$dialog.PerformLayout()
            $instance=[Reflection.BindingFlags]'Instance,NonPublic'
            $mode=$type.GetField('mode',$instance).GetValue($dialog)
            $report=$type.GetField('report',$instance).GetValue($dialog)
            $scenario=$type.GetField('label',$instance).GetValue($dialog)
            $scenario.Text='地图 café';$mode.SelectedIndex=2
            $width=[Windows.Forms.TextRenderer]::MeasureText('AI status not marked',$mode.Font).Width
            if($dialog.Text -ne 'AI performance sampling' -or $mode.Width -lt $width -or $report.Height -le 0 -or $scenario.Text -ne '地图 café' -or $mode.SelectedItem -ne 'AI 关闭对照'){throw 'English AI dialog layout, scenario text or original selection value changed.'}
        } finally {$dialog.Dispose()}
        $cpuEn=Format-Report 'FormatCpuSummary' $cpu
        $collisionEn=Format-Report 'FormatCollisionSummary' $collision
        $frameEn=Format-Report 'FormatFrameSummary' $frame
        if(($cpuEn+$collisionEn+$frameEn) -match '[\u3400-\u9fff]'){throw 'English report contains untranslated Chinese.'}
        if($cpuEn -notmatch '50\.0%' -or $cpuEn -notmatch 'dispatched 12' -or $cpuEn -notmatch 'historical state' -or $collisionEn -notmatch 'far-bot reduced batches 8' -or $frameEn -notmatch '99\.50' -or $frameEn -notmatch 'unknown'){throw 'English metrics, scope or unknown values changed.'}
        $null=$set.Invoke($null,@($false))
        $cpuZh=Format-Report 'FormatCpuSummary' $cpu
        $collisionZh=Format-Report 'FormatCollisionSummary' $collision
        $frameZh=Format-Report 'FormatFrameSummary' $frame
        if($cpuZh -notmatch '派发 12' -or $cpuZh -notmatch '50\.0%' -or $collisionZh -notmatch '其中远距降级批次 8' -or $frameZh -notmatch '99\.50' -or $frameZh -notmatch '未知'){throw 'Chinese metrics or unknown values changed.'}
        Write-Output 'PASS CPU, collision and frame reports in both languages; values and unknowns preserved'
        '''.replace('__PREF__',q(folder/'language.txt')).replace('__DLL__',q(dll))
        encoded=base64.b64encode(script.encode('utf-16-le')).decode('ascii')
        powershell=Path(os.environ['WINDIR'])/'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
        result=subprocess.run([str(powershell),'-NoProfile','-NonInteractive','-Sta','-EncodedCommand',encoded],cwd=folder,text=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=90)
        if result.returncode:raise SystemExit(result.stdout+'\n'+result.stderr)
        print(result.stdout.strip())

if __name__=='__main__':main()
