# Verifies that the proxy exports every WINMM function the client imports and
# that the proxy depends on winmm_orig.dll (not on libcef.dll).
$ErrorActionPreference = 'Stop'

$root = Split-Path $PSScriptRoot -Parent
$ncm = 'C:\Program Files\Netease\CloudMusic'
$dll = Join-Path $root 'dist\WINMM.dll'
if (-not (Test-Path -LiteralPath $dll)) { throw "Missing $dll; run build.ps1" }

$vsRoot = & "$root\build\vs2022.bat" -Path
if (!$vsRoot) { throw 'Visual Studio 2022 with MSVC x64 tools not found.' }
$dumpbin = Get-ChildItem "$vsRoot\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" |
    Sort-Object FullName -Descending | Select-Object -First 1
if (-not $dumpbin) { throw 'dumpbin.exe not found' }

$exportOut = & $dumpbin.FullName /nologo /exports $dll 2>&1
$exports = @{}
foreach ($line in $exportOut) {
    if ($line -match '^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+([A-Za-z_][A-Za-z0-9_@?$]*)\s*$') {
        $exports[$Matches[1]] = $true
    }
}
if ($exports.Count -lt 100) { throw "Too few exports in WINMM.dll: $($exports.Count)" }

$importOut = & $dumpbin.FullName /nologo /imports (Join-Path $ncm 'cloudmusic.exe') 2>&1
$inWinmm = $false
$imports = @()
foreach ($line in $importOut) {
    if ($line -match '^\s+WINMM\.dll\s*$') { $inWinmm = $true; continue }
    if ($inWinmm) {
        if ($line -match '^\s+([A-Za-z0-9_]+)\.dll\s*$') { break }
        if ($line -match '^\s+[0-9A-Fa-f]+\s+([A-Za-z_][A-Za-z0-9_@?$]*)\s*$') {
            $imports += $Matches[1]
        }
    }
}
if ($imports.Count -eq 0) { throw 'Could not parse WINMM imports from cloudmusic.exe' }

$missing = @()
foreach ($name in $imports) {
    if (-not $exports.ContainsKey($name)) { $missing += $name }
}
if ($missing.Count -gt 0) {
    throw "WINMM.dll is missing imports: $($missing -join ', ')"
}

$dependentsOut = & $dumpbin.FullName /nologo /dependents $dll 2>&1
if (-not ($dependentsOut -match 'winmm_orig\.dll')) {
    throw 'WINMM.dll does not depend on winmm_orig.dll'
}
if ($dependentsOut -match 'libcef\.dll') {
    throw 'WINMM.dll must not import libcef.dll (load-order safety)'
}

Write-Host "[OK] exports=$($exports.Count) client_imports=$($imports -join ',')"
Write-Host '[OK] depends on winmm_orig.dll and not on libcef.dll'
