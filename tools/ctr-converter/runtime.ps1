#requires -Version 5.1
<#
.SYNOPSIS
Builds the portable Windows x64 Python runtime for the CTR converter.

.DESCRIPTION
Follows the Windows release recipe in scripts/make_release.sh: the python.org
embeddable Python build, plus hash-pinned wheels extracted like the release's
bundled Python.  Everything is unpacked into build/portable93/python, with the
Python, Pillow and numpy licenses under licenses/, and ../scripts on the import
path so the runtime can import the release's sibling scripts folder.

Downloads are cached and verified by SHA-256 in build/runtime93.  Nothing is
installed on the system.  Re-running the script rebuilds the runtime cleanly.

.PARAMETER SkipVerify
Skip the isolated import check after building.

.PARAMETER Refresh
Download the archives again instead of using the cached copies.
#>
[CmdletBinding()]
param(
    [switch]$SkipVerify,
    [switch]$Refresh
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$RepoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$Scratch = Join-Path $RepoRoot 'build\runtime93'
$PortableRoot = Join-Path $RepoRoot 'build\portable93'
$Destination = Join-Path $PortableRoot 'python'

# Same embeddable Python pin as scripts/make_release.sh.
$PythonVersion = '3.14.10'
$PythonSha256 = '90905e64a840557d8c1bc4f5b74db3d7ee85e3ffb217611cac1c7813acea4159'
$PythonFile = "python-$PythonVersion-embed-amd64.zip"
$PythonUrl = "https://www.python.org/ftp/python/$PythonVersion/$PythonFile"

# Pillow and numpy: self-contained cp314 win_amd64 wheels.
$PillowVersion = '13.0.0'
$PillowSha256 = 'f7cbb7a64e7ec664775195e4f81923bc8a93d9451b963f844e59118f63147a7a'
$PillowFile = "pillow-$PillowVersion-cp314-cp314-win_amd64.whl"
$PillowUrl = 'https://files.pythonhosted.org/packages/50/e2/7ad17747517e4c813dca78257d6bb593466f8231baf1384bc98d92745edb/pillow-13.0.0-cp314-cp314-win_amd64.whl'

$NumpyVersion = '2.5.5'
$NumpySha256 = '20145b11776d2f7570cd61351b156a51d3a341822282095baa819d87272bc710'
$NumpyFile = "numpy-$NumpyVersion-cp314-cp314-win_amd64.whl"
$NumpyUrl = 'https://files.pythonhosted.org/packages/74/e2/494516771374b43060c1b778b371cba53d576abd3aee1275eecd73896e3b/numpy-2.5.5-cp314-cp314-win_amd64.whl'

Add-Type -AssemblyName System.IO.Compression.FileSystem

function Get-Sha256 {
    param([Parameter(Mandatory = $true)][string]$Path)
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Get-Artifact {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$Sha256
    )
    $Path = Join-Path $Scratch $Name
    if (-not $Refresh -and (Test-Path -LiteralPath $Path)) {
        if ((Get-Sha256 -Path $Path) -eq $Sha256) {
            Write-Host "  cached $Name"
            return $Path
        }
        Write-Warning "cached $Name has the wrong hash; downloading again"
        Remove-Item -LiteralPath $Path -Force
    }

    $Tmp = "$Path.part"
    for ($Attempt = 1; $Attempt -le 3; $Attempt++) {
        try {
            if (Test-Path -LiteralPath $Tmp) { Remove-Item -LiteralPath $Tmp -Force }
            Write-Host "  downloading $Name"
            Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $Tmp
            $Got = Get-Sha256 -Path $Tmp
            if ($Got -ne $Sha256) {
                throw "SHA-256 mismatch for ${Name}: got $Got, expected $Sha256"
            }
            Move-Item -LiteralPath $Tmp -Destination $Path -Force
            return $Path
        } catch {
            if (Test-Path -LiteralPath $Tmp) { Remove-Item -LiteralPath $Tmp -Force }
            if ($Attempt -eq 3) { throw }
            Write-Warning "download failed ($Attempt/3) for ${Name}: $($_.Exception.Message)"
            Start-Sleep -Seconds 2
        }
    }
}

function Copy-ZipEntry {
    param(
        [Parameter(Mandatory = $true)][System.IO.Compression.ZipArchive]$Zip,
        [Parameter(Mandatory = $true)][string]$EntryName,
        [Parameter(Mandatory = $true)][string]$DestinationPath
    )
    $Entry = $Zip.GetEntry($EntryName)
    if ($null -eq $Entry) { throw "archive entry missing: $EntryName" }
    $Parent = Split-Path -Parent $DestinationPath
    if ($Parent) { New-Item -ItemType Directory -Force -Path $Parent | Out-Null }
    $In = $Entry.Open()
    try {
        $Out = [System.IO.File]::Open($DestinationPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
        try { $In.CopyTo($Out) } finally { $Out.Dispose() }
    } finally {
        $In.Dispose()
    }
}

function Copy-ZipDirectory {
    param(
        [Parameter(Mandatory = $true)][System.IO.Compression.ZipArchive]$Zip,
        [Parameter(Mandatory = $true)][string]$Prefix,
        [Parameter(Mandatory = $true)][string]$DestinationDir
    )
    $Slash = $Prefix.TrimEnd('/') + '/'
    foreach ($Entry in $Zip.Entries) {
        if (-not $Entry.FullName.StartsWith($Slash, [System.StringComparison]::Ordinal)) { continue }
        $Rel = $Entry.FullName.Substring($Slash.Length)
        if (-not $Rel) { continue }
        $Target = Join-Path $DestinationDir ($Rel -replace '/', '\')
        if ($Entry.FullName.EndsWith('/')) {
            New-Item -ItemType Directory -Force -Path $Target | Out-Null
        } else {
            Copy-ZipEntry -Zip $Zip -EntryName $Entry.FullName -DestinationPath $Target
        }
    }
}

New-Item -ItemType Directory -Force -Path $Scratch | Out-Null

Write-Host "== fetch archives (scratch: $Scratch)"
$PythonArchive = Get-Artifact -Name $PythonFile -Url $PythonUrl -Sha256 $PythonSha256
$PillowWheel = Get-Artifact -Name $PillowFile -Url $PillowUrl -Sha256 $PillowSha256
$NumpyWheel = Get-Artifact -Name $NumpyFile -Url $NumpyUrl -Sha256 $NumpySha256

$StageParent = Join-Path $Scratch 'stage'
if (Test-Path -LiteralPath $StageParent) { Remove-Item -LiteralPath $StageParent -Recurse -Force }
$Stage = Join-Path $StageParent 'python'
New-Item -ItemType Directory -Force -Path $Stage | Out-Null

Write-Host "== unpack Python $PythonVersion (embeddable x64)"
[System.IO.Compression.ZipFile]::ExtractToDirectory($PythonArchive, $Stage)

$PthPath = Join-Path $Stage 'python314._pth'
if (-not (Test-Path -LiteralPath $PthPath)) { throw "expected python314._pth in $PythonFile" }
$PthLines = @(
    'python314.zip',
    '.',
    'Lib\site-packages',
    '../scripts',
    'import site'
)
[System.IO.File]::WriteAllText($PthPath, (($PthLines -join "`r`n") + "`r`n"), [System.Text.Encoding]::ASCII)

$SitePackages = Join-Path $Stage 'Lib\site-packages'
New-Item -ItemType Directory -Force -Path $SitePackages | Out-Null

Write-Host "== unpack Pillow $PillowVersion"
[System.IO.Compression.ZipFile]::ExtractToDirectory($PillowWheel, $SitePackages)

Write-Host "== unpack numpy $NumpyVersion"
[System.IO.Compression.ZipFile]::ExtractToDirectory($NumpyWheel, $SitePackages)

Write-Host "== licenses"
$LicenseDir = Join-Path $Stage 'licenses'
New-Item -ItemType Directory -Force -Path $LicenseDir | Out-Null

$Zip = [System.IO.Compression.ZipFile]::OpenRead($PythonArchive)
try {
    Copy-ZipEntry -Zip $Zip -EntryName 'LICENSE.txt' -DestinationPath (Join-Path $LicenseDir 'python.txt')
} finally { $Zip.Dispose() }

$Zip = [System.IO.Compression.ZipFile]::OpenRead($PillowWheel)
try {
    Copy-ZipEntry -Zip $Zip -EntryName "pillow-$PillowVersion.dist-info/licenses/LICENSE" -DestinationPath (Join-Path $LicenseDir 'pillow.txt')
} finally { $Zip.Dispose() }

$Zip = [System.IO.Compression.ZipFile]::OpenRead($NumpyWheel)
try {
    $NumpyLicensePrefix = "numpy-$NumpyVersion.dist-info/licenses/"
    Copy-ZipEntry -Zip $Zip -EntryName "${NumpyLicensePrefix}LICENSE.txt" -DestinationPath (Join-Path $LicenseDir 'numpy.txt')
    Copy-ZipDirectory -Zip $Zip -Prefix "${NumpyLicensePrefix}numpy" -DestinationDir (Join-Path $LicenseDir 'numpy')
} finally { $Zip.Dispose() }

Write-Host "== install to $Destination"
New-Item -ItemType Directory -Force -Path $PortableRoot | Out-Null
if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
Move-Item -LiteralPath $Stage -Destination $Destination
if (Test-Path -LiteralPath $StageParent) { Remove-Item -LiteralPath $StageParent -Recurse -Force }

if (-not $SkipVerify) {
    Write-Host "== verify isolated imports"
    $VerifyScript = Join-Path $Scratch 'verify_runtime.py'
    $VerifySource = @'
import io
import os
from pathlib import Path
import sys

expected_root = Path(sys.argv[1]).resolve()
expected_scripts = Path(sys.argv[2]).resolve()
expected_licenses = Path(sys.argv[3]).resolve()
probe_name = sys.argv[4] if len(sys.argv) > 4 else ""


def fail(message):
    raise SystemExit("FAIL: " + message)


if not sys.flags.isolated:
    fail("interpreter is not in isolated mode")

exe = Path(sys.executable).resolve()
if exe.parent != expected_root:
    fail("sys.executable is %s, expected it under %s" % (exe, expected_root))
if Path(sys.prefix).resolve() != expected_root:
    fail("sys.prefix is %s, expected %s" % (sys.prefix, expected_root))

resolved_paths = [Path(p).resolve() for p in sys.path if p]
if expected_scripts not in resolved_paths:
    fail("../scripts (%s) is not on sys.path: %r" % (expected_scripts, sys.path))
for p in resolved_paths:
    inside = (p == expected_root or expected_root in p.parents or p == expected_scripts)
    if not inside:
        fail("unexpected import path outside the portable runtime: %s" % p)

import PIL
import numpy as np
from PIL import Image

site_packages = (expected_root / "Lib" / "site-packages").resolve()
for mod in (PIL, np):
    mod_file = Path(mod.__file__).resolve()
    if site_packages not in mod_file.parents:
        fail("%s was imported from outside the runtime: %s" % (mod.__name__, mod_file))

for name in ("python.txt", "pillow.txt", "numpy.txt"):
    if not (expected_licenses / name).is_file():
        fail("missing license: %s" % (expected_licenses / name))
if not (expected_licenses / "numpy").is_dir():
    fail("missing bundled numpy licenses: %s" % (expected_licenses / "numpy"))

img = Image.new("RGB", (4, 4), (255, 0, 0))
img.putpixel((0, 0), (0, 255, 0))
buf = io.BytesIO()
img.save(buf, format="PNG")
buf.seek(0)
with Image.open(buf) as decoded:
    decoded.load()
    rgb = decoded.convert("RGB")
if rgb.getpixel((0, 0)) != (0, 255, 0) or rgb.getpixel((1, 1)) != (255, 0, 0):
    fail("Pillow PNG round trip failed")

arr = np.arange(12, dtype=np.int32).reshape(3, 4)
if int(arr.sum()) != 66:
    fail("numpy sum failed")
solution = np.linalg.solve(np.array([[3.0, 1.0], [1.0, 2.0]]), np.array([9.0, 8.0]))
if not np.allclose(solution, [2.0, 3.0]):
    fail("numpy.linalg.solve failed")

if probe_name:
    mod = __import__(probe_name)
    if getattr(mod, "VALUE", None) != "local-import-ok":
        fail("local import from ../scripts failed")

print("Python %s at %s" % (sys.version.split()[0], exe))
print("Pillow %s at %s" % (PIL.__version__, Path(PIL.__file__).resolve()))
print("numpy %s at %s" % (np.__version__, Path(np.__file__).resolve()))
print("sys.path: %s" % ", ".join(str(p) for p in resolved_paths))
print("isolated imports OK")
'@
    [System.IO.File]::WriteAllText($VerifyScript, $VerifySource, (New-Object System.Text.UTF8Encoding($false)))

    $PythonExe = Join-Path $Destination 'python.exe'
    $ScriptsDir = Join-Path $PortableRoot 'scripts'
    $ProbeName = "runtime_probe_$PID"
    $ProbePath = Join-Path $ScriptsDir "$ProbeName.py"
    $CreatedScriptsDir = $false
    if (-not (Test-Path -LiteralPath $ScriptsDir)) {
        New-Item -ItemType Directory -Force -Path $ScriptsDir | Out-Null
        $CreatedScriptsDir = $true
    }
    [System.IO.File]::WriteAllText($ProbePath, "VALUE = 'local-import-ok'`r`n", (New-Object System.Text.UTF8Encoding($false)))
    $OldPythonPath = [Environment]::GetEnvironmentVariable('PYTHONPATH', 'Process')
    $OldPythonHome = [Environment]::GetEnvironmentVariable('PYTHONHOME', 'Process')
    try {
        [Environment]::SetEnvironmentVariable('PYTHONPATH', (Join-Path $Scratch 'poison-path'), 'Process')
        [Environment]::SetEnvironmentVariable('PYTHONHOME', (Join-Path $Scratch 'poison-home'), 'Process')
        & $PythonExe -I -X utf8 $VerifyScript $Destination (Join-Path $PortableRoot 'scripts') (Join-Path $Destination 'licenses') $ProbeName
        if ($LASTEXITCODE -ne 0) { throw "portable Python verification failed (exit $LASTEXITCODE)" }
    } finally {
        [Environment]::SetEnvironmentVariable('PYTHONPATH', $OldPythonPath, 'Process')
        [Environment]::SetEnvironmentVariable('PYTHONHOME', $OldPythonHome, 'Process')
        if (Test-Path -LiteralPath $ProbePath) { Remove-Item -LiteralPath $ProbePath -Force }
        if ($CreatedScriptsDir -and (Test-Path -LiteralPath $ScriptsDir)) {
            if (-not (Get-ChildItem -LiteralPath $ScriptsDir -Force)) {
                Remove-Item -LiteralPath $ScriptsDir -Force
            }
        }
    }
}

Write-Host "== done: $Destination"
