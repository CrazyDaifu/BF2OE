param(
    [Parameter(Mandatory = $true)][string]$BaseDll,
    [Parameter(Mandatory = $true)][string]$OutputDef,
    [Parameter(Mandatory = $true)][string]$OutputCpp,
    # Explicit build-input identity for a reviewed source rebuild. Defaults stay frozen.
    [ValidatePattern('^[0-9A-Fa-f]{64}$')][string]$ExpectedBaseSha256
)
$ErrorActionPreference = 'Stop'

function Get-Sha256Hex([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    $algorithm = [Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($algorithm.ComputeHash($stream))).Replace('-', '') }
    finally { $algorithm.Dispose(); $stream.Dispose() }
}

if (!(Test-Path -LiteralPath $BaseDll)) { throw "Base DLL not found: $BaseDll" }
$baseHash = Get-Sha256Hex $BaseDll
$acceptedHashes = @(
    'DFE1CFC6BB3FCE5419118C4E3A2BD45FF6C3AFBF37B7589FDC9F07BCDE6DA31A',
    'ED37B0E044F1F9E4541BEE857F80BDB6AF2907943019D7CD178B9D9F64A913FA'
)
if ($ExpectedBaseSha256) { $acceptedHashes = @($ExpectedBaseSha256.ToUpperInvariant()) }
if ($baseHash -notin $acceptedHashes) {
    throw "Unexpected LoopFix sidecar SHA-256: $baseHash"
}

$dumpbin = (Get-Command dumpbin.exe -ErrorAction SilentlyContinue).Source
if (!$dumpbin) {
    $candidate = 'C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231\bin\Hostx64\x86\dumpbin.exe'
    if (Test-Path -LiteralPath $candidate) { $dumpbin = $candidate }
}
if (!$dumpbin) { throw 'dumpbin.exe is required to recover the exact base export table.' }

$dump = @(& $dumpbin /EXPORTS $BaseDll 2>&1)
if ($LASTEXITCODE -ne 0) { throw "dumpbin /EXPORTS failed: $LASTEXITCODE" }
$exports = @(
    foreach ($line in $dump) {
        $match = [regex]::Match([string]$line, '^\s*(\d+)\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+(\S+)\s*$')
        if ($match.Success) {
            [pscustomobject]@{ Ordinal = [int]$match.Groups[1].Value; Name = $match.Groups[2].Value }
        }
    }
)
if ($exports.Count -ne 176) { throw "Expected 176 named exports, parsed $($exports.Count)." }
if (($exports.Name | Sort-Object -Unique).Count -ne 176) { throw 'Duplicate export names were found.' }

$wrappers = @{
    'alGenSources' = 'proxy_alGenSources'
    'alDeleteSources' = 'proxy_alDeleteSources'
    'alGetSourcei' = 'proxy_alGetSourcei'
    'alGetSourcef' = 'proxy_alGetSourcef'
    'alGetSourcefv' = 'proxy_alGetSourcefv'
    'alGetProcAddress' = 'proxy_alGetProcAddress'
    'alSource3f' = 'proxy_alSource3f'
    'alSourcef' = 'proxy_alSourcef'
    'alSourcefv' = 'proxy_alSourcefv'
    'alSourcei' = 'proxy_alSourcei'
    'alSourceiv' = 'proxy_alSourceiv'
    'alSourceQueueBuffers' = 'proxy_alSourceQueueBuffers'
    'alSourceUnqueueBuffers' = 'proxy_alSourceUnqueueBuffers'
    'alcDestroyContext' = 'proxy_alcDestroyContext'
    'alcGetProcAddress' = 'proxy_alcGetProcAddress'
}
$missing = @($wrappers.Keys | Where-Object { $_ -notin $exports.Name })
if ($missing.Count) { throw "Required wrapper exports were not found: $($missing -join ', ')" }

$defLines = [System.Collections.Generic.List[string]]::new()
$cppLines = [System.Collections.Generic.List[string]]::new()
$defLines.Add('LIBRARY BF2OpenAL')
$defLines.Add('EXPORTS')
$cppLines.Add('#include <windows.h>')
$cppLines.Add('extern "C" FARPROC __cdecl ResolveForwarder(unsigned int ordinal);')
foreach ($export in ($exports | Sort-Object Ordinal)) {
    if ($wrappers.ContainsKey($export.Name)) {
        $defLines.Add(('    {0}={1} @{2}' -f $export.Name, $wrappers[$export.Name], $export.Ordinal))
    } else {
        $stubName = 'proxy_forward_{0}' -f $export.Ordinal
        $defLines.Add(('    {0}={1} @{2}' -f $export.Name, $stubName, $export.Ordinal))
        $cppLines.Add(('extern "C" __declspec(naked) void __cdecl {0}() {{' -f $stubName))
        $cppLines.Add('    __asm {')
        $cppLines.Add(('        push {0}' -f $export.Ordinal))
        $cppLines.Add('        call ResolveForwarder')
        $cppLines.Add('        add esp, 4')
        $cppLines.Add('        jmp eax')
        $cppLines.Add('    }')
        $cppLines.Add('}')
    }
}

$parent = Split-Path -Parent $OutputDef
New-Item -ItemType Directory -Path $parent -Force | Out-Null
[IO.File]::WriteAllLines($OutputDef, $defLines, [Text.Encoding]::ASCII)
[IO.File]::WriteAllLines($OutputCpp, $cppLines, [Text.Encoding]::ASCII)
Write-Output "Generated $($exports.Count) export entries from base $baseHash"
Write-Output "Definition file: $OutputDef"
Write-Output "Forwarding stubs: $OutputCpp"
