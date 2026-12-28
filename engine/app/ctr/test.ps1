param([switch]$Play,[switch]$Early,[switch]$Baseline,[switch]$Frontend,[switch]$ExitOnly,[switch]$ContinueProbe,[switch]$Dialogue,[switch]$Editor,[ValidateSet('Gpu109','Gpu107','Helgen','Dungeon','Skills','Cart','CartDSP','CartCSND','Solitude','SolitudeCSND','SolitudeCold','Walk','WalkForward','WalkCPU','WalkMaestro','Grass','Decals')]$World95)
$tune109=$World95 -eq 'Gpu109'
if ($tune109) { $World95='Gpu107' }
$unlocked=$World95 -in 'WalkCPU','WalkMaestro'
$scenario96=$World95
if ($unlocked) { $World95='Walk' }
$walkForward=$World95 -eq 'WalkForward'
if ($walkForward) { $World95='Walk' }
$cityCold=$World95 -eq 'SolitudeCold'
if ($cityCold) { $World95='Solitude' }
$citySound=$World95 -eq 'SolitudeCSND'
if ($citySound) { $World95='Solitude' }
$csndProbe=$World95 -eq 'CartCSND'
$dspProbe=$World95 -eq 'CartDSP'
if ($dspProbe -or $csndProbe) { $World95='Cart' }
if ($World95 -and $PSBoundParameters.Count -ne 1) {throw 'Use -World95 alone'}
if ($Editor) { $ContinueProbe=$true }
if ($Dialogue -and ($Play -or $Early -or $Baseline -or $Frontend -or $ExitOnly -or $ContinueProbe)) { throw 'Use -Dialogue alone' }
if ($ContinueProbe -and ($Play -or $Early -or $Baseline -or $Frontend -or $ExitOnly)) { throw 'Use -ContinueProbe alone' }
if ($ExitOnly -and ($Play -or $Early -or $Baseline -or $Frontend)) { throw 'Use -ExitOnly alone' }
$ErrorActionPreference='Stop'
$log="$env:APPDATA\Azahar\sdmc\OpenSK93.txt"
$binaryDir=if ($env:CTR_CHECK_OUT) {$env:CTR_CHECK_OUT} else {'build\ctr-shared'}
$cxi=(Resolve-Path "$binaryDir\logic.cxi").Path
if ($unlocked -and (Get-Item "$PSScriptRoot\maestro96.h").LastWriteTimeUtc -gt (Get-Item $cxi).LastWriteTimeUtc) {
    throw 'Rebuild the CXI after changing the hardware palette path'
}
$cia=(Resolve-Path "$binaryDir\OpenSK93.cia").Path
$hash=(Get-FileHash $cia).Hash.ToLowerInvariant()
$cxiHash=(Get-FileHash $cxi).Hash
$start=Get-Date
$mode="$env:APPDATA\Azahar\sdmc\OpenSK93.mode"
if (Test-Path $mode) { throw "Existing $mode" }
$azcfg="$env:APPDATA\Azahar\config\qt-config.ini"
$restore95="$azcfg.OpenSK-restore"
if (Test-Path $restore95) {throw "Interrupted run: check $restore95 before starting Azahar"}
$azcfgBytes=$null
try {
if (Test-Path $azcfg) {
    $azcfgBytes=[IO.File]::ReadAllBytes($azcfg)
    $aztext=[Text.Encoding]::UTF8.GetString($azcfgBytes)
    $muted=[regex]::Replace($aztext,'(?m)^volume=\d+(?=\r?$)','volume=0')
    $muted=[regex]::Replace($muted,'(?m)^volume\\default=true(?=\r?$)','volume\default=false')
    if ($muted -ne $aztext) {
        [IO.File]::Copy($azcfg,$restore95,$false)
        [IO.File]::WriteAllText($azcfg,$muted,(New-Object Text.UTF8Encoding($false)))
    }
}
    if ($World95) {
        $base="$env:APPDATA\Azahar\sdmc\3ds"
        $data="$base\World95-probe"
        $original="$base\OpenSK"
        $backup="$base\OpenSK-before95"
        if ((Get-Process azahar -ErrorAction SilentlyContinue) -or (Test-Path $backup)) {throw 'Azahar or backup already present'}
        foreach ($file in 'worlds.osk','chargen.osk','voices_quests.osk','maps58.idx','statsmenu.oswz') {
            if (!(Test-Path "$data\$file")) {throw "Missing World95 $file"}
        }
        Rename-Item $original 'OpenSK-before95'
        $saved95=$true
        Rename-Item $data 'OpenSK'
        $mounted95=$true
    }
    if ($ContinueProbe) {
        $root="$env:APPDATA\Azahar\sdmc\3ds\OpenSK"
        $bytes=[IO.File]::ReadAllBytes("$root\test93-saves\slot1.oss")
        if ($bytes.Length -lt 256) { throw 'Run -Play to create a replay save first' }
        $probe=New-Item -ItemType Directory -Path "$root\continue93-probe"
        # Equal index and timestamp: slot 63 wins the tie, but fails its first chunk CRC.
        [IO.File]::WriteAllBytes("$probe\slot64.oss.bak",$bytes)
        $bytes[144]=$bytes[144] -bxor 1
        [IO.File]::WriteAllBytes("$probe\slot63.oss",$bytes)
    }
    Set-Content $mode $(if ($World95 -eq 'Walk') {'W'} elseif ($cityCold) {'Z'} elseif ($citySound) {'s'} elseif ($World95 -eq 'Solitude') {'S'} elseif ($csndProbe) {'N'} elseif ($dspProbe) {'j'} elseif ($World95 -eq 'Helgen') {'H'} elseif ($World95 -eq 'Cart') {'J'} elseif ($World95) {'K'} elseif ($Editor) {'P'} elseif ($Dialogue) {'D'} elseif ($ContinueProbe) {'C'} elseif ($ExitOnly) {'X'} elseif ($Frontend) {'F'} elseif ($Play -and $Baseline) {'B'} elseif ($Play -and $Early) {'E'} elseif ($Play) {'R'} else {'T'}) -Encoding ascii
    if ($walkForward) {Set-Content $mode 'w' -Encoding ascii}
    if ($World95 -eq 'Grass') {Set-Content $mode 'g' -Encoding ascii}
    if ($World95 -eq 'Decals') {Set-Content $mode 'd' -Encoding ascii}
    if ($World95 -eq 'Dungeon') {
        if (!$env:CTR_KEEP_SAVE) {throw 'Set CTR_KEEP_SAVE to an arrival save inside Helgen Keep'}
        $keep117=New-Item -ItemType Directory -Path "$original\dungeon117-probe"
        [IO.File]::Copy((Resolve-Path $env:CTR_KEEP_SAVE).Path,"$keep117\autosave3.oss",$false)
        Set-Content $mode 'I' -Encoding ascii
    }
    if ($World95 -eq 'Gpu107') {Set-Content $mode 'G' -Encoding ascii}
    if ($tune109) {
        $pack109="$env:APPDATA\Azahar\sdmc\land109.etc"
        [IO.File]::Copy((Resolve-Path 'build/land109.etc').Path,$pack109,$false)
        $copied109=$true
        Set-Content $mode 'Q' -Encoding ascii
    }
    if ($unlocked) {Set-Content $mode $(if ($scenario96 -eq 'WalkCPU') {'U'} else {'u'}) -Encoding ascii}
    if ($env:CTR_MAPS110) {
        if (!$World95 -or $World95 -eq 'Gpu107') {throw 'Use CTR_MAPS110 with a gameplay World95 probe'}
        $pack110="$original\maps110.bin"
        [IO.File]::Copy((Resolve-Path $env:CTR_MAPS110).Path,$pack110,$false)
        $copied110=$true
    }
    if ($env:CTR_OPT111) {
        if ($env:CTR_OPT111 -cnotmatch '^(OFF|A|[VZHPNSICBTKRMQDGFLUJXYWE0123456789abcouprsmdvqz]{1,31})$' -or $World95 -eq 'Gpu107' -or
            ($env:CTR_OPT111.Contains('a') -and $env:CTR_OPT111.Contains('b')) -or
            ($env:CTR_OPT111 -ceq 'A' -and $World95 -ne 'Cart')) {
            throw 'CTR_OPT111: use OFF or a combination of VZHPNSICBTKRMQDGFLUJXYWE0123456789abcouprsmdvqz for gameplay'
        }
        $cfg111="$env:APPDATA\Azahar\sdmc\OpenSK111.cfg"
        $stream111=[IO.File]::Open($cfg111,[IO.FileMode]::CreateNew)
        $created111=$true
        try {
            $bytes111=[Text.Encoding]::ASCII.GetBytes($env:CTR_OPT111)
            $stream111.Write($bytes111,0,$bytes111.Length)
        } finally { $stream111.Dispose() }
    }
    $p=Start-Process 'C:\Program Files\Azahar\azahar.exe' -ArgumentList $cxi -PassThru
    if ($World95) {
        # LLE can run at a third of real time. Allow a slow but advancing
        # replay, and distinguish a stalled guest from a wall-clock limit.
        $deadline=$start.AddSeconds($(if ($World95 -in 'Helgen','Gpu107') {3600} else {200}))
        $lastProgress=$start
        $lastFrame=0
        $emuLog="$env:APPDATA\Azahar\log\azahar_log.txt"
        do {
            Start-Sleep -Milliseconds 1000
            if ((Test-Path $log) -and (Get-Item $log).LastWriteTime -ge $start) {
                # The guest truncates the log before flushing its first lines.
                $text=[string](Get-Content $log -Raw -Encoding UTF8)
                if (!$text) {continue}
                if ($World95 -eq 'Cart' -and (Get-Date) -gt $start.AddSeconds(50) -and
                    $text -match 'CTR93 settings defaults' -and $text -notmatch 'CTR93 menu skipped automated') {
                    throw 'Cart probe did not bypass the frontend'
                }
                if ($text -match 'CTR93 exit graphics released') {break}
                if ($World95 -in 'Helgen','Gpu107') {
                    $checkpoints=[regex]::Matches($text,'CTR95 Helgen frames (\d+) cart')
                    if ($checkpoints.Count) {
                        $frame=[int]$checkpoints[$checkpoints.Count-1].Groups[1].Value
                        if ($frame -gt $lastFrame) {
                            $lastProgress=Get-Date
                            $lastFrame=$frame
                        }
                    }
                    if ((Get-Date) -gt $lastProgress.AddSeconds(300)) {
                        Copy-Item $log "build\ctr-shared\${World95}95.log"
                        throw "Helgen: no progress for 300 seconds after frame $lastFrame"
                    }
                }
                if ($World95 -in 'Helgen','Gpu107' -and (Test-Path $emuLog) -and
                    (Get-Item $emuLog).LastWriteTime -ge $start -and
                    ((Get-Content $emuLog -Tail 100) -match 'Emulated program broke execution! Reason: PANIC')) {
                    Copy-Item $emuLog "build\ctr-shared\${World95}-azahar-panic.log"
                    Copy-Item $log "build\ctr-shared\${World95}95.log"
                    throw "ARM11 panic: see ${World95}-azahar-panic.log and ${World95}95.log"
                }
            }
        } while (!$p.HasExited -and (Get-Date) -lt $deadline)
        if (!$text) {throw 'No fresh log'}
        $resultName=if ($unlocked) {$scenario96} elseif ($walkForward) {'WalkForward'} elseif ($cityCold) {'SolitudeCold'} elseif ($citySound) {'SolitudeCSND'} else {$World95}
        if ($tune109) {$resultName='Gpu109'}
        Copy-Item $log "build\ctr-shared\${resultName}95.log"
        if ($created111) {
            $dir111=New-Item -Force -ItemType Directory -Path "$binaryDir\${resultName}-$env:CTR_OPT111"
            Copy-Item $log "$dir111\run.log"
            if ($text -notmatch 'CTR111 early draws (\d+) horizon hits (\d+) builds (\d+) overflow (\d+) static jobs (\d+) skin jobs (\d+)') {
                throw 'CTR111 missing telemetry'
            }
            $jobs111=$Matches.Clone()
            if ($dspProbe -and $env:CTR_OPT111.Contains('0')) {
                python "$PSScriptRoot/check_log151.py" "$dir111/run.log" cart
                if ($LASTEXITCODE) {throw 'CTR151 FG switching failed'}
                foreach ($kind in 'real','extra') {
                    $shot=Get-Item "$env:APPDATA\Azahar\sdmc\fg151-$kind.bgr"
                    if ($shot.LastWriteTime -lt $start -or $shot.Length -notin 288000,576000) {
                        throw 'Stale or incomplete FG capture'
                    }
                    Copy-Item $shot.FullName $dir111
                }
            }
            if ($dspProbe -and $env:CTR_OPT111 -match '[12]') {
                if ($env:CTR_OPT111.Contains('1') -and $text -notmatch 'CTR149 jobs [1-9]\d* fences') {
                    throw 'CTR149 geometry worker inactive'
                }
                if ($env:CTR_OPT111.Contains('2') -and $text -notmatch 'CTR91 GPU kicks [1-9]\d* lead') {
                    throw 'CTR150 early submission inactive'
                }
            }
            if ($env:CTR_OPT111.Contains('5') -and ($dspProbe -or $World95 -eq 'Helgen')) {
                if ($text.Contains('CTR148 incomplete queue') -or
                    $text -notmatch 'CTR148 observed (?:3 automated 0|-?\d+ automated 1) enabled 1' -or
                    $text -notmatch 'CTR148 frames ([1-9]\d*) worker ([1-9]\d*) batches ([1-9]\d*) wall' -or
                    [int]$Matches[2] -gt [int]$Matches[3]) {
                    throw 'CTR148 animation worker missing or invalid'
                }
            }
            if ($dspProbe -and $env:CTR_OPT111.Contains('3')) {
                if (!$text.Contains('CTR145 requested 1') -or $text -notmatch 'CTR145 mixer target (3|2|-2)\b') {
                    throw 'CTR145 missing mixer decision'
                }
                if (($Matches[1] -eq '3') -ne $text.Contains('CTR145 core3 observed 3')) {
                    throw 'CTR145 mixer target disagrees with processor ID'
                }
            }
            if ($env:CTR_OPT111.Contains('4')) {
                if (!$text.Contains('CTR144 enabled 1')) {throw 'CTR144 profiler inactive'}
                python "$PSScriptRoot/check_profile144.py" "$dir111/run.log"
                if ($LASTEXITCODE) {throw 'CTR144 missing or invalid samples'}
            }
            if ($env:CTR_OPT111 -match '[69]') {
                $uncap=[int]$env:CTR_OPT111.Contains('9')
                $poll=if ($env:CTR_OPT111.Contains('6')) {100} else {500}
                if (!$text.Contains("CTR139 unlocked $uncap poll_us $poll")) {throw 'CTR139 configuration mismatch'}
                if ($uncap) {
                    python "$PSScriptRoot/target158.py" "$dir111/run.log"
                    if ($LASTEXITCODE) {throw 'Azahar FPS report failed'}
                }
                if ($World95 -eq 'Cart' -and $uncap -and $text -notmatch 'CTR140 cap 0 fps [\d.]+ pace [\d.]+ requested 0.000 slept 0 ') {throw 'CTR139 limiter active'}
            }
            if ($env:CTR_OPT111 -match '[78]') {
                $mode138=if ($env:CTR_OPT111.Contains('8')) {2} else {1}
                if (!$text.Contains("CTR138 mode $mode138") -or
                    $text -notmatch 'CTR138 end built (\d+) submitted (\d+) draws (\d+) passes (\d+) peak (\d+)') {
                    throw 'CTR138 wrong mode or missing counters'
                }
                if ($World95 -eq 'Helgen' -and $mode138 -eq 2 -and ![long]$Matches[2]) {throw 'No Point GS draws'}
            }
            if ($env:CTR_OPT111 -match '[XYWE]') {
                $flags135=foreach ($flag in 'X','Y','W','E') {[int]$env:CTR_OPT111.Contains($flag)}
                $line135='CTR135 matrices {0} idle {1} gaze {2} light {3}' -f $flags135
                if (!$text.Contains($line135) -or $text -notmatch 'CTR135 end matrices (\d+)/(\d+) skipped (\d+) blended (\d+) gaze (\d+) light (\d+)/(\d+)') {
                    throw 'CTR135 wrong configuration or missing counters'
                }
                if ($World95 -eq 'Cart' -and (($flags135[0] -and [long]$Matches[2] -eq 0) -or
                    ($flags135[3] -and [long]$Matches[7] -eq 0))) {throw 'CTR135 inactive cache'}
            }
            if ($env:CTR_OPT111.Contains('J') -and (!$text.Contains('CTR131 seams 1') -or
                $text -notmatch 'CTR131 end edges (\d+) builds \d+ overflow 0\b' -or
                ($World95 -eq 'Cart' -and [long]$Matches[1] -eq 0))) {throw 'CTR131 seam check failed'}
            if ($env:CTR_OPT111 -ne 'OFF' -and ($env:CTR_OPT111 -match '[FLU]' -or $env:CTR_OPT111 -match '5.*1|1.*5')) {
                $flags130=foreach ($flag in 'F','L','U') {[int]$env:CTR_OPT111.Contains($flag)}
                if ($env:CTR_OPT111 -match '5.*1|1.*5') {$flags130[0]=1}
                $line130='CTR130 pin {0} stable {1} compact {2}' -f $flags130
                if (!$text.Contains($line130) -or $text -notmatch 'CTR130 end pinned (\d+) held (\d+) packed vertices (\d+) draws (\d+)') {
                    throw 'CTR130 wrong configuration or missing counters'
                }
                if ($World95 -eq 'Cart' -and (($flags130[0] -and !$Matches[1].Trim('0')) -or
                    ($flags130[2] -and !$Matches[4].Trim('0')))) {throw 'CTR130 inactive cart path'}
            }
            if ($env:CTR_OPT111 -match '[DG]') {
                $expected='CTR127 decor {0} grass {1}' -f ([int]$env:CTR_OPT111.Contains('D')),([int]$env:CTR_OPT111.Contains('G'))
                if (!$text.Contains($expected) -or $text -notmatch 'CTR127 end rocks \d+ cover \d+ thin \d+ parts \d+ vertices \d+ tris \d+ duplicate vertices avoided \d+') {
                    throw 'CTR127 wrong configuration or missing detail counters'
                }
            }
            if ($env:CTR_OPT111 -match '[TKRMQ]') {
                $flags122=foreach ($flag in 'T','K','R','M','Q') {[int]$env:CTR_OPT111.Contains($flag)}
                $line122='CTR122 overlap {0} attributes {1} radix {2} residency {3} routing {4}' -f $flags122
                if (!$text.Contains($line122)) {throw 'CTR122 wrong configuration'}
                if ($World95 -eq 'Cart' -and $env:CTR_OPT111.Contains('T') -and
                    $text -notmatch 'CTR122 late [1-9]\d* avg wait') {throw 'No deferred skin jobs'}
                if ($World95 -eq 'Cart' -and $env:CTR_OPT111.Contains('R') -and
                    $text -notmatch 'CTR122 late .* sorted [1-9]\d*') {throw 'No radix work'}
                $text -split "`n" | Select-String 'CTR122'
            }
            if ($env:CTR_OPT111 -ceq 'A') {
                if ($text -notmatch 'CTR112 grid PASS') {throw 'Incomplete grid probe'}
                $grid=@(Get-ChildItem "$env:APPDATA\Azahar\sdmc\grid112-*.bgr" | Where-Object LastWriteTime -ge $start)
                if ($grid.Count -ne 5) {throw 'Expected five fresh grid captures'}
                $grid | Copy-Item -Destination $dir111.FullName
                python "$PSScriptRoot\check_frames112.py" $dir111.FullName
                if ($LASTEXITCODE) {throw 'Grid comparison failed'}
            }
            if ($env:CTR_OPT111 -match '[SI]') {
                if ($text -notmatch 'CTR112 short draws (\d+) strips (\d+) matrices (\d+)') {
                    throw 'CTR112 missing LAND telemetry'
                }
                if ($env:CTR_OPT111.Contains('S') -ne ([long]$Matches[1] -gt 0) -or
                    $env:CTR_OPT111.Contains('I') -ne ([long]$Matches[2] -gt 0)) {
                    throw 'CTR112 LAND path mismatch'
                }
            }
            $npcFlag111=[int]$env:CTR_OPT111.Contains('N')
            if ($text -notmatch "CTR111 VRAM \d earlyZ \d horizon \d parallel \d NPC $npcFlag111\b") {
                throw 'CTR111 wrong NPC mode or missing configuration'
            }
            foreach ($test111 in @('Z','H','P')) {
                $index111=@{Z=1;H=2;P=5}[$test111]
                if (($env:CTR_OPT111.Contains($test111) -or ($test111 -eq 'P' -and $env:CTR_OPT111.Contains('T'))) -ne ([long]$jobs111[$index111] -gt 0)) {
                    throw "CTR111 unexpected work for $test111"
                }
            }
            if ($env:CTR_OPT111.Contains('V') -ne ($text -match 'CTR111 clouds in VRAM 1024 KiB')) {
                throw 'CTR111 VRAM allocation mismatch'
            }
            $text -split "`n" | Select-String 'CTR111|CTR110|CTR108 VRAM'
        }
        if ($copied110) {
            if ($env:CTR_CHECK_OUT) {Copy-Item $log "$binaryDir\${resultName}110.log"}
            if ($text -notmatch 'CTR110 uploads ETC1 [1-9]\d* ETC1A4 [1-9]\d* raw [1-9]\d*' -or
                $text -notmatch 'CTR110 maps [1-9]\d* compressed' -or $text -match 'IO errors [1-9]') {
                throw 'CTR110: missing adaptive formats or texture I/O error'
            }
        }
        if ($World95 -eq 'Dungeon') {
            $text -split "`n" | Select-String 'CTR117|CTR96 preload|CTR91 play '
            foreach ($frame in 48,89,180,240) {
                $shot=Get-Item "$env:APPDATA\Azahar\sdmc\room117-$frame.bgr"
                if ($shot.LastWriteTime -lt $start -or $text -notmatch "CTR117 probe $frame cell \w+ parts [1-9]\d* waiting 0\b") {
                    throw "Dungeon: missing geometry or stale capture at $frame"
                }
                Copy-Item $shot.FullName $binaryDir
            }
            python "$PSScriptRoot\check_dungeon_frames117.py" $binaryDir
            if ($LASTEXITCODE) {throw 'Dungeon: bad frame captures'}
            if ($text -notmatch '(?s)CTR117 arrival 0005de24 ready.*CTR117 arrival 000371de ready.*CTR91 play end frames 240 .*empty 0 IO errors 0.*CTR93 exit graphics released') {
                throw 'Dungeon: failed arrival or shutdown'
            }
            return
        }
        if ($tune109) {
            Copy-Item $log "$binaryDir\Gpu109.log"
            $frames109=@(Get-ChildItem "$env:APPDATA\Azahar\sdmc\test109-*.bgr" | Where-Object LastWriteTime -ge $start)
            if ($frames109.Count -ne 14) {throw "Gpu109: expected 14 fresh captures, found $($frames109.Count)"}
            $frames109 | Copy-Item -Destination $binaryDir
            python "$PSScriptRoot\check_frames109.py" $binaryDir
            if ($LASTEXITCODE) {throw 'Gpu109: invalid frame comparison'}
        }
        if ($World95 -in 'Helgen','Gpu107' -and (Get-Date) -ge $deadline -and
            $text -notmatch 'CTR93 exit graphics released') {
            throw "${World95}: wall-clock timeout after frame $lastFrame"
        }
        if ($csndProbe) {
            Copy-Item $log 'build\ctr-shared\CartCSND95.log'
            $text -split "`n" | Select-String 'CTR96 CSND|CTR audio OpenDSP|CTR audio close'
            if ($text -notmatch 'CTR96 CSND init 00000000 mask \w+ channels [1-9]') {
                throw 'No CSND channels granted'
            }
            if ($text -notmatch '(?s)CTR audio OpenDSP .*CTR96 CSND init .*CTR96 DSP music blocks [1-9]\d* drained 0 .*CTR audio close writes \d+ dropped 0 drained 0') {
                throw 'Missing DSP playback around CSND allocation'
            }
        }
        if ($dspProbe) {
            Copy-Item $log 'build\ctr-shared\CartDSP95.log'
            if ($text -match 'CTR123 opening start') {
                if ($text -notmatch 'CTR123 opening complete') {throw 'Opening did not finish'}
                foreach ($frame in 4,45,180) {
                    $shot=Get-Item "$env:APPDATA\Azahar\sdmc\title123-$frame.bgr"
                    if ($shot.LastWriteTime -lt $start) {throw 'Stale opening capture'}
                    Copy-Item $shot.FullName $binaryDir
                }
                python "$PSScriptRoot\check_title123.py" $binaryDir
                if ($LASTEXITCODE) {throw 'Opening frame check failed'}
            }
            if ($text -notmatch 'CTR96 DSP music blocks [1-9]\d* drained 0 .*peak ([2-9]|10)\b' -or
                $text -notmatch 'CTR audio close writes \d+ dropped 0 drained 0' -or
                $text -notmatch 'audio end .*underruns 0 dropped 0 rejected 0 errors 0') {
                throw 'No DSP music or audio queue failure'
            }
        }
        $text -split "`n" | Select-String 'CTR91 maps |CTR96 |CTR95 (skills|Helgen)|intro95:|CTR91 audio end|CTR93 exit graphics' | Select-Object -Last 18
        $pattern=if ($World95 -eq 'Solitude') {'^solitude96-[012]\.bgr$'} elseif ($World95 -eq 'Helgen') {'^(cart95|ride95|helgen95|subtitle96)\.'} elseif ($World95 -eq 'Cart') {'^cart96-'} else {'^skills95-'}
        if ($World95 -eq 'Skills') { $pattern='^(skills95-|container93\.|loot-next\.|lock93\.|lock-(left|right)\.)' }
        if ($World95 -eq 'Walk') { $pattern='^walk96-(60|160|260|360)\.bgr$' }
        if ($World95 -eq 'Grass') { $pattern='^meadow138-[01]\.bgr$' }
        if ($World95 -eq 'Decals') { $pattern='^decal143-[01]-(60|80|100)\.bgr$' }
        if ($World95 -eq 'Helgen' -and $created111) { $pattern='^(cart95|ride95|helgen95|subtitle96|child108)\.' }
        $shots=Get-ChildItem "$env:APPDATA\Azahar\sdmc" -File | Where-Object {$_.Name -match $pattern -and $_.Extension -in '.raw','.bgr' -and $_.LastWriteTime -ge $start}
        foreach ($shot in $shots) {
            if ($created111) {Copy-Item $shot.FullName $dir111.FullName}
            Copy-Item $shot.FullName build\ctr-shared
            python "$PSScriptRoot\screens93.py" "build\ctr-shared\$($shot.Name)"
            if ($LASTEXITCODE) {throw "Invalid capture: $($shot.Name)"}
            if ($World95 -eq 'Walk') {
                Copy-Item "build\ctr-shared\$($shot.BaseName).png" "build\ctr-shared\$resultName-$($shot.BaseName).png"
            }
        }
        $end=if ($World95 -eq 'Cart') {'CTR96 cart 360 skins [1-9]\d*'} else {"CTR95 $World95 PASS"}
        if ($World95 -eq 'Cart' -and @($shots).Count -ne 3) {throw 'Missing cart captures'}
        if ($World95 -eq 'Grass' -and @($shots).Count -ne 2) {throw 'Missing meadow captures'}
        if ($World95 -eq 'Decals' -and @($shots).Count -ne 6) {throw 'Missing decal captures'}
        if ($World95 -eq 'Walk') {
            if (@($shots).Count -ne 4) {throw 'Missing walk captures'}
            if ($text -notmatch 'CTR96 walk visible [\d.]+ peak [1-9]\d*' -or
                $text -match 'CTR96 walk \d+ pos .* omitted [1-9]' -or
                $text -notmatch 'CTR96 walk distance [\d.]+ skins [\d.]+ fps .* over40 \d+/300') {
                throw 'Incomplete walk or missing actor groups at a checkpoint'
            }
            if ($text -notmatch 'audio end .*underruns 0 dropped 0 rejected 0 errors 0' -or
                $text -notmatch 'CTR audio close writes [1-9]\d* dropped 0 drained 0') {
                throw 'Walk audio failure'
            }
        }
        if ($World95 -eq 'Solitude') {
            $text -split "`n" | Select-String 'CTR96 Solitude|CTR96 CSND|CTR audio close'
            if ($created111 -and $env:CTR_OPT111.Contains('0') -and !$cityCold -and !$citySound) {
                foreach ($kind in 'real','extra') {
                    $shot=Get-Item "$env:APPDATA\Azahar\sdmc\fg151-$kind.bgr"
                    if ($shot.LastWriteTime -lt $start) {throw 'Stale first-person capture'}
                    Copy-Item $shot.FullName $dir111
                }
                python "$PSScriptRoot/check_pair152.py" $dir111 "$dir111/run.log"
                if ($LASTEXITCODE) {throw 'CTR152 first-person pair failed'}
            }
            $views=if ($cityCold) {2} else {0..2}
            foreach ($view in $views) {
                if ($shots.Name -notcontains "solitude96-$view.bgr" -or
                    $text -notmatch "CTR96 Solitude view $view world 00037edf") {
                    throw "Missing Solitude viewpoint $view"
                }
            }
            python "$PSScriptRoot\screens93.py" --bards build\ctr-shared\solitude96-2.png
            if ($LASTEXITCODE) {throw 'Suspect Bards street geometry'}
            if ($text -notmatch 'CTR audio close writes [1-9]\d* dropped 0 drained 0' -or
                $text -notmatch 'CTR96 DSP music blocks \d+ drained 0 .*peak [1-9]' -or
                $text -notmatch 'audio end .*underruns 0 .*errors 0') {throw 'Solitude audio failure'}
            if ($citySound -and $text -notmatch 'CTR96 CSND observed starts 3 stops 3') {
                throw 'CSND playback transitions were not confirmed'
            }
        }
        $index165=[IO.File]::ReadAllBytes("$original\maps58.idx")
        $count165=[BitConverter]::ToUInt32($index165,0)
        if ($count165 -lt 1 -or $count165 -gt 9215 -or $index165.Length -ne (4+20*$count165) -or
            $text -notmatch $end -or $text -notmatch 'CTR93 exit graphics released' -or
            $text -notmatch "CTR91 maps $count165 ok 1" -or $text -notmatch 'empty 0 IO errors 0') {throw "World95 $World95 failed"}
        if ($World95 -eq 'Helgen' -and ($text -notmatch 'CTR93 menu play' -or
            $text -notmatch 'CTR96 general subtitles lines [1-9]\d* draws [1-9]' -or
            'subtitle96.bgr' -notin $shots.Name)) {throw 'Missing New Game action or scene subtitles'}
        if ($World95 -in 'Helgen','Gpu107' -and ((Get-FileHash $cxi).Hash -ne $cxiHash -or
            (Get-FileHash $cia).Hash -ne $hash)) {throw "Build changed during $World95 run"}
        if ($World95 -eq 'Gpu107') {
            python "$PSScriptRoot\check_gpu107.py" "build\ctr-shared\${resultName}95.log"
            if ($LASTEXITCODE) {throw 'GPU comparison failed'}
        }
        if ($World95 -eq 'Helgen' -and $text -match 'CTR105 skin stage') {
            if ($text -notmatch 'CTR105 skin stage (?!0\.00 )\d+\.\d+ submit ' -or
                $text -notmatch 'CTR96 crowd peak minimum [1-9]\d*/[1-9]\d* omitted 0 texture skips 0 alloc failures 0' -or
                $text -match 'CTR96 crowd peak .* (?:omitted|texture skips|alloc failures) [1-9]') {
                throw 'Helgen: missing skin work or crowd rendering failures'
            }
        }
        if ($World95 -eq 'Cart') {
            if ($text -match 'CTR96 menu prepare anim') {
                $swaps=[regex]::Matches($text,'CTR96 equip (?:anim \d+|magic) ms (\d+) clip ([\d.]+)')
                if ($swaps.Count -ne 7 -or $text -notmatch 'CTR96 menu prepare staff ms \d+') {
                    throw 'Incomplete menu clip test'
                }
                foreach ($swap in $swaps) {
                    if ([int]$swap.Groups[1].Value -gt 33 -or
                        [double]::Parse($swap.Groups[2].Value,[Globalization.CultureInfo]::InvariantCulture) -le 0) {
                        throw "Delayed or missing equip animation: $($swap.Value)"
                    }
                }
            }
            $budgets=[regex]::Matches($text,'CTR96 cart groups (\d+) omitted (\d+) minimum (\d+)/(\d+)')
            if ($budgets.Count -lt 3) {throw 'Missing cart budget checkpoints'}
            for ($i=$budgets.Count-3; $i -lt $budgets.Count; $i++) {
                $row=$budgets[$i]
                if ([int]::Parse($row.Groups[2].Value) -ne 0 -or
                    [int]::Parse($row.Groups[3].Value) -gt 36000 -or
                    [int]::Parse($row.Groups[4].Value) -gt 120000) {
                    throw "World95 Cart budget failed: $($row.Value)"
                }
            }
            if ($text -match 'CTR93 texture skip ' -or $text -notmatch 'CTR92 dynamic skin .* missing 0 ') {
                throw 'World95 Cart texture lookup failure'
            }
            if ($text -notmatch 'CTR96 cart 360 skins \d+ verts \d+ idx \d+ cumulative texture skips 0 capacity 0') {
                throw 'World95 Cart texture or capacity failure'
            }
            # Heads, clothing and seat placement still require inspecting the three PNGs.
        }
        if ($World95 -eq 'Skills' -and ($text -notmatch 'CTR96 preload settled' -or
            $text -notmatch 'GPU submitted 1 land [1-9]\d* parts [1-9]\d*' -or
            'skills95-first.bgr' -notin $shots.Name -or 'skills95-world.bgr' -notin $shots.Name)) {throw 'World95 first frame incomplete'}
        if ($World95 -eq 'Skills') {
            foreach ($menu in 'containermenu','lockpickingmenu') {
                if ($text -notmatch "$menu closed: .*0 script errors") {throw "$menu did not close cleanly"}
            }
            foreach ($capture in 'container93.bgr','container93.raw','loot-next.bgr','loot-next.raw','lock-left.bgr','lock-right.bgr','lock93.bgr') {
                if ($capture -notin $shots.Name) {throw "Missing UI capture: $capture"}
            }
            python "$PSScriptRoot\screens93.py" --lock build\ctr-shared
            if ($LASTEXITCODE) {throw 'Lock framing failed'}
            python "$PSScriptRoot\screens93.py" --compare-start build\ctr-shared\skills95-first.png build\ctr-shared\skills95-world.png
            if ($LASTEXITCODE) {throw 'World95 first frame mismatch'}
        }
        if ($World95 -eq 'Skills' -and ($text -notmatch 'CTR95 skills sky ready 1' -or
            $text -notmatch 'CTR95 skills ring 18 names verified' -or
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
        if ($text -match 'CTR125 interactive locks') {
            if ($text -notmatch '(?s)CTR125 interactive locks 1.*CTR125 lock [0-9a-f]+ level 1.*CTR93 request lock PASS' -or
                $text -notmatch 'menu: lockpickingmenu closed: .*?, 0 script errors') {
                throw 'Lock request or movie failure: see exit93.log'
            }
            foreach ($file in 'lock93.bgr','lock93.raw') {
                $shot=Get-Item "$env:APPDATA\Azahar\sdmc\$file"
                if ($shot.LastWriteTime -lt $start) {throw "Stale $file"}
                Copy-Item $shot.FullName $binaryDir
                python "$PSScriptRoot\screens93.py" "$binaryDir\$file"
                if ($LASTEXITCODE) {throw "Invalid $file"}
            }
        }
        if ($text -match 'CTR124 HOME FS' -and ($text -notmatch '(?s)CTR124 HOME FS suspend handles [1-9]\d* -> \d+.*CTR124 HOME FS restore handles.*CTR124 HOME FS suspend handles' -or
            $text -match 'CTR91 FS read error')) {
            throw 'HOME file pool did not suspend and resume cleanly: see exit93.log'
        }
        if ($text -match 'CTR116 HOME' -and $text -notmatch '(?s)bottom format 1 pending 0.*HOME suspend.*bottom format 2 pending 0.*HOME restore.*bottom format 1 pending 0') {
            throw 'HOME bottom screen capture/restore failure: see exit93.log'
        }
        if ($text -match 'CTR115 exit' -and ($text -notmatch '(?s)HOME restore wide 0.*HOME suspend wide 0.*CTR115 exit suspended 1.*CTR115 exit frame fence 0.*CTR115 HOME skip display suspended 1' -or $text -match '(?s)CTR115 exit suspended 1.*CTR106 HOME GSP')) {
            throw 'HOME close touched display or missed suspend: see exit93.log'
        }
        if ($text -match 'CTR106 scene' -and $text -notmatch '(?s)display probe 4 source 400 output 800.*display probe 5 source 320 output 800.*CTR106 HOME GSP .*?pending 0.*HOME suspend wide 0.*HOME restore wide 0.*display probe 7 source 320 output 800.*display probe 10 source 400 output 400') {
            throw 'Wide output, scaling or HOME transition failure: see exit93.log'
        }
        if ($text -notmatch '(?s)CTR93 HOME suspend wide 0.*CTR93 HOME restore wide 0.*CTR91 audio end [^\r\n]*errors 0\b.*CTR audio close writes [1-9]' -or
            $text -match 'wave buffer stuck' -or
            ($text -match 'CTR93 wide on:' -and $text -notmatch '(?s)CTR93 HOME restore wide 0.*CTR93 wide on:')) {
            throw 'HOME callback or audio recovery failed: see build\ctr-shared\exit93.log'
        }
        if ($text -notmatch '(?s)CTR93 exit probe ready.*CTR93 exit saves and UI released.*CTR91 play end frames 12 .*?empty 0 IO errors 0.*CTR91 engine released heap.*CTR91 shutdown heap[^\r\n]*failures 0.*CTR93 exit graphics released') {
            throw 'Exit probe failed: see build\ctr-shared\exit93.log'
        }
        if ($text -match 'CTR109 radar fixture') {
            $radar="$env:APPDATA\Azahar\sdmc\radar109.raw"
            if ($text -notmatch 'CTR109 radar fixture 1' -or (Get-Item $radar).LastWriteTime -lt $start) {
                throw 'Missing radar pins or fresh bottom screen'
            }
            Copy-Item $radar $binaryDir
            python "$PSScriptRoot\screens93.py" "$binaryDir\radar109.raw"
            if ($LASTEXITCODE) {throw 'Radar capture failed'}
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
        if (!$p.WaitForExit(5000)) {
            $p.Kill()
            $p.WaitForExit()
        }
    }
    if ($azcfgBytes) {
        [IO.File]::WriteAllBytes($azcfg,$azcfgBytes)
        if (Test-Path $restore95) { Remove-Item -LiteralPath $restore95 }
    }
    if ($ContinueProbe -and $probe) { Remove-Item -LiteralPath $probe.FullName -Recurse -Force }
    if ($keep117) {Remove-Item -LiteralPath $keep117.FullName -Recurse -Force}
    Remove-Item $mode -ErrorAction SilentlyContinue
    if ($created111) {Remove-Item -LiteralPath $cfg111}
    if ($copied110) {Remove-Item -LiteralPath $pack110}
    if ($copied109) {Remove-Item -LiteralPath $pack109}
    if ($mounted95) {Rename-Item $original 'World95-probe'}
    if ($saved95) {Rename-Item $backup 'OpenSK'}
}
