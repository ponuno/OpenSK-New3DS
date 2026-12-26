# Builds native Windows x64 osk-* converter tools with the local MSYS2 UCRT64
# toolchain, links them statically, and copies the stripped executables to
# build/portable93/bin. It also builds engine/app/ctr/maps.cpp as osk-maps.exe.
#
# Usage (from anywhere):
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\native_build.ps1
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\native_build.ps1 -Clean
#
# Writes only under build/portable-native/ and build/portable93/bin/.
param(
    [string]$MsysRoot = 'C:\msys64',
    [string]$MsysEnv = 'ucrt64',
    [int]$Jobs = 6,
    [switch]$Clean,
    [string]$FFmpeg = '',
    [switch]$NoStrip
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$binDir = Join-Path $MsysRoot "$MsysEnv\bin"
$env:PATH = "$binDir;$env:PATH"
$env:MSYSTEM = if ($MsysEnv -eq 'ucrt64') { 'UCRT64' } elseif ($MsysEnv -eq 'mingw64') { 'MINGW64' } elseif ($MsysEnv -eq 'clang64') { 'CLANG64' } else { 'UCRT64' }

$tools = @(
    'osk-records','osk-script','osk-questai','osk-env','osk-sky','osk-tex','osk-world','osk-anim',
    'osk-ragdoll','osk-skin','osk-mesh','osk-combatsnd','osk-collision','osk-physics','osk-navmesh',
    'osk-navroute','osk-chargen','osk-audio','osk-soundscape','osk-doors','osk-emittance','osk-snow',
    'osk-effpal','osk-particles','osk-castart','osk-bodyfx','osk-hud','osk-oswz','osk-skillsky',
    'osk-map','osk-uirec','osk-worldmap','osk-lodsnow','osk-occmesh','osk-pvs','osk-actorlod',
    'osk-textail','osk-pakorder','osk-bsa','osk-ctr','osk-batch'
)
foreach ($exe in @('gcc.exe','g++.exe','cmake.exe','ninja.exe','windres.exe','strip.exe','objdump.exe')) {
    if (-not (Test-Path (Join-Path $binDir $exe))) { throw "missing MSYS2 tool: $(Join-Path $binDir $exe)" }
}
$binmode = Join-Path $MsysRoot "$MsysEnv\lib\binmode.o"
$zlib = Join-Path $MsysRoot "$MsysEnv\lib\libz.a"
if (-not (Test-Path $binmode)) { throw "missing binmode.o: $binmode" }
if (-not (Test-Path $zlib)) { throw "missing static zlib: $zlib" }

$build = Join-Path $root 'build\portable-native'
$out = Join-Path $root 'build\portable93\bin'
if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
New-Item -ItemType Directory -Force $build, $out | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)

# Run a native program with all output logged without letting PowerShell turn
# compiler warnings on stderr into a terminating NativeCommandError.
function Invoke-Logged([string]$logPath, [string]$exe, [string[]]$argList) {
    $old = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        & $exe @argList *> $logPath
        $code = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $old
    }
    return $code
}

