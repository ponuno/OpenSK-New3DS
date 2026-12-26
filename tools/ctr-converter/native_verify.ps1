# Verifies the native Windows x64 converters in build/portable93/bin.
#
# Always checks:
#   - the shared tools plus osk-ctr.exe and osk-maps.exe exist
#   - every executable is PE32+ x86-64
#   - imports are only Windows system DLLs (KERNEL32 + UCRT api-ms-win-crt-*),
#     never MinGW runtime DLLs (libstdc++, libgcc, libwinpthread, zlib1)
#   - all start and print their usage/error with a non-zero exit code
#   - osk-maps prints its exact usage and exits 2
#
# With -Deep (needs Skyrim LE Data, build/ctr93/list93.txt and build/ctr93/maps93.bin):
#   - runs osk-maps on list93.txt and compares the result byte-for-byte with the
#     reference maps93.bin baked by the Linux host tool (142,396,544 bytes)
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\native_verify.ps1
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\native_verify.ps1 -Deep
param(
    [string]$MsysRoot = 'C:\msys64',
    [string]$MsysEnv = 'ucrt64',
    [string]$DataDir = 'C:\Program Files (x86)\Steam\steamapps\common\Skyrim\Data',
    [switch]$Deep
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$out = Join-Path $root 'build\portable93\bin'
$build = Join-Path $root 'build\portable-native'
$objdump = Join-Path $MsysRoot "$MsysEnv\bin\objdump.exe"
if (-not (Test-Path $objdump)) { throw "missing objdump: $objdump" }
$tools = @(
    'osk-records','osk-script','osk-questai','osk-env','osk-sky','osk-tex','osk-world','osk-anim',
    'osk-ragdoll','osk-skin','osk-mesh','osk-combatsnd','osk-collision','osk-physics','osk-navmesh',
    'osk-navroute','osk-chargen','osk-audio','osk-soundscape','osk-doors','osk-emittance','osk-snow',
    'osk-effpal','osk-particles','osk-castart','osk-bodyfx','osk-hud','osk-oswz','osk-skillsky',
    'osk-map','osk-uirec','osk-worldmap','osk-lodsnow','osk-occmesh','osk-pvs','osk-actorlod',
    'osk-textail','osk-pakorder','osk-bsa','osk-ctr','osk-batch','osk-light95','osk-skin95'
)
$all = $tools + @('osk-maps')

function Invoke-Capture([string]$exe, [string]$argLine = '') {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $exe
    $psi.Arguments = $argLine
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $so = $p.StandardOutput.ReadToEndAsync()
    $se = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit(20000)) { $p.Kill(); throw "timeout: $exe" }
    return @{ rc = $p.ExitCode; out = $so.Result; err = $se.Result }
}

$failed = @()
foreach ($t in $all) {
    $f = Join-Path $out "$t.exe"
    if (-not (Test-Path $f)) { $failed += "$t.exe missing"; continue }
    $dump = & $objdump -p $f 2>&1 | Out-String
    if ($dump -notmatch 'file format pei-x86-64') { $failed += "$t.exe not PE32+ x86-64"; continue }
    $dlls = [regex]::Matches($dump, 'DLL Name: (\S+)') | ForEach-Object { $_.Groups[1].Value }
    $bad = @($dlls | Where-Object { $_ -notmatch '^(?i)KERNEL32\.dll$' -and $_ -notmatch '^(?i)api-ms-win-crt-[a-z0-9-]+\.dll$' })
    if ($bad.Count -gt 0) { $failed += "$t.exe imports non-system DLL(s): $($bad -join ', ')" }
    if ($dlls -notcontains 'KERNEL32.dll') { $failed += "$t.exe missing KERNEL32.dll import" }
}
if ($failed.Count -gt 0) { $failed | ForEach-Object { Write-Host "FAIL: $_" }; throw "PE/import verification failed" }
Write-Host "PE x64 + static/system-only DLL imports: OK for $($all.Count) executables"

foreach ($t in $tools) {
    $r = Invoke-Capture (Join-Path $out "$t.exe")
    if (($r.rc -ne 1 -and $r.rc -ne 2) -or ($r.out.Length + $r.err.Length) -eq 0) {
        Write-Host "FAIL: $t.exe rc=$($r.rc) out=$($r.out.Length) err=$($r.err.Length)"
        throw "usage smoke test failed for $t"
    }
}
$maps = Invoke-Capture (Join-Path $out 'osk-maps.exe')
$mapsText = $maps.out + $maps.err
if ($maps.rc -ne 2 -or $mapsText -notmatch 'Usage: osk-maps DATA_DIR LIST\.txt OUT\.bin') {
    throw "osk-maps usage smoke test failed: rc=$($maps.rc) text=$mapsText"
}
Write-Host "Usage/startup smoke test: OK for $($tools.Count + 1) executables (all non-zero usage exits; osk-maps rc=2)"

if ($Deep) {
    if (-not (Test-Path $DataDir)) { throw "Skyrim Data directory not found: $DataDir" }
    $list = Join-Path $root 'build\ctr93\list93.txt'
    $ref = Join-Path $root 'build\ctr93\maps93.bin'
    if (-not (Test-Path $list)) { throw "missing reference list: $list" }
    if (-not (Test-Path $ref)) { throw "missing reference maps: $ref" }
    $vdir = Join-Path $build 'verify'
    New-Item -ItemType Directory -Force $vdir | Out-Null
    $native = Join-Path $vdir 'maps93-native.bin'
    if (Test-Path $native) { Remove-Item $native -Force }
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = Join-Path $out 'osk-maps.exe'
    $psi.Arguments = "`"$DataDir`" `"$list`" `"$native`""
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [System.Diagnostics.Process]::Start($psi)
    $so = $p.StandardOutput.ReadToEndAsync()
    $se = $p.StandardError.ReadToEndAsync()
    if (-not $p.WaitForExit(600000)) { $p.Kill(); throw "osk-maps timed out" }
    if ($p.ExitCode -ne 0) { throw "osk-maps failed rc=$($p.ExitCode): $($so.Result) $($se.Result)" }
    $summary = ($so.Result -split "`n" | Where-Object { $_ -match '^maps:' } | Select-Object -Last 1)
    $h1 = (Get-FileHash -Algorithm SHA256 $ref).Hash.ToLowerInvariant()
    $h2 = (Get-FileHash -Algorithm SHA256 $native).Hash.ToLowerInvariant()
    if ($h1 -ne $h2) { throw "maps93 mismatch: ref=$h1 native=$h2" }
    Write-Host "osk-maps deep check: OK, byte-identical to $ref"
    Write-Host "  sha256 $h2  ($((Get-Item $native).Length) bytes)"
    Write-Host "  $summary"
}
Write-Host "Native verification passed."
