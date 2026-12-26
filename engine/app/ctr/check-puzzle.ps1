# Validates a Test 46 (CTR91) ARM11 logic log from the native 3DS OpenSK port.
# Standalone PowerShell 5.1 script; throws on any validation failure.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File engine\app\ctr\check-puzzle.ps1 -Path <log>
#
# A successful Test 46 log has, in order:
#   - exactly one 'CTR91 puzzle OK' line and no 'CTR91 puzzle FAIL'
#   - exactly one 'CTR91 dungeon OK' line
#   - exactly one 'CTR91 PASS' final line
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

# Puzzle result: exactly one OK, zero FAIL.
$puzzleOk = @($lines | Where-Object { $_ -match 'CTR91 puzzle OK\b' })
$puzzleFail = @($lines | Where-Object { $_ -match 'CTR91 puzzle FAIL\b' })
if ($puzzleOk.Count -ne 1) {
    $errors += "expected exactly one 'CTR91 puzzle OK' line, found $($puzzleOk.Count)"
}
if ($puzzleFail.Count -ne 0) {
    $errors += "found $($puzzleFail.Count) 'CTR91 puzzle FAIL' line(s)"
}

# Dungeon result: exactly one OK.
$dungeonOk = @($lines | Where-Object { $_ -match 'CTR91 dungeon OK\b' })
if ($dungeonOk.Count -ne 1) {
    $errors += "expected exactly one 'CTR91 dungeon OK' line, found $($dungeonOk.Count)"
}

# Final verdict: exactly one PASS.
$passLines = @($lines | Where-Object { $_ -match 'CTR91 PASS\b' })
if ($passLines.Count -ne 1) {
    $errors += "expected exactly one 'CTR91 PASS' line, found $($passLines.Count)"
}

# Verify ordering: puzzle OK before dungeon OK before PASS.
if ($puzzleOk.Count -eq 1 -and $dungeonOk.Count -eq 1 -and $passLines.Count -eq 1) {
    $puzzleIdx = [Array]::IndexOf($lines, $puzzleOk[0])
    $dungeonIdx = [Array]::IndexOf($lines, $dungeonOk[0])
    $passIdx = [Array]::IndexOf($lines, $passLines[0])
    if (!($puzzleIdx -lt $dungeonIdx -and $dungeonIdx -lt $passIdx)) {
        $errors += 'expected order: CTR91 puzzle OK, then CTR91 dungeon OK, then CTR91 PASS'
    }
}

if ($errors.Count -gt 0) {
    throw ("CTR91 log validation failed for {0}:`n{1}" -f $Path, ($errors -join "`n"))
}

Write-Output ("CTR91 log OK: {0}" -f $Path)
Write-Output '  puzzle OK, dungeon OK, PASS (in order, no duplicates, no FAIL)'
exit 0
