param(
    [string]$Cia = 'build\ctr-opensk\OpenSK-Skyrim-New3DS.cia',
    [string]$ConverterZip = 'build\OpenSK-3DS-Windows-x64.zip',
    [string]$Linux = 'build\OpenSK-3DS-Linux-x64.tar.gz',
    [string]$Mac = 'build\OpenSK-3DS-macOS-source.tar.gz',
    [string]$OutDir = 'build\release-ctr-first',
    [string]$Status = 'release-candidate'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$docs = $PSScriptRoot
function Resolve-Input([string]$path) {
    if ([IO.Path]::IsPathRooted($path)) { $p = $path } else { $p = Join-Path $root $path }
    if (!(Test-Path -LiteralPath $p -PathType Leaf)) { throw "Missing input: $p" }
    return (Resolve-Path -LiteralPath $p).Path
}
if (!(Test-Path -LiteralPath (Join-Path $root 'LICENSE') -PathType Leaf)) {
    throw 'Missing repository LICENSE'
}
$ciaPath = Resolve-Input $Cia
$zipPath = Resolve-Input $ConverterZip
$linuxPath = Resolve-Input $Linux
$macPath = Resolve-Input $Mac
$out = if ([IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $root $OutDir }
New-Item -ItemType Directory -Force -Path $out | Out-Null

# Public files only. Never copy game data, saves, logs, keys or local paths.
Copy-Item -LiteralPath $ciaPath -Destination (Join-Path $out 'OpenSK-Skyrim-New3DS.cia') -Force
Copy-Item -LiteralPath $zipPath -Destination (Join-Path $out 'OpenSK-3DS-Windows-x64.zip') -Force
Copy-Item -LiteralPath $linuxPath -Destination (Join-Path $out 'OpenSK-3DS-Linux-x64.tar.gz') -Force
Copy-Item -LiteralPath $macPath -Destination (Join-Path $out 'OpenSK-3DS-macOS-source.tar.gz') -Force
foreach ($name in 'README.md','README.ru.md','RELEASE_NOTES.md','CREDITS.md','SD_LAYOUT.txt') {
    Copy-Item -LiteralPath (Join-Path $docs $name) -Destination (Join-Path $out $name) -Force
}
Copy-Item -LiteralPath (Join-Path $root 'LICENSE') -Destination (Join-Path $out 'LICENSE') -Force

# Reject accidental game or local artifacts in the staging folder.
$bad = Get-ChildItem -LiteralPath $out -Recurse -File | Where-Object {
    $_.Extension -in '.osk','.oswz','.bsa','.esm','.dds','.nif','.sav','.oss','.log','.dmp' -or
    $_.Name -match 'ffmpeg.*\.exe$'
}
if ($bad) { throw ('Unexpected file in release staging: ' + ($bad.FullName -join ', ')) }

$files = Get-ChildItem -LiteralPath $out -File |
    Where-Object { $_.Name -notin 'SHA256SUMS.txt','manifest.json' } |
    Sort-Object Name
$entries = foreach ($file in $files) {
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName).Hash.ToLowerInvariant()
    [pscustomobject]@{ name = $file.Name; bytes = $file.Length; sha256 = $hash }
}
$sumText = ($entries | ForEach-Object { "$($_.sha256)  $($_.name)" }) -join "`n"
[IO.File]::WriteAllText((Join-Path $out 'SHA256SUMS.txt'), $sumText + "`n", (New-Object Text.UTF8Encoding($false)))
$manifest = [ordered]@{
    project = 'OpenSK: Skyrim'
    platform = 'New Nintendo 3DS / New Nintendo 2DS'
    base = 'OpenSK-Vita v1.1.3 (5b39dedc)'
    title_id = '0004000000f73800'
    version = '1.1.3'
    status = $Status
    generated_utc = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
    files = $entries
    note = 'No Skyrim game data, music, saves, logs or personal paths are included.'
}
[IO.File]::WriteAllText((Join-Path $out 'manifest.json'),
    ($manifest | ConvertTo-Json -Depth 5) + "`n", (New-Object Text.UTF8Encoding($false)))

# Read back and verify everything that was written.
foreach ($entry in $entries) {
    $path = Join-Path $out $entry.name
    $actual = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLowerInvariant()
    if ($actual -ne $entry.sha256 -or (Get-Item -LiteralPath $path).Length -ne $entry.bytes) {
        throw "Verification failed: $($entry.name)"
    }
}
Write-Output "Prepared $out ($($entries.Count) files, $($entries.bytes -join ', ') bytes)"
Write-Output "SHA256SUMS.txt verified"
