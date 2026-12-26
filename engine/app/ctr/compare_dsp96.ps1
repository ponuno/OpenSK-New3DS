# Both runs use the same CXI and the same World95 data. Azahar owns the SD
# directory exclusively, so never run them in parallel.
$ErrorActionPreference='Stop'
$out='build\ctr-shared'
$hash=(Get-FileHash "$out\logic.cxi").Hash
foreach ($scenario in 'Cart','CartDSP') {
    & "$PSScriptRoot\test.ps1" -World95 $scenario
    if ((Get-FileHash "$out\logic.cxi").Hash -ne $hash) { throw 'Build changed during comparison' }
    if ($scenario -eq 'Cart') {
        Copy-Item "$out\Cart95.log" "$out\CartCPU95.log"
    }
}
python "$PSScriptRoot\compare_cart96.py" "$out\CartCPU95.log" "$out\CartDSP95.log"
if ($LASTEXITCODE) {throw 'Inconsistent cart workload or audio errors'}