Push-Location $root
try {
    # 1. Configure the normal host CMake project into our own build directory.
    $cfgLog = Join-Path $build 'configure.log'
    $rc = Invoke-Logged $cfgLog 'cmake' @('-S', $root, '-B', $build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release')
    if ($rc -ne 0) {
        Get-Content $cfgLog -Tail 80
        throw "cmake configure failed (see $cfgLog)"
    }

    # 2. Build the shared converters and the CTR horizon baker.
    $buildLog = Join-Path $build 'build.log'
    $cmakeArgs = @('--build', $build, '--target') + $tools + @('--', '-j', "$Jobs")
    $rc = Invoke-Logged $buildLog 'cmake' $cmakeArgs
    if ($rc -ne 0) {
        Get-Content $buildLog -Tail 100
        throw "cmake build failed (see $buildLog)"
    }

    # 3. osk-maps: extract the convert() prefix from main_ctr.cpp (same cut as
    #    engine/app/ctr/maps.sh: everything before "static bool portraits=false;").
    $mainCtr = Join-Path $root 'tools\oskc\main_ctr.cpp'
    $src = [IO.File]::ReadAllText($mainCtr, [Text.Encoding]::UTF8)
    $marker = 'static bool portraits=false;'
    $idx = $src.IndexOf($marker, [StringComparison]::Ordinal)
    if ($idx -lt 0) { throw "marker '$marker' not found in $mainCtr" }
    $lineStart = $src.LastIndexOf("`n", $idx) + 1
    $prefix = $src.Substring(0, $lineStart)
    # Only the generated Windows maps translation unit uses the profile.
    $signature = 'static Texture convert(const BsaArchive &archive, const std::string &name, u32 limit = 128) {'
    if (-not $prefix.Contains($signature)) { throw 'osk-maps convert() signature changed' }
    Copy-Item (Join-Path $PSScriptRoot 'options95.h') $build -Force
    $prefix = '#include "options95.h"' + "`n" + $prefix.Replace($signature, $signature + "`n    limit = map_limit95(name);")
    [IO.File]::WriteAllText((Join-Path $build '.maps_ctr_prefix.inc'), $prefix, $utf8)

    $mapsObj = Join-Path $build 'maps-obj'
    New-Item -ItemType Directory -Force $mapsObj | Out-Null
    $rc = Invoke-Logged (Join-Path $build 'maps-compat.log') 'gcc' @(
        '-O2','-D_USE_MATH_DEFINES','-DWIN32_LEAN_AND_MEAN','-DNOMINMAX','-Icompat/win32/include',
        '-c','compat/win32/osk_win32_compat.c','-o','build/portable-native/maps-obj/osk_win32_compat.o'
    )
    if ($rc -ne 0) { Get-Content (Join-Path $build 'maps-compat.log') -Tail 40; throw "maps compat compile failed" }
    $rc = Invoke-Logged (Join-Path $build 'maps-manifest.log') 'windres' @(
        '-I','compat/win32','compat/win32/utf8_manifest.rc','-O','coff',
        '-o','build/portable-native/maps-obj/utf8_manifest.o'
    )
    if ($rc -ne 0) { Get-Content (Join-Path $build 'maps-manifest.log') -Tail 40; throw "maps manifest compile failed" }

    $mapsArgs = @(
        '-O2','-std=gnu++17','-Wall','-Wextra','-Wno-unused-parameter',
        '-D_USE_MATH_DEFINES','-DWIN32_LEAN_AND_MEAN','-DNOMINMAX',
        '-include','compat/win32/osk_win32_compat.h',
        '-Icompat/win32/include','-Ibuild/portable-native','-Itools/oskc','-Itools',
        '-Ishared/include','-Ithird_party/meshoptimizer/src','-Iengine',
        'engine/app/ctr/maps.cpp','tools/oskc/bsa.cpp','tools/oskc/dds.cpp','tools/oskc/util.cpp',
        'build/portable-native/maps-obj/osk_win32_compat.o',
        'build/portable-native/maps-obj/utf8_manifest.o',
        $binmode, '-static','-static-libgcc','-static-libstdc++','-lz',
        '-o','build/portable-native/osk-maps.exe'
    )
    $rc = Invoke-Logged (Join-Path $build 'maps-build.log') 'g++' $mapsArgs
    if ($rc -ne 0) { Get-Content (Join-Path $build 'maps-build.log') -Tail 60; throw "osk-maps build failed" }

    # 4. Copy executables into the portable output bin and strip symbols.
    foreach ($t in $tools) {
        Copy-Item (Join-Path $build "tools\oskc\$t.exe") (Join-Path $out "$t.exe") -Force
    }
    Copy-Item (Join-Path $build 'osk-maps.exe') (Join-Path $out 'osk-maps.exe') -Force
    $rc = Invoke-Logged (Join-Path $build 'light95.log') 'g++' @(
        '-O3','-std=c++17','-Wall','-Wextra','-municode','-fopenmp','-static','-Ishared/include',
        'tools/ctr-converter/light95.cpp','-o','build/portable-native/osk-light95.exe'
    )
    if ($rc -ne 0) { Get-Content (Join-Path $build 'light95.log') -Tail 60; throw "osk-light95 build failed" }
    Copy-Item (Join-Path $build 'osk-light95.exe') (Join-Path $out 'osk-light95.exe') -Force
    & (Join-Path $PSScriptRoot 'build_skin95.ps1') -Bin $out -Toolchain $binDir
    $all = $tools + @('osk-maps','osk-light95','osk-skin95')
    if (-not $NoStrip) {
        foreach ($t in $all) {
            $rc = Invoke-Logged (Join-Path $build 'strip.log') 'strip.exe' @('--strip-all', (Join-Path $out "$t.exe"))
            if ($rc -ne 0) { throw "strip failed for $t" }
        }
    }

    # Optional standalone x64 decoder. Never strip a third-party binary.
    if ($FFmpeg) {
        Copy-Item -LiteralPath $FFmpeg -Destination (Join-Path $out 'ffmpeg.exe') -Force
        $all += 'ffmpeg'
    }

    # 5. Write a sha256sum-compatible manifest of the portable bin.
    $manifest = Join-Path $build 'portable93-manifest.sha256'
    $lines = New-Object System.Collections.Generic.List[string]
    $total = 0
    foreach ($t in ($all | Sort-Object)) {
        $f = Join-Path $out "$t.exe"
        $item = Get-Item $f
        $hash = (Get-FileHash -Algorithm SHA256 $f).Hash.ToLowerInvariant()
        $lines.Add("$hash  $($item.Name)")
        $total += $item.Length
    }
    [IO.File]::WriteAllLines($manifest, $lines, $utf8)
    Write-Host "Built $($all.Count) native Windows x64 executables in $out"
    Write-Host ("Total size: {0:N1} MB; manifest: {1}" -f ($total / 1MB), $manifest)
}
finally {
    Pop-Location
}
