param([switch]$Play,[switch]$Early,[switch]$Baseline,[switch]$Frontend,[switch]$ExitOnly,[switch]$ContinueProbe,[switch]$Dialogue,[switch]$Editor,[ValidateSet('Helgen','Skills','Cart')]$World95)
if ($World95 -and $PSBoundParameters.Count -ne 1) {throw 'Use -World95 alone'}
if ($Editor) { $ContinueProbe=$true }
if ($Dialogue -and ($Play -or $Early -or $Baseline -or $Frontend -or $ExitOnly -or $ContinueProbe)) { throw 'Use -Dialogue alone' }
if ($ContinueProbe -and ($Play -or $Early -or $Baseline -or $Frontend -or $ExitOnly)) { throw 'Use -ContinueProbe alone' }
if ($ExitOnly -and ($Play -or $Early -or $Baseline -or $Frontend)) { throw 'Use -ExitOnly alone' }
$ErrorActionPreference='Stop'
$log="$env:APPDATA\Azahar\sdmc\OpenSK93.txt"
$cxi=(Resolve-Path 'build\ctr-shared\logic.cxi').Path
$cia=(Resolve-Path 'build\ctr-shared\OpenSK93.cia').Path
$hash=(Get-FileHash $cia).Hash.ToLowerInvariant()
$cxiHash=(Get-FileHash $cxi).Hash
$start=Get-Date
$mode="$env:APPDATA\Azahar\sdmc\OpenSK93.mode"
if (Test-Path $mode) { throw "Existing $mode" }
$azcfg="$env:APPDATA\Azahar\config\qt-config.ini"
$azcfgBytes=$null
if (Test-Path $azcfg) {
    $azcfgBytes=[IO.File]::ReadAllBytes($azcfg)
    $aztext=[Text.Encoding]::UTF8.GetString($azcfgBytes)
    $muted=[regex]::Replace($aztext,'(?m)^volume=\d+(?=\r?$)','volume=0')
    $muted=[regex]::Replace($muted,'(?m)^volume\\default=true(?=\r?$)','volume\default=false')
    if ($muted -ne $aztext) {
        [IO.File]::WriteAllText($azcfg,$muted,(New-Object Text.UTF8Encoding($false)))
    }
}
try {
    if ($World95) {
        $base="$env:APPDATA\Azahar\sdmc\3ds"
        $data="$base\World95-probe"
        $original="$base\OpenSK58"
        $backup="$base\OpenSK58-before95"
        if ((Get-Process azahar -ErrorAction SilentlyContinue) -or (Test-Path $backup)) {throw 'Azahar or backup already present'}
        foreach ($file in 'worlds.osk','chargen.osk','voices_quests.osk','maps58.idx','statsmenu.oswz') {
            if (!(Test-Path "$data\$file")) {throw "Missing World95 $file"}
        }
        Rename-Item $original 'OpenSK58-before95'
        $saved95=$true
        Rename-Item $data 'OpenSK58'
        $mounted95=$true
    }
    if ($ContinueProbe) {
        $root="$env:APPDATA\Azahar\sdmc\3ds\OpenSK58"
        $bytes=[IO.File]::ReadAllBytes("$root\test93-saves\slot1.oss")
        if ($bytes.Length -lt 256) { throw 'Run -Play to create a replay save first' }
        $probe=New-Item -ItemType Directory -Path "$root\continue93-probe"
        # Equal index and timestamp: slot 63 wins the tie, but fails its first chunk CRC.
        [IO.File]::WriteAllBytes("$probe\slot64.oss.bak",$bytes)
        $bytes[144]=$bytes[144] -bxor 1
        [IO.File]::WriteAllBytes("$probe\slot63.oss",$bytes)
    }
    Set-Content $mode $(if ($World95 -eq 'Helgen') {'H'} elseif ($World95 -eq 'Cart') {'J'} elseif ($World95) {'K'} elseif ($Editor) {'P'} elseif ($Dialogue) {'D'} elseif ($ContinueProbe) {'C'} elseif ($ExitOnly) {'X'} elseif ($Frontend) {'F'} elseif ($Play -and $Baseline) {'B'} elseif ($Play -and $Early) {'E'} elseif ($Play) {'R'} else {'T'}) -Encoding ascii
    $p=Start-Process 'C:\Program Files\Azahar\azahar.exe' -ArgumentList $cxi -PassThru
    if ($World95) {
        $deadline=$start.AddSeconds($(if ($World95 -eq 'Helgen') {1600} else {200}))
        do {
            Start-Sleep -Milliseconds 1000
            if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -ge $start) {
                $text=Get-Content $log -Raw -Encoding UTF8
                if ($text -match 'CTR93 exit graphics released') {break}
            }
        } while (!$p.HasExited -and (Get-Date) -lt $deadline)
        if (!$text) {throw 'No fresh log'}
        Copy-Item $log "build\ctr-shared\${World95}95.log"
        $text -split "`n" | Select-String 'CTR91 maps |CTR96 |CTR95 (skills|Helgen)|intro95:|CTR91 audio end|CTR93 exit graphics' | Select-Object -Last 18
        $pattern=if ($World95 -eq 'Helgen') {'^(cart95|ride95|helgen95)\.'} elseif ($World95 -eq 'Cart') {'^cart96-'} else {'^skills95-'}
        $shots=Get-ChildItem "$env:APPDATA\Azahar\sdmc" -File | Where-Object {$_.Name -match $pattern -and $_.Extension -in '.raw','.bgr' -and $_.LastWriteTime -ge $start}
        foreach ($shot in $shots) {
            Copy-Item $shot.FullName build\ctr-shared
            python "$PSScriptRoot\screens93.py" "build\ctr-shared\$($shot.Name)"
            if ($LASTEXITCODE) {throw "Invalid capture: $($shot.Name)"}
        }
        $end=if ($World95 -eq 'Cart') {'CTR96 cart 360 skins [1-9]\d*'} else {"CTR95 $World95 PASS"}
        if ($World95 -eq 'Cart' -and @($shots).Count -ne 3) {throw 'Missing cart captures'}
        if ($text -notmatch $end -or $text -notmatch 'CTR93 exit graphics released' -or
            $text -notmatch 'CTR91 maps (8073|8175) ok 1' -or $text -notmatch 'empty 0 IO errors 0') {throw "World95 $World95 failed"}
        if ($World95 -eq 'Skills' -and ($text -notmatch 'CTR96 preload settled' -or
            $text -notmatch 'GPU submitted 1 land [1-9]\d* parts [1-9]\d*' -or
            'skills95-first.bgr' -notin $shots.Name -or 'skills95-world.bgr' -notin $shots.Name)) {throw 'World95 first frame incomplete'}
        if ($World95 -eq 'Skills') {
            python "$PSScriptRoot\screens93.py" --compare-start build\ctr-shared\skills95-first.png build\ctr-shared\skills95-world.png
            if ($LASTEXITCODE) {throw 'World95 first frame mismatch'}
        }
        if ($World95 -eq 'Skills' -and ($text -notmatch 'CTR95 skills sky ready 1' -or
            $text -notmatch 'statsmenu closed: .*0 script errors' -or $text -match 'CTR bulk alloc failed')) {
            throw 'World95 skills rendering failed'
        }
        return
    }
    if ($ExitOnly -or $ContinueProbe -or $Dialogue) {
        $deadline=$start.AddSeconds(150)
        do {
            Start-Sleep -Milliseconds 500
            if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -ge $start) {
                $text=Get-Content $log -Raw -Encoding UTF8
                if ($text -match 'CTR93 exit graphics released') { break }
            }
        } while (!$p.HasExited -and (Get-Date) -lt $deadline)
        if (!$text) { throw 'No fresh exit log' }
        if ($Dialogue) {
            Copy-Item $log build\ctr-shared\dialogue93.log
            if ($text -notmatch '(?s)CTR93 request wait PASS.*CTR93 hooks movement PASS') {
                throw 'Quest controls or wait failed: see build\ctr-shared\dialogue93.log'
            }
            if ($text -notmatch '(?s)CTR93 dialogue touch PASS.*CTR93 exit graphics released') { throw 'Dialogue failed: see dialogue93.log' }
            if ($text -notmatch '(?s)CTR93 crosshair door 0001341f.*CTR93 crosshair actor') { throw 'Activation prompt failed' }
            foreach ($name in 'talk93.raw','talk93.bgr','line93.raw','line93.bgr','door93.bgr','actor93.bgr','crime93.bgr') {
                $file="$env:APPDATA\Azahar\sdmc\$name"
                if ((Test-Path $file) -and (Get-Item $file).LastWriteTime -ge $start) { Copy-Item $file build\ctr-shared }
            }
            $text -split "`n" | Select-String 'dialogue touch|dialoguemenu closed|CTR93 hooks|CTR93 request wait'
            return
        }
        if ($ContinueProbe) {
            if ($Editor) { Copy-Item $log build\ctr-shared\editor95.log }
            else { Copy-Item $log build\ctr-shared\continue93.log }
            if ($text -notmatch 'CTR93 exit graphics released') {
                throw "Continue probe incomplete; last log: $(($text.TrimEnd() -split "`n")[-1])"
            }
            if ($text -notmatch 'CTR91 maps [1-9]\d* ok 1' -or $text -notmatch 'CTR91 maps stream open 0\b' -or
                $text -match 'pak: cannot open [^\r\n]*/(textures|actors_npc_tex|actors_static_tex)\.osk') {
                throw 'CTR texture index, stream or optional pak mounting failed: see continue93.log'
            }
            if (Test-Path "$root\chargen.osk") {
                foreach ($name in 'editor95.raw','editor95.bgr','face95.raw','face95.bgr','editor95-3p.bgr','face95-3p.bgr') {
                    $shot="$env:APPDATA\Azahar\sdmc\$name"
                    if (!(Test-Path $shot) -or (Get-Item $shot).LastWriteTime -lt $start) {throw "Missing $name"}
                    Copy-Item $shot build\ctr-shared
                }
                if ($text -notmatch '(?s)CTR93 chargen PASS.*CTR95 editor PASS from 1P.*CTR95 editor PASS from 3P.*CTR93 exit probe ready') {
                    throw 'Character creation failed: see build\ctr-shared\continue93.log'
                }
            }
            $text -split "`n" | Select-String 'CTR93 chargen|CTR95 editor'
            if ($Editor) {
                if ($text -notmatch 'CTR95 editor PASS from 3P') {throw 'Editor probe failed'}
                return
            }
            if ($text -notmatch '(?s)CTR93 pause settings PASS.*PICA capture sdmc:/favorites93.bgr.*CTR93 request favorites PASS.*CTR93 exit probe ready') {
                throw 'Favorites probe failed: see build\ctr-shared\continue93.log'
            }
            Copy-Item "$env:APPDATA\Azahar\sdmc\favorites93.bgr" build\ctr-shared\favorites93.bgr
            Copy-Item "$env:APPDATA\Azahar\sdmc\pause-settings93.raw" build\ctr-shared\pause-settings93.raw
            if ($text -notmatch 'CTR93 map PASS') { throw 'Map probe failed' }
            foreach ($name in 'map93.bgr','map93-turn.bgr') {
                Copy-Item "$env:APPDATA\Azahar\sdmc\$name" build\ctr-shared
            }
            if (Test-Path "$root\oct94.bin") {
                $shot="$env:APPDATA\Azahar\sdmc\continue93.bgr"
                if ($text -notmatch 'CTR94 LOD page \d+ tile [1-9]\d* trees [1-9]\d*' -or
                    $text -notmatch 'PICA capture sdmc:/continue93.bgr' -or
                    (Get-Item $shot).LastWriteTime -lt $start) {
                    throw 'Regional LOD or capture missing: see build\ctr-shared\continue93.log'
                }
                Copy-Item $shot build\ctr-shared\continue93.bgr
                $text -split "`n" | Select-String 'CTR94 LOD|PICA capture sdmc:/continue93'
            }
            if ($text -notmatch '(?s)CTR93 menu continue\r?\n.*CTR93 continue slot 63 result -1.*recovered from \.bak.*CTR93 continue slot 64 result 1.*CTR93 quick load PASS.*CTR91 play end frames 12 .*?empty 0 IO errors 0.*CTR93 exit graphics released') {
                throw 'Continue failed: see build\ctr-shared\continue93.log'
            }
            Write-Output 'CTR93 Continue PASS: corrupt slot 63 -> slot 64 backup, 12 frames, clean exit'
            return
        }
        Copy-Item $log build\ctr-shared\exit93.log
        if ($text -notmatch '(?s)CTR93 HOME suspend wide 0.*CTR93 HOME restore wide 0.*CTR91 audio end [^\r\n]*errors 0\b.*CTR audio close writes [1-9]' -or
            $text -match 'wave buffer stuck' -or
            ($text -match 'CTR93 wide on:' -and $text -notmatch '(?s)CTR93 HOME restore wide 0.*CTR93 wide on:')) {
            throw 'HOME callback or audio recovery failed: see build\ctr-shared\exit93.log'
        }
        if ($text -notmatch '(?s)CTR93 exit probe ready.*CTR93 exit saves and UI released.*CTR91 play end frames 12 .*?empty 0 IO errors 0.*CTR91 engine released heap.*CTR91 shutdown heap[^\r\n]*failures 0.*CTR93 exit graphics released') {
            throw 'Exit probe failed: see build\ctr-shared\exit93.log'
        }
        Write-Output 'CTR93 exit PASS: 12 frames, saves, UI, engine, graphics'
        return
    }
    if ($Frontend) {
        $p.WaitForExit(60000) | Out-Null
        if (!(Test-Path $log) -or (Get-Item $log).LastWriteTime -lt $start) {throw 'No frontend log'}
        $lines=Get-Content $log -Encoding UTF8
        $lines | Select-String 'CTR93'
        if (!($lines -match 'CTR93 frontend PASS')) {throw 'Frontend test failed'}
        python "$PSScriptRoot\check_front93.py" ($start.ToUniversalTime().Ticks.ToString())
        if ($LASTEXITCODE) {throw 'Frontend captures failed'}
        return
    }
    while (!$p.HasExited -and (Get-Date) -lt $start.AddSeconds(1500)) {
        Start-Sleep -Milliseconds 500
        if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -ge $start) {
            $lines=Get-Content $log -Encoding UTF8
            if ($Play) {
                if ($lines -match 'CTR93 exit graphics released') { break }
            } elseif ($lines -match 'CTR91 (PASS|FAIL)') { break }
        }
    }
    $lines=Get-Content $log -Encoding UTF8
    if (!($lines -match 'CTR91 (PASS|FAIL|shutdown heap)')) { throw 'Incomplete OpenSK93 run' }
    Copy-Item $log build\ctr-shared\azahar.log
    $lines | Select-Object -Last 14
    if (!($lines -match 'env ok \(176280 bytes\)') -or !($lines -match 'start game: 334 quests started')) {
        throw 'ARM11 logic test failed'
    }
    if ($Play) {
        python "$PSScriptRoot\check92.py" ($start.ToUniversalTime().Ticks.ToString())
        if ($LASTEXITCODE) {throw 'play failed'}
        if ((Get-FileHash $cia).Hash -ne $hash -or (Get-FileHash $cxi).Hash -ne $cxiHash) {
            throw 'Build changed during replay'
        }
        Set-Content build\ctr-shared\verified93.sha256 $hash -Encoding ascii
        return
    }
    & "$PSScriptRoot\check-puzzle.ps1" -Path $log
    & "$PSScriptRoot\check-log.ps1" -Path $log
} finally {
    if ($p -and !$p.HasExited) {
        $null=$p.CloseMainWindow()
        if (!$p.WaitForExit(5000)) { $p.Kill() }
    }
    if ($azcfgBytes) { [IO.File]::WriteAllBytes($azcfg,$azcfgBytes) }
    if ($ContinueProbe -and $probe) { Remove-Item -LiteralPath $probe.FullName -Recurse -Force }
    Remove-Item $mode -ErrorAction SilentlyContinue
    if ($mounted95) {Rename-Item $original 'World95-probe'}
    if ($saved95) {Rename-Item $backup 'OpenSK58'}
}
