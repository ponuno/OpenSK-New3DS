param(
    [string]$Cia = 'build\ctr-185\OpenSK-Skyrim-New3DS.cia',
    [string]$ConverterZip = 'build\OpenSK-3DS-Windows-x64.zip',
    [string]$Linux = 'build\OpenSK-3DS-Linux-x64.AppImage',
    [string]$Mac = 'build\OpenSK-3DS-macOS-arm64.zip',
    [string]$OutDir = 'build\release-ctr-0.2',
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
# makerom produces a single unencrypted NCCH. Check its actual ExeFS entry
# before staging, since HOME diagnostic builds share the release Title ID.
$ciaBytes = [IO.File]::ReadAllBytes($ciaPath)
$ncch = 0
foreach ($offset in 0,8,12,16) {
    $ncch += ([int64][BitConverter]::ToUInt32($ciaBytes,$offset) + 63) -band -64
}
if ([Text.Encoding]::ASCII.GetString($ciaBytes,$ncch+256,4) -cne 'NCCH') { throw 'Missing CIA application content' }
if ([BitConverter]::ToUInt64($ciaBytes,$ncch+0x118) -ne 0x0004000000f73800L) { throw 'Unexpected program ID' }
$tmd = $ncch - (([int64][BitConverter]::ToUInt32($ciaBytes,16) + 63) -band -64)
if (($ciaBytes[$tmd+0x1dc]*256 + $ciaBytes[$tmd+0x1dd]) -ne 1072) { throw 'Unexpected CIA version' }
$exefs = $ncch + 512 * [BitConverter]::ToUInt32($ciaBytes,$ncch+0x1a0)
$bannerHash = (Get-FileHash (Join-Path $root 'engine\app\ctr\home96\banner.bnr') -Algorithm SHA256).Hash
$actualBanner = ''
for ($entry = $exefs; $entry -lt $exefs+160; $entry += 16) {
    if ([Text.Encoding]::ASCII.GetString($ciaBytes,$entry,8).TrimEnd([char]0) -cne 'banner') { continue }
    $start = $exefs + 512 + [BitConverter]::ToUInt32($ciaBytes,$entry+8)
    $size = [BitConverter]::ToUInt32($ciaBytes,$entry+12)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $actualBanner = [BitConverter]::ToString($sha.ComputeHash($ciaBytes,$start,$size)).Replace('-','') }
    finally { $sha.Dispose() }
    break
}
if ($actualBanner -ne $bannerHash) { throw 'CIA must contain the home96 3D HOME Menu banner' }
$zipPath = Resolve-Input $ConverterZip
$linuxPath = Resolve-Input $Linux
$macPath = Resolve-Input $Mac
$out = if ([IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $root $OutDir }
New-Item -ItemType Directory -Force -Path $out | Out-Null

# Public files only. Never copy game data, saves, logs, keys or local paths.
Copy-Item -LiteralPath $ciaPath -Destination (Join-Path $out 'OpenSK-Skyrim-New3DS.cia') -Force
Copy-Item -LiteralPath $zipPath -Destination (Join-Path $out 'OpenSK-3DS-Windows-x64.zip') -Force
Copy-Item -LiteralPath $linuxPath -Destination (Join-Path $out 'OpenSK-3DS-Linux-x64.AppImage') -Force
Copy-Item -LiteralPath $macPath -Destination (Join-Path $out 'OpenSK-3DS-macOS-arm64.zip') -Force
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
    base = 'OpenSK-Vita v1.3.0 (ef6051cd)'
    title_id = '0004000000f73800'
    version = '1.3.0'
    port_version = '0.2'
    home_banner_sha256 = $bannerHash.ToLowerInvariant()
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
