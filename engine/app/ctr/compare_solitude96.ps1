# Compare the same three streets with and without the CSND one-shot probe.
$ErrorActionPreference='Stop'
$out='build\ctr-shared'
$hash=(Get-FileHash "$out\logic.cxi").Hash
$rows=foreach ($scenario in 'Solitude','SolitudeCSND') {
    & "$PSScriptRoot\test.ps1" -World95 $scenario | Out-Host
    if ((Get-FileHash "$out\logic.cxi").Hash -ne $hash) { throw 'Build changed during comparison' }
    $log=Get-Content "$out\${scenario}95.log" -Raw
    foreach ($view in 0..2) {
        $pattern="CTR96 Solitude view $view world 00037edf pos ([-\d]+) ([-\d]+) ([-\d]+) parts (\d+) skins (\d+) omitted (\d+) ms ([\d.]+) fps ([\d.]+)"
        if ($log -notmatch $pattern) {throw "Missing $scenario view $view"}
        [pscustomobject]@{
            Mode=$scenario
            Place=@('Gate','Castle Dour','Bards')[ $view ]
            Position=$Matches[1..3] -join ','
            Parts=$Matches[4]
            Skins=$Matches[5]
            Omitted=$Matches[6]
            FPS=$Matches[8]
        }
        Copy-Item "$out\solitude96-$view.png" "$out\$scenario-$view.png"
    }
}
$rows | Format-Table -AutoSize
