"""Verify localized fixed layout labels without changing user content; DLL only."""
import base64
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from test_bilingual_ui import compile_library

ROOT = Path(__file__).resolve().parents[1]

def main():
    if len(sys.argv) != 2:
        raise SystemExit('Usage: test_custom_kit_layout_locale.py <prepared R166 tree>')
    prepared = Path(sys.argv[1]).resolve(strict=True)
    temp_root = ROOT / 'temp'
    temp_root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='kit-layout-locale-', dir=temp_root) as tmp:
        folder = Path(tmp)
        dll = folder / 'LayoutLocale.dll'
        compile_library(dll, prepared)
        def q(path): return "'" + str(path).replace("'", "''") + "'"
        script = r'''
        $ErrorActionPreference='Stop'
        [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
        [Environment]::SetEnvironmentVariable('BF2OE_LANGUAGE_PREFERENCE_FILE',__PREF__)
        $assembly=[Reflection.Assembly]::LoadFrom(__DLL__)
        $static=[Reflection.BindingFlags]'Static,NonPublic'
        $instance=[Reflection.BindingFlags]'Instance,Public,NonPublic'
        $language=$assembly.GetType('BF2Patcher.UiLanguage')
        $set=$language.GetMethod('SetEnglish',$static)
        $bind=$language.GetMethod('Bind',$static)
        $kind=$assembly.GetType('BF2Patcher.CustomKitLayoutDialog')
        $settingsType=$assembly.GetType('BF2Patcher.Settings')
        foreach($en in @($true,$false)) {
          $null=$set.Invoke($null,@($en))
          $settings=[Activator]::CreateInstance($settingsType)
          $ctor=$kind.GetConstructor($instance,$null,[type[]]@($settingsType,[string]),$null)
          $form=$ctor.Invoke(@($settings,$null))
          try {
            $form.ShowInTaskbar=$false
            $null=$bind.Invoke($null,@($form))
            $form.Show();[Windows.Forms.Application]::DoEvents()
            $items=$kind.GetField('elements',$instance).GetValue($form)
            $mode=$kind.GetField('mode',$instance).GetValue($form)
            $position=$kind.GetField('position',$instance).GetValue($form)
            $hint=$kind.GetField('selectionHint',$instance).GetValue($form)
            $expected=if($en){'Loadout panel'}else{'配装面板'}
            if($items.Items[0].ToString() -ne $expected){throw 'Fixed block label is not localized.'}
            if($en -and ($position.Text -notmatch '^Outer frame position:' -or $hint.Text -notmatch '^Selected 1; background')){throw 'English dynamic labels are not localized.'}
            $mode.SelectedIndex=1
            $expected=if($en){'Title font'}else{'标题栏字体'}
            if($items.Items[0].ToString() -ne $expected){throw 'Fixed font label is not localized.'}
            $mode.SelectedIndex=0
            $null=$kind.GetMethod('AddElement',$instance).Invoke($form,@($true))
            $names=@($items.Items | ForEach-Object { $_.ToString() })
            if(-not ($names | Where-Object { $_ -match '文字块' })){throw 'User-editable element name changed.'}
            $kind.GetMethod('CopyTo',$instance).Invoke($form,@($settings)) | Out-Null
            $json=$settingsType.GetProperty('CustomKitEditorDocument').GetValue($settings,$null)
            $document=$assembly.GetType('BF2Patcher.CustomKitEditorDocument')
            $read=$document.GetMethod('Read',$static).Invoke($null,@($json))
            $saved=$document.GetField('Elements',$instance).GetValue($read)
            $matched=$false
            foreach($item in $saved){
              $itemType=$item.GetType()
              $savedName=$itemType.GetField('Name',$instance).GetValue($item)
              $savedText=$itemType.GetField('Text',$instance).GetValue($item)
              if($savedName -match '文字块' -and $savedText -eq '我的配装'){$matched=$true}
            }
            if(-not $matched){throw 'User content changed in serialized settings.'}
          } finally { $form.Dispose() }
        }
        Write-Output 'PASS fixed layout labels, dynamic text, and unchanged user content in both languages'
        '''.replace('__PREF__', q(folder / 'language.txt')).replace('__DLL__', q(dll))
        encoded = base64.b64encode(script.encode('utf-16-le')).decode('ascii')
        ps = Path(os.environ['WINDIR']) / 'SysWOW64/WindowsPowerShell/v1.0/powershell.exe'
        subprocess.run([str(ps), '-NoProfile', '-NonInteractive', '-Sta', '-EncodedCommand', encoded],
                       cwd=folder, check=True, timeout=45)

if __name__ == '__main__':
    main()
