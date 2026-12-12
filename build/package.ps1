param([ValidatePattern('^[0-9][0-9a-z.-]*$')][string]$Version='2026.12.12-rc1')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$dist = Join-Path $root 'dist'
$release = Join-Path $dist $Version
if (Test-Path -LiteralPath $release) { throw "Release folder exists: $release" }
& "$root\build.ps1"
& "$root\tests\check-version.ps1"
& "$root\tests\check-exports.ps1"
& "$root\tests\check-bundle-patch.ps1"
& "$root\tests\check-installer.ps1"
& "$root\tests\check-scheduler.bat"
if ($LASTEXITCODE) { throw 'Native scheduler regression failed' }
& "$root\tests\check-glass.bat"
if ($LASTEXITCODE) { throw 'Native glass regression failed' }
& node "$root\tests\check-ui.cjs"
if ($LASTEXITCODE) { throw 'Web regression tests failed' }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$installer = 'NCMThemeFollowerInstaller.exe'
$library = 'WINMM.dll'
$settings = 'NCMThemeFollowerSettings.exe'
$amll = 'third_party\amll-3.1.0\Apple.Music-like.lyrics.plugin'
$docs = @('README.md','LICENSE','THIRD_PARTY_NOTICES.md')
$inputs = @('build.ps1','build\build.bat','build\vs2022.bat','build\web.rc','build\pack-web.ps1','build\check-web.cjs','build\package.ps1',$amll,'third_party\detours\LICENSE.md','third_party\detours\system.mak') + $docs
foreach ($directory in @('src','installer','settings','web','tests','third_party\libcef\include','third_party\detours\src','third_party\amll-3.1.0')) {
    $inputs += Get-ChildItem -LiteralPath (Join-Path $root $directory) -File -Recurse | Where-Object {
        $_.FullName -notmatch '\\(obj\.[^\\]+|x64|\.git)\\' -and ($_.Name -match '\.(cpp|h|hpp|inc|def|cs|manifest|css|js|cjs|ps1|vcxproj|md|txt)$|^Makefile$|^LICENSE$|^check-(scheduler|glass)\.bat$')
    } | ForEach-Object { $_.FullName.Substring($root.Length + 1) }
}
$inputs = @($inputs | Sort-Object -Unique)
foreach ($file in $inputs) {
    if (!(Test-Path -LiteralPath (Join-Path $root $file) -PathType Leaf)) { throw "Missing source input: $file" }
}
function New-CheckedZip([string]$name,[hashtable]$files) {
    $archivePath = Join-Path $release $name
    $zip = [IO.Compression.ZipFile]::Open($archivePath,'Create')
    try {
        foreach ($entry in ($files.Keys | Sort-Object)) {
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$files[$entry],$entry.Replace('\','/')) | Out-Null
        }
    } finally { $zip.Dispose() }
    $zip = [IO.Compression.ZipFile]::OpenRead($archivePath)
    try {
        if ($zip.Entries.Count -ne $files.Count) { throw 'Archive entry count mismatch' }
        foreach ($entry in $zip.Entries) {
            $stream = $entry.Open()
            try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash } finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $files[$entry.FullName.Replace('/','\')]).Hash) { throw "Archive mismatch: $($entry.FullName)" }
        }
    } finally { $zip.Dispose() }
}
New-Item -ItemType Directory -Path $release | Out-Null
$sources = @{}
foreach ($file in $inputs) { $sources[$file] = Join-Path $root $file }
New-CheckedZip "NCM-Plugins-$Version-source.zip" $sources
$metadata = @("Version=$Version",'Target=CloudMusic 3.1.44.205670 / 3.1.45.205680 x64','AMLL=3.1.0','AMLL-commit=2aec9287e96ad880812de7c21d09152496e102e6')
foreach ($file in @($installer,$library,$settings)) { $metadata += "$file SHA256=" + (Get-FileHash -LiteralPath (Join-Path $dist $file)).Hash }
$metadata += 'AMLL SHA256=' + (Get-FileHash -LiteralPath (Join-Path $root $amll)).Hash
[IO.File]::WriteAllLines("$release\VERSION.txt",[string[]]$metadata)
Copy-Item -LiteralPath "$dist\$installer" -Destination $release
$delivery = @{'Lucide-LICENSE.txt'="$root\web\Lucide-LICENSE.txt"; 'VERSION.txt'="$release\VERSION.txt"; 'NCMThemeFollowerInstaller.exe'="$release\$installer"; 'Detours-LICENSE.md'="$root\third_party\detours\LICENSE.md"}
foreach ($file in $docs) { $delivery[$file] = Join-Path $root $file }
foreach ($license in (Get-ChildItem -LiteralPath "$root\third_party\amll-3.1.0" -File -Filter 'LICENSE*')) { $delivery['AMLL-'+$license.Name] = $license.FullName }
New-CheckedZip "NCM-Plugins-$Version.zip" $delivery
$checksums = Get-ChildItem -LiteralPath $release -File | Sort-Object Name | ForEach-Object { (Get-FileHash -LiteralPath $_.FullName).Hash + '  ' + $_.Name }
[IO.File]::WriteAllLines("$release\SHA256SUMS.txt",[string[]]$checksums)
$checksums
