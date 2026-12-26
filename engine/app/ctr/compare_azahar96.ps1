# Compare real elapsed time, not just the ARM11 clock printed in the game log.
param([ValidateSet('LLE','HLE','LLE_MT')][string[]]$Modes=@('LLE','HLE','LLE_MT'))
$ErrorActionPreference='Stop'
$root="$env:APPDATA\Azahar"
$ini="$root\config\custom\0004000000F73800.ini"
$out='build\ctr-shared'
if ((Get-Process azahar -ErrorAction SilentlyContinue) -or (Test-Path "$root\sdmc\OpenSK93.mode")) {
    throw 'Close Azahar before benchmarking'
}
$original=[IO.File]::ReadAllBytes($ini)
$settings=[IO.File]::ReadAllText($ini)
$key='(?m)^audio_emulation(?:\\(?:default|use_global))?=[^\r\n]*\r?\n'
if ($settings -notmatch '(?m)^\[Audio\]\r?$') {throw 'Missing OpenSK audio settings'}
$settings=[regex]::Replace($settings,$key,'')
$backup="$out\azahar-$(Get-Date -Format yyyyMMdd-HHmmss)"
New-Item -ItemType Directory -Path $backup | Out-Null
[IO.File]::WriteAllBytes("$backup\original.ini",$original)
$values=@{LLE=1;HLE=0;LLE_MT=2}
$binaryDir=if ($env:CTR_CHECK_OUT) {$env:CTR_CHECK_OUT} else {$out}
$hash=(Get-FileHash "$binaryDir\logic.cxi").Hash
try {
    foreach ($name in $Modes) {
        $cfg=$settings.Replace('[Audio]',"[Audio]`r`naudio_emulation\use_global=false`r`naudio_emulation\default=false`r`naudio_emulation=$($values[$name])")
        [IO.File]::WriteAllText($ini,$cfg,(New-Object Text.UTF8Encoding($false)))
        $start=[DateTime]::UtcNow
        $timer=[Diagnostics.Stopwatch]::StartNew()
        $result=& powershell -NoProfile -ExecutionPolicy Bypass -File "$PSScriptRoot\test.ps1" -World95 CartDSP
        $rc=$LASTEXITCODE
        $timer.Stop()
        $result | Out-File "$backup\$name.txt"
        if (Get-Process azahar -ErrorAction SilentlyContinue) {throw 'Azahar still running'}
        if ((Get-FileHash "$binaryDir\logic.cxi").Hash -ne $hash) {throw 'Build changed'}
        Copy-Item "$root\log\azahar_log.txt" "$backup\$name-emu.log"
        Copy-Item "$root\sdmc\OpenSK93.txt" "$backup\$name-game.log"
        $emu=Get-Content "$backup\$name-emu.log" -Raw
        $game=Get-Content "$backup\$name-game.log" -Raw
        $first=(Get-Item "$root\sdmc\cart96-60.bgr").LastWriteTimeUtc
        $last=(Get-Item "$root\sdmc\cart96-360.bgr").LastWriteTimeUtc
        if ($rc -or $first -lt $start -or $last -le $first -or $game -notmatch 'CTR93 exit graphics released') {
            Write-Warning "$name failed; see $backup"
            continue
        }
        $seconds=($last-$first).TotalSeconds
        [pscustomobject]@{
            Mode=$name
            Reported=[regex]::Match($emu,'Audio_Emulation: ([^\r\n]+)').Groups[1].Value
            WallFPS=[math]::Round(300/$seconds,2)
            RideSeconds=[math]::Round($seconds,2)
            TotalSeconds=[math]::Round($timer.Elapsed.TotalSeconds,2)
            Logs=$backup
        } | Format-List
    }
} finally {
    [IO.File]::WriteAllBytes($ini,$original)
}
