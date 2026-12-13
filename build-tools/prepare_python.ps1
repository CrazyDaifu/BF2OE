$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path $env:BF2OE_TOOLS.TrimEnd('\')
$cache = Join-Path $root 'temp'
$dest = Join-Path $cache 'build-python'
$manifest = Get-Content -LiteralPath (Join-Path $root 'docs/github-development/recovery-inputs.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$runtime = 'build-tools/python314-win64.zip'
$inputs = @($manifest.packagedInputs | Where-Object { $_.path -eq $runtime -or $_.path -like 'build-tools/wheels/*.whl' })
if ($inputs.Count -ne 4) { throw 'Build Python manifest incomplete.' }
if (Test-Path -LiteralPath $dest) { throw 'Existing temp/build-python is incomplete. Rename it before retrying.' }
$stage = Join-Path $cache ([guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
try {
    foreach ($item in $inputs) {
        $file = Join-Path $root $item.path
        if ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($file))).Replace('-','') -ne $item.sha256) { throw "Corrupt input: $file" }
        $target = if ($item.path -eq $runtime) { $stage } else { Join-Path $stage 'Lib/site-packages' }
        [IO.Compression.ZipFile]::ExtractToDirectory($file, $target)
    }
    & (Join-Path $stage 'python.exe') -I -B -c 'import capstone, pefile, unicorn'
    if ($LASTEXITCODE) { throw 'Bundled Python import check failed.' }
    [IO.File]::WriteAllText((Join-Path $stage '.ready-r168'), 'OK')
    [IO.Directory]::Move($stage, $dest)
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
}

