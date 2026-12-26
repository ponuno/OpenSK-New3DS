# Builds the Russian WinForms converter GUI with the C# compiler that ships with Windows .NET Framework.
# Usage:
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\build.ps1
#   powershell -ExecutionPolicy Bypass -File tools\ctr-converter\build.ps1 -Test
param(
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$here = $PSScriptRoot
$root = Split-Path (Split-Path $here -Parent) -Parent
$outDir = Join-Path $root 'build\ctr-converter'
New-Item -ItemType Directory -Force $outDir | Out-Null

$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) {
    $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
}
if (-not (Test-Path $csc)) {
    throw 'C# compiler (csc.exe, .NET Framework 4.x) not found. Install .NET Framework 4.8 or newer Windows.'
}

function New-RoundedPath([System.Drawing.RectangleF]$r, [single]$radius) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $radius * 2
    if ($d -gt $r.Width) { $d = $r.Width }
    if ($d -gt $r.Height) { $d = $r.Height }
    $p.AddArc($r.X, $r.Y, $d, $d, 180, 90)
    $p.AddArc($r.Right - $d, $r.Y, $d, $d, 270, 90)
    $p.AddArc($r.Right - $d, $r.Bottom - $d, $d, $d, 0, 90)
    $p.AddArc($r.X, $r.Bottom - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function New-IconPng([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.Clear([System.Drawing.Color]::Transparent)

    $pad = [single]($size * 0.045)
    $rect = New-Object System.Drawing.RectangleF($pad, $pad, ($size - 2 * $pad), ($size - 2 * $pad))
    $bgPath = New-RoundedPath $rect ([single]($size * 0.20))
    $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush($rect,
        [System.Drawing.Color]::FromArgb(255, 23, 45, 84),
        [System.Drawing.Color]::FromArgb(255, 29, 78, 216), 45.0)
    $g.FillPath($bgBrush, $bgPath)

    # Original mark: two stacked screens in cyan/white, like a small handheld console.
    $screenW = [single]($size * 0.56)
    $screenH = [single]($size * 0.26)
    $screenX = [single](($size - $screenW) / 2)
    $topY = [single]($size * 0.19)
    $botY = [single]($size * 0.52)
    $cyan = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 56, 189, 248))
    $white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 255, 255, 255))
    $topRect = New-Object System.Drawing.RectangleF($screenX, $topY, $screenW, $screenH)
    $botRect = New-Object System.Drawing.RectangleF($screenX, $botY, $screenW, $screenH)
    $topPath = New-RoundedPath $topRect ([single]($size * 0.055))
    $botPath = New-RoundedPath $botRect ([single]($size * 0.055))
    $g.FillPath($white, $topPath)
    $g.FillPath($cyan, $botPath)

    # D-pad and two buttons under the lower screen.
    $btnBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(235, 224, 242, 254))
    $dot = [single]($size * 0.085)
    $dotY = [single]($size * 0.825)
    $g.FillEllipse($btnBrush, [single]($size * 0.31), $dotY, $dot, $dot)
    $g.FillEllipse($btnBrush, [single]($size * 0.57), ($dotY - [single]($size * 0.02)), $dot, $dot)

    $bgBrush.Dispose(); $bgPath.Dispose(); $cyan.Dispose(); $white.Dispose(); $btnBrush.Dispose(); $topPath.Dispose(); $botPath.Dispose()
    $g.Dispose()

    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bytes = $ms.ToArray()
    $ms.Dispose(); $bmp.Dispose()
    return ,$bytes
}

function New-AppIcon([string]$path) {
    $sizes = @(16, 24, 32, 48, 64, 128, 256)
    $images = @()
    foreach ($s in $sizes) { $images += ,(New-IconPng $s) }
    $fs = [System.IO.File]::Create($path)
    $bw = New-Object System.IO.BinaryWriter($fs)
    $bw.Write([uint16]0)
    $bw.Write([uint16]1)
    $bw.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i = 0; $i -lt $sizes.Count; $i++) {
        $s = $sizes[$i]
        $len = $images[$i].Length
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]($(if ($s -ge 256) { 0 } else { $s })))
        $bw.Write([byte]0)
        $bw.Write([byte]0)
        $bw.Write([uint16]1)
        $bw.Write([uint16]32)
        $bw.Write([uint32]$len)
        $bw.Write([uint32]$offset)
        $offset += $len
    }
    foreach ($img in $images) { $bw.Write($img) }
    $bw.Dispose(); $fs.Dispose()
}

$icon = Join-Path $outDir 'app.ico'
New-AppIcon $icon
Write-Host "icon: $icon"

$sources = Get-ChildItem -Path $here -Filter '*.cs' | Sort-Object Name | ForEach-Object { $_.FullName }
$exe = Join-Path $outDir 'OpenSK-CtrConverter.exe'
$manifest = Join-Path $here 'app.manifest'
$cscArgs = @(
    '/nologo', '/target:winexe', '/platform:anycpu', '/optimize+', '/warn:4', '/codepage:65001',
    "/win32icon:$icon", "/win32manifest:$manifest", "/out:$exe",
    '/r:System.dll', '/r:System.Core.dll', '/r:System.Drawing.dll', '/r:System.Windows.Forms.dll'
) + $sources
& $csc @cscArgs
if ($LASTEXITCODE -ne 0) {
    Write-Host "csc failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}
Write-Host "built: $exe ($((Get-Item $exe).Length) bytes)"

if ($Test) {
    $report = Join-Path $outDir 'selftest.log'
    $shot = Join-Path $outDir 'screenshot.png'
    $argLine = '--selftest --report "' + $report + '" --screenshot "' + $shot + '"'
    Write-Host 'running GUI selftest (fake backend, no Skyrim data is read)...'
    $p = Start-Process -FilePath $exe -ArgumentList $argLine -Wait -PassThru
    if (Test-Path $report) { Get-Content -Path $report -Encoding UTF8 | ForEach-Object { Write-Host $_ } }
    Write-Host "selftest exit code: $($p.ExitCode)"
    if ($p.ExitCode -ne 0) { exit $p.ExitCode }
}
