# Validates a Test 45 (CTR91) ARM11 logic log from the native 3DS OpenSK port.
# Standalone PowerShell 5.1 script; throws on any validation failure.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File engine\app\ctr\check-log.ps1 -Path <log>
#
# A successful Test 44 log has:
#   - exactly one 'CTR91 PASS' final line reporting live 0 and IO errors 0, and no 'CTR91 FAIL'
#   - exactly one 'CTR91 Town OK' line (town.h scenario)
#   - the nine distinct 'CTR91 check NAME OK' lines from batch.h (eight cases plus archery),
#     each exactly once, none failed, duplicated, missing or unexpected
#   - six successful load-check pairs: six 'load check: applied: 8 chunks as saved, 0 differ'
#     and six 'load check: arrival: 2 chunks as saved, 0 differ' lines (three reloads in
#     main.c plus the three stress.h rounds), every load-check line ending in '-> ok'
#   - exactly three 'CTR91 stress round N OK' lines, N = 1..3, each once, with failed 0
#   - zero allocation and IO errors: no out-of-memory/OOM/heap-exhausted/bad-class payload,
#     no non-zero 'failures N' on CTR91 heap lines, no non-zero IO error count, no DIFFERS
#
# Expected missing graphics/audio resources ('E pak: cannot open ...', 'W ... missing ...',
# 'W res: ... failed: not found in any pak') are intentionally absent paks and are allowed.
param(
    [Parameter(Mandatory=$true)]
    [ValidateNotNullOrEmpty()]
    [string]$Path
)

$ErrorActionPreference = 'Stop'

if (!(Test-Path -LiteralPath $Path -PathType Leaf)) {
    throw "CTR91 log not found: $Path"
}

$lines = @(Get-Content -LiteralPath $Path -Encoding UTF8)
if ($lines.Count -eq 0) {
    throw "CTR91 log is empty: $Path"
}

$errors = @()
if (!($lines -match 'CTR91 journal 1 stress 1 barrow 1 shield 1') -or
    !($lines -match 'CTR91 dungeon OK') -or !($lines -match 'CTR91 claw OK') -or
    !($lines -match 'hits player: .* [1-9][0-9]*\.[0-9]+ blocked')) {
    $errors += 'Missing journal, dungeon or shield-block evidence'
}

# Final verdict: exactly one CTR91 PASS, no CTR91 FAIL, zero live allocations and IO errors.
$passLines = @($lines | Where-Object { $_ -match 'CTR91 PASS\b' })
$failLines = @($lines | Where-Object { $_ -match 'CTR91 FAIL\b' })
if ($passLines.Count -ne 1) {
    $errors += "expected exactly one 'CTR91 PASS' line, found $($passLines.Count)"
}
if ($failLines.Count -ne 0) {
    $errors += "found $($failLines.Count) 'CTR91 FAIL' line(s)"
}
if ($passLines.Count -eq 1) {
    $p = $passLines[0]
    if ($p -match '\blive (\d+)\b') {
        $live = [int]$matches[1]
        if ($live -ne 0) { $errors += "final PASS line reports $live live (leaked) allocations" }
    } else {
        $errors += "final PASS line has no live allocation count"
    }
    if ($p -match '\bIO errors (\d+)\b') {
        $io = [int]$matches[1]
        if ($io -ne 0) { $errors += "final PASS line reports $io IO errors" }
    } else {
        $errors += "final PASS line has no IO error count"
    }
}

# Town scenario result (town.h via main.c 'Town %s steps %u').
$townOk = @($lines | Where-Object { $_ -match 'CTR91 Town OK\b' })
$townBad = @($lines | Where-Object { $_ -match 'CTR91 Town (failed|FAIL)\b' })
if ($townOk.Count -ne 1) {
    $errors += "expected exactly one 'CTR91 Town OK' line, found $($townOk.Count)"
}
if ($townBad.Count -ne 0) {
    $errors += "town scenario reported failure: $($townBad[0].Trim())"
}

