param(
    [string]$Bin = 'build\skin95',
    [string]$Toolchain = 'C:\msys64\ucrt64\bin',
    [switch]$WithCheck
)
$ErrorActionPreference = 'Stop'
$previous = $env:PATH
Push-Location (Join-Path $PSScriptRoot '..\..')
try {
    $env:PATH = "$Toolchain;$previous"
    New-Item -ItemType Directory -Force $Bin | Out-Null
    $cc = Join-Path $Toolchain 'g++.exe'
    $flags = @('-std=c++17','-O3','-Wall','-static','-s','-Ishared/include','-Iengine/app/ctr')
    $mesh = 'third_party/meshoptimizer/src'
    & $cc @flags -municode "-I$mesh" tools/ctr-converter/skin95.cpp `
        "$mesh/simplifier.cpp" "$mesh/quantization.cpp" -o (Join-Path $Bin 'osk-skin95.exe')
    if ($LASTEXITCODE) { throw 'osk-skin95 build failed' }
    if ($WithCheck) {
        & $cc @flags tools/ctr-converter/check_skin95.cpp -o (Join-Path $Bin 'check-skin95.exe')
        if ($LASTEXITCODE) { throw 'check-skin95 build failed' }
    }
} finally {
    $env:PATH = $previous
    Pop-Location
}
