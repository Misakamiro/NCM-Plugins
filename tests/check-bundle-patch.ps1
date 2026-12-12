# Offline validation of the in-memory bundle patch against the installed client.
# Read-only: opens orpheus.ntpk as a ZIP from offset 100 and never writes it.
$ErrorActionPreference = 'Stop'

$ntpk = 'C:\Program Files\Netease\CloudMusic\package\orpheus.ntpk'
if (-not (Test-Path -LiteralPath $ntpk)) {
    throw "orpheus.ntpk not found: $ntpk"
}

Add-Type -AssemblyName System.IO.Compression
[byte[]]$bytes = [System.IO.File]::ReadAllBytes($ntpk)
$stream = New-Object System.IO.MemoryStream
$stream.Write($bytes, 100, $bytes.Length - 100)
$stream.Position = 0
$zip = New-Object System.IO.Compression.ZipArchive($stream, [System.IO.Compression.ZipArchiveMode]::Read)

$targets = @($zip.Entries.FullName | Where-Object { $_ -match '^pub/hybrid/(app|subApp)\.chunk\.[a-f0-9]+\.js$' })
if ($targets.Count -ne 2) { throw 'Unable to identify both client bundles' }
$needle = 'localStorage.getItem("currentTheme")||"light")'
$total = 0

try {
    foreach ($name in $targets) {
        $entry = $zip.GetEntry($name)
        if (-not $entry) {
            throw "Missing chunk in orpheus.ntpk: $name"
        }
        $reader = New-Object System.IO.StreamReader($entry.Open(), [System.Text.Encoding]::UTF8)
        $text = $reader.ReadToEnd()
        $reader.Dispose()

        $pos = $text.IndexOf($needle)
        if ($pos -lt 0) {
            throw "ThemeProvider initializer not found in $name"
        }
        $close = $text.LastIndexOf(']', $pos)
        $open = $text.LastIndexOf('[', $close)
        if ($open -lt 0 -or $close -le $open) {
            throw "Could not locate state tuple in $name"
        }
        $bracket = $text.Substring($open, $close - $open + 1)
        $between = $text.Substring($close + 1, $pos - $close - 1)
        $comma = $bracket.IndexOf(',')
        if ($comma -lt 1) { throw "Bad state tuple in ${name}: $bracket" }
        $state = $bracket.Substring(1, $comma - 1)
        $setter = $bracket.Substring($comma + 1, $bracket.Length - $comma - 2)
        if ($between -notmatch 'useState\)\(\(\)=>') {
            throw "Unexpected code before initializer in ${name}: $between"
        }
        $insertAt = $pos + $needle.Length
        $patched = $text.Substring(0, $insertAt) +
            ";window.__ncmSetTheme=$setter;window.__ncmGetTheme=function(){return $state};" +
            $text.Substring($insertAt)
        if (-not $patched.Contains("window.__ncmSetTheme=$setter")) {
            throw "Patch insertion failed in $name"
        }
        Write-Host "[OK] $name state=$state setter=$setter"
        $total++
    }
} finally {
    $zip.Dispose()
    $stream.Dispose()
}

if ($total -ne $targets.Count) {
    throw "Expected $($targets.Count) patched chunks, got $total"
}
Write-Host "Bundle patch validation passed ($total chunks)."