# Nine distinct batch checks (batch.h cases plus archery), each exactly once and OK.
$expectedChecks = @('forge','alchemy','enchant','lock','level-perk','follower','crime-jail','physics-trap','archery')
$seenChecks = @{}
$checkLineCount = 0
foreach ($l in $lines) {
    if ($l -match 'CTR91 check (\S+) (\S+)') {
        $checkLineCount++
        $name = $matches[1]
        $status = $matches[2]
        if ($status -ne 'OK') { $errors += "check '$name' reported '$status'" }
        if ($seenChecks.ContainsKey($name)) {
            $errors += "duplicate check '$name'"
        } else {
            $seenChecks[$name] = $status
        }
    }
}
if ($checkLineCount -ne 9) {
    $errors += "expected 9 'CTR91 check' lines, found $checkLineCount"
}
foreach ($n in $expectedChecks) {
    if (!$seenChecks.ContainsKey($n)) { $errors += "missing check '$n'" }
}
foreach ($k in $seenChecks.Keys) {
    if ($expectedChecks -notcontains $k) { $errors += "unexpected check '$k'" }
}

# Load comparisons: six successful 8-chunk applied plus 2-chunk arrival pairs, none differing.
$applied = @($lines | Where-Object { $_ -match 'load check: applied: 8 chunks as saved, 0 differ' })
$arrival = @($lines | Where-Object { $_ -match 'load check: arrival: 2 chunks as saved, 0 differ' })
if ($applied.Count -ne 6) {
    $errors += "expected 6 'load check: applied: 8 chunks as saved, 0 differ' lines, found $($applied.Count)"
}
if ($arrival.Count -ne 6) {
    $errors += "expected 6 'load check: arrival: 2 chunks as saved, 0 differ' lines, found $($arrival.Count)"
}
foreach ($l in $lines) {
    if ($l -match 'load check:') {
        if ($l -notmatch '->\s*ok\s*$') { $errors += "load check did not end in '-> ok': $($l.Trim())" }
        if ($l -match '\b[1-9][0-9]* differ\b') { $errors += "load check reports differing chunks: $($l.Trim())" }
    }
}

# Stress rounds (stress.h): exactly rounds 1..3, each once, all OK, no allocation failures.
$rounds = @{}
foreach ($l in $lines) {
    if ($l -match 'CTR91 stress round (\d+) (\S+)') {
        $n = [int]$matches[1]
        $status = $matches[2]
        if ($status -ne 'OK') { $errors += "stress round $n reported '$status'" }
        if ($rounds.ContainsKey($n)) {
            $errors += "duplicate stress round $n"
        } else {
            $rounds[$n] = $status
        }
        if ($l -match 'failed (\d+)\s*$') {
            $failed = [int]$matches[1]
            if ($failed -ne 0) { $errors += "stress round $n reports $failed allocation failures" }
        }
    }
}
if ($rounds.Count -ne 3) {
    $errors += "expected exactly 3 'CTR91 stress round N OK' lines, found $($rounds.Count)"
}
foreach ($n in 1..3) {
    if (!$rounds.ContainsKey($n)) { $errors += "missing stress round $n" }
}
foreach ($k in $rounds.Keys) {
    if ($k -lt 1 -or $k -gt 3) { $errors += "unexpected stress round $k" }
}

# Allocation and IO failures anywhere in the log. Missing graphics/audio paks are expected
# and deliberately not matched here.
foreach ($l in $lines) {
    if ($l -match 'out of memory|heap exhausted|bad class payload|\bOOM\b') {
        $errors += "allocation failure logged: $($l.Trim())"
    }
    if ($l -match 'DIFFERS') {
        $errors += "DIFFERS logged: $($l.Trim())"
    }
    if ($l -match 'CTR91' -and $l -match '\bfailures (\d+)\b') {
        $failures = [int]$matches[1]
        if ($failures -ne 0) { $errors += "CTR91 heap line reports $failures allocation failures: $($l.Trim())" }
    }
    if ($l -match '\bIO errors [1-9][0-9]*\b') {
        $errors += "IO errors reported: $($l.Trim())"
    }
}

if ($errors.Count -gt 0) {
    throw ("CTR91 log validation failed for {0}:`n{1}" -f $Path, ($errors -join "`n"))
}

Write-Output ("CTR91 log OK: {0}" -f $Path)
Write-Output '  PASS (live 0, IO errors 0), Town OK, 9/9 checks OK, 6 load-check pairs (8+2 chunks), stress rounds 1-3 OK, no allocation or IO errors'
exit 0
