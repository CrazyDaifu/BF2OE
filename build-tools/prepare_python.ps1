$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = Split-Path $env:BF2OE_TOOLS.TrimEnd('\')
$cache = Join-Path $root 'temp'
$dest = Join-Path $cache 'build-python'
$manifest = Get-Content -LiteralPath (Join-Path $root 'docs/github-development/recovery-inputs.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$runtime = 'build-tools/python314-win64.zip'
$inputs = @($manifest.packagedInputs | Where-Object { $_.path -eq $runtime -or $_.path -like 'build-tools/wheels/*.whl' })
if ($inputs.Count -lt 2 -or $runtime -notin $inputs.path) { throw 'Build Python manifest incomplete.' }
$stamp = ($inputs | Sort-Object path | ForEach-Object { $_.path + ' ' + $_.sha256 }) -join [Environment]::NewLine
$marker = Join-Path $dest '.ready'
function Test-BuildPython([string]$directory) {
    $python = Join-Path $directory 'python.exe'
    if (!(Test-Path -LiteralPath $python -PathType Leaf)) { return $false }
    try { & $python -I -B -c 'import capstone, pefile, unicorn' 2>$null } catch { return $false }
    return $LASTEXITCODE -eq 0
}
if (Test-Path -LiteralPath $dest) {
    if ((Test-Path -LiteralPath $marker -PathType Leaf) -and
        [IO.File]::ReadAllText($marker) -ceq $stamp -and (Test-BuildPython $dest)) { return }
    if (!(Test-Path -LiteralPath $marker -PathType Leaf) -and
        !(Test-Path -LiteralPath (Join-Path $dest '.ready-r168') -PathType Leaf)) {
        throw 'Unknown temp/build-python folder. Rename it and retry. See docs/BUILD.md.'
    }
}
$previous = $null
$stage = Join-Path $cache ([guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($stage) | Out-Null
try {
    foreach ($item in $inputs) {
        $file = Join-Path $root $item.path
        if ([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([IO.File]::ReadAllBytes($file))).Replace('-','') -ne $item.sha256) { throw "Corrupt input: $file" }
        $target = if ($item.path -eq $runtime) { $stage } else { Join-Path $stage 'Lib/site-packages' }
        [IO.Compression.ZipFile]::ExtractToDirectory($file, $target)
    }
    if (!(Test-BuildPython $stage)) { throw 'Bundled Python import check failed.' }
    [IO.File]::WriteAllText((Join-Path $stage '.ready'), $stamp)
    if (Test-Path -LiteralPath $dest) {
        # Preserve the previous directory, including any user additions.
        $previous = $stage + '.previous'
        [IO.Directory]::Move($dest, $previous)
        Write-Host "Previous build Python retained at $previous"
    }
    try { [IO.Directory]::Move($stage, $dest) }
    catch {
        if ($previous -and !(Test-Path -LiteralPath $dest)) { [IO.Directory]::Move($previous, $dest) }
        throw
    }
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
}

