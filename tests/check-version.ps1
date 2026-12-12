# Prints the versions this build was validated against.
$ErrorActionPreference = 'Stop'
$ncm = 'C:\Program Files\Netease\CloudMusic'
$exe = Join-Path $ncm 'cloudmusic.exe'
$cef = Join-Path $ncm 'libcef.dll'
if (-not (Test-Path $exe) -or -not (Test-Path $cef)) {
    throw 'NetEase Cloud Music installation not found'
}
Write-Host ("cloudmusic.exe FileVersion : {0}" -f (Get-Item $exe).VersionInfo.FileVersion)
Write-Host ("cloudmusic.exe Product      : {0}" -f (Get-Item $exe).VersionInfo.ProductVersion)
Write-Host ("libcef.dll FileVersion      : {0}" -f (Get-Item $cef).VersionInfo.FileVersion)
Write-Host 'Expected CEF headers         : 91.1.23+g04c8d56+chromium-91.0.4472.164'
Write-Host 'Target clients               : 3.1.44.205670 / 3.1.45.205680 x64'
