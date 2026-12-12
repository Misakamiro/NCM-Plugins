#Requires -Version 5.1
[CmdletBinding()]
param(
    [switch]$SkipDetoursBuild
)

$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot

$vsRoot = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
if (-not (Test-Path $vsRoot)) {
    throw "Visual Studio 2022 Build Tools not found at $vsRoot"
}
$dumpbin = Get-ChildItem "$vsRoot\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" |
    Sort-Object FullName -Descending | Select-Object -First 1
$libTool = Get-ChildItem "$vsRoot\VC\Tools\MSVC\*\bin\Hostx64\x64\lib.exe" |
    Sort-Object FullName -Descending | Select-Object -First 1

if (-not $dumpbin -or -not $libTool) {
    throw 'dumpbin.exe/lib.exe not found in the MSVC toolchain.'
}

New-Item -ItemType Directory -Force -Path "$root\build" | Out-Null
New-Item -ItemType Directory -Force -Path "$root\dist" | Out-Null

$detoursLib = "$root\third_party\detours\lib.X64\detours.lib"
if ($SkipDetoursBuild -and !(Test-Path -LiteralPath $detoursLib)) {
    throw 'Missing detours.lib; build once without -SkipDetoursBuild'
}

# Generate the import library for the original system WINMM. The proxy
# re-exports these thunks, which avoids fragile .def forwarder handling when
# objects are linked into the DLL.
Write-Host 'Reading WINMM exports...'
$dumpOutput = & $dumpbin /nologo /exports "$env:SystemRoot\System32\WINMM.dll" 2>&1
$names = @()
foreach ($line in $dumpOutput) {
    if ($line -match '^\s+\d+\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]+\s+([A-Za-z_][A-Za-z0-9_@?$]*)\s*$') {
        $names += $Matches[1]
    }
}
$names = $names | Sort-Object -Unique
if ($names.Count -lt 100) {
    throw "Unexpectedly few WINMM exports: $($names.Count)"
}
Write-Host "WINMM exports: $($names.Count)"

$importDef = "LIBRARY winmm_orig.dll`r`nEXPORTS`r`n"
$plainDef = "LIBRARY WINMM`r`nEXPORTS`r`n"
foreach ($name in $names) {
    $importDef += "  $name`r`n"
    $plainDef += "  $name`r`n"
}
[System.IO.File]::WriteAllText("$root\build\winmm_orig.def", $importDef, [System.Text.Encoding]::ASCII)
[System.IO.File]::WriteAllText("$root\src\winmm.def", $plainDef, [System.Text.Encoding]::ASCII)

& $libTool /nologo "/def:$root\build\winmm_orig.def" /machine:x64 "/out:$root\build\winmm_orig.lib" | Out-Host
if ($LASTEXITCODE -ne 0) { throw 'lib.exe failed to create winmm_orig.lib' }

Get-ChildItem -LiteralPath "$root\build\obj" -Filter '*.obj' -File -ErrorAction SilentlyContinue | Remove-Item
Write-Host 'Compiling WINMM.dll...'
& cmd /c "`"$root\build\build.bat`"" | Out-Host
if ($LASTEXITCODE -ne 0) { throw 'WINMM.dll build failed' }

$dll = "$root\dist\WINMM.dll"
if (-not (Test-Path $dll)) { throw 'dist\WINMM.dll was not produced' }
$bytes = [System.IO.File]::ReadAllBytes($dll)
$ascii = [System.Text.Encoding]::ASCII.GetString($bytes)
if (-not $ascii.Contains('NCMThemeFollower/1')) {
    throw 'Build marker missing from WINMM.dll'
}
Write-Host ("Built {0} ({1} bytes, sha256 {2})" -f $dll, $bytes.Length,
    (Get-FileHash $dll -Algorithm SHA256).Hash)

$csc = 'C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) {
    $csc = 'C:\Windows\Microsoft.NET\Framework\v4.0.30319\csc.exe'
}
if (-not (Test-Path $csc)) {
    throw 'csc.exe (.NET Framework 4.x) not found'
}

# Compile the settings window first; the single-file installer embeds it.
Write-Host 'Compiling NCMThemeFollowerSettings.exe...'
& $csc /nologo /target:winexe `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll `
    "/out:$root\dist\NCMThemeFollowerSettings.exe" `
    "$root\settings\Settings.cs"
if ($LASTEXITCODE -ne 0) { throw 'Settings EXE build failed' }
$settingsExe = "$root\dist\NCMThemeFollowerSettings.exe"
if (-not (Test-Path $settingsExe)) { throw 'Settings EXE was not produced' }
Write-Host ("Built {0} ({1} bytes, sha256 {2})" -f $settingsExe,
    (Get-Item $settingsExe).Length, (Get-FileHash $settingsExe -Algorithm SHA256).Hash)

# Build the single-file WinForms installer (net48 csc, no extra runtime).
# WINMM.dll and NCMThemeFollowerSettings.exe are embedded as manifest resources.
$winmmResource = 'NCM.WINMM.dll'
$settingsResource = 'NCM.Settings.exe'
Write-Host 'Compiling single-file NCMThemeFollowerInstaller.exe...'
& $csc /nologo /target:winexe `
    "/win32manifest:$root\installer\app.manifest" `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll `
    "/resource:$root\dist\WINMM.dll,$winmmResource" `
    "/resource:$root\dist\NCMThemeFollowerSettings.exe,$settingsResource" `
    "/out:$root\dist\NCMThemeFollowerInstaller.exe" `
    "$root\installer\Installer.cs" "$root\installer\Deployment.cs"
if ($LASTEXITCODE -ne 0) { throw 'Installer build failed' }
$exe = "$root\dist\NCMThemeFollowerInstaller.exe"
if (-not (Test-Path $exe)) { throw 'Installer EXE was not produced' }
if ((Get-Item $exe).Length -lt 400KB) {
    throw 'Installer EXE is unexpectedly small; embedded resources may be missing'
}
Write-Host ("Built {0} ({1} bytes, sha256 {2})" -f $exe,
    (Get-Item $exe).Length, (Get-FileHash $exe -Algorithm SHA256).Hash)

# Verify the single-file installer's embedded payload by locating the exact
# payload bytes inside the installer. csc /resource stores the file verbatim,
# so this does not need UAC and does not execute the installer.
Write-Host 'Verifying embedded payload...'
function Test-EmbeddedPayload([string]$installerPath, [string]$payloadPath,
                              [string]$label) {
    $installerBytes = [System.IO.File]::ReadAllBytes($installerPath)
    $payloadBytes = [System.IO.File]::ReadAllBytes($payloadPath)
    $latin1 = [System.Text.Encoding]::GetEncoding(28591)
    $installerText = $latin1.GetString($installerBytes)
    $payloadText = $latin1.GetString($payloadBytes)
    if ($payloadText.Length -eq 0) { throw "$label is empty" }
    $found = $installerText.IndexOf($payloadText, [StringComparison]::Ordinal)
    if ($found -lt 0) { throw "$label is not embedded verbatim in the installer" }
    $hash = (Get-FileHash $payloadPath -Algorithm SHA256).Hash
    Write-Host ("{0} embedded at offset {1}, sha256 {2}" -f $label, $found, $hash)
}
$installerExe = "$root\dist\NCMThemeFollowerInstaller.exe"
Test-EmbeddedPayload $installerExe "$root\dist\WINMM.dll" 'WINMM.dll'
Test-EmbeddedPayload $installerExe "$root\dist\NCMThemeFollowerSettings.exe" 'Settings.exe'
