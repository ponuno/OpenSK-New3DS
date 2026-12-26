# Uncap the limiter only in the two automated walk modes.
$ErrorActionPreference='Stop'
$out='build\ctr-shared'
$hash=(Get-FileHash "$out\logic.cxi").Hash
$rows=foreach ($scenario in 'WalkCPU','WalkMaestro') {
    & "$PSScriptRoot\test.ps1" -World95 $scenario | Out-Host
    if ((Get-FileHash "$out\logic.cxi").Hash -ne $hash) { throw 'Build changed during comparison' }
    $log=Get-Content "$out\${scenario}95.log" -Raw
    $enabled=[int]($scenario -eq 'WalkMaestro')
    if ($log -notmatch "CTR96 walk unlocked 1 maestro $enabled" -or
        $log -notmatch 'CTR96 walk FX ([\d.]+) ms') { throw 'Missing unlocked FX measurement' }
    $fx=$Matches[1]
    if ($enabled -and $log -notmatch 'CTR96 Maestro ready 1 ramps [1-9]\d* draws [1-9]\d* vertices [1-9]') {
        throw 'No hardware palette draws'
    }
    if ($log -notmatch 'CTR96 walk visible ([\d.]+) peak (\d+)') { throw 'Missing actors' }
    $visible=$Matches[1]
    if ($log -notmatch 'CTR96 walk distance ([\d.]+) skins ([\d.]+) fps ([\d.]+) median ([\d.]+) p95 ([\d.]+) max ([\d.]+) ms over40 (\d+)/300') { throw 'Missing walk times' }
    [pscustomobject]@{Mode=$scenario;Distance=$Matches[1];Visible=$visible;Skins=$Matches[2];FPS=$Matches[3];Median=$Matches[4];P95=$Matches[5];Max=$Matches[6];Over40=$Matches[7];FXms=$fx}
}
$rows | Format-Table -AutoSize
python "$PSScriptRoot\screens93.py" --maestro $out
if ($LASTEXITCODE) {throw 'Palette capture comparison failed'}
if ($rows[0].Distance -ne $rows[1].Distance -or $rows[0].Visible -ne $rows[1].Visible -or
    $rows[0].Skins -ne $rows[1].Skins) {Write-Warning 'Walk workloads differ; repeat before comparing FPS'}
